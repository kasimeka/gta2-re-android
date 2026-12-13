#include <jni.h>
#include <reg2_net/player_limit.hpp>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#include <reg2_net/bitstream.hpp>
#include <reg2_net/protocol.hpp>
#include <reg2_net/snapshot.hpp>
#include <reg2_schema/decoder.hpp>
#include <reg2_transport/transport.hpp>
#pragma clang diagnostic pop

#include "mods/reg2-multiplayer/reg2_world.h"

#include "GameSession.hpp"
#include "NetPlay.hpp"
#include "NetUi.hpp"

EXTERN_GLOBAL(NetworkGameSettings, gNetworkGameSettings_707098);
#include <cstdio>
#include <android/log.h>
#include <zlib.h>
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kEventHostStarted = 1;
constexpr int kEventJoined = 2;
constexpr int kEventPeersUpdated = 3;
constexpr int kEventFailed = 4;
constexpr int kEventLeft = 5;

JavaVM* g_vm = nullptr;
jclass g_bridge_class = nullptr;
jmethodID g_on_native_state = nullptr;

std::mutex g_mutex;
std::unique_ptr<net::Transport> g_transport;
uint32_t g_server_peer = 0;
std::thread g_poll_thread;
enum class SessionPhase : uint8_t {
    Idle,
    Hosting,
    Connecting,
    Welcomed,
};

std::atomic<SessionPhase> g_phase{SessionPhase::Idle};
std::atomic<bool> g_running{false};
std::atomic<bool> g_welcomed{false};
std::vector<std::string> g_peers;
std::string g_host_addr;
std::string g_map_name;
int g_port = net::kDefaultPort;
bool g_is_host = false;
uint8_t g_local_slot = 0;
net::Welcome g_pending_welcome{};
std::atomic<bool> g_has_pending_welcome{false};
std::atomic<uint32_t> g_pending_buttons{0};
std::atomic<bool> g_has_pending_buttons{false};

constexpr size_t kDecodedWorldRingCapacity = 4;
constexpr size_t kCmdRedundancy = 8;
static_assert((kDecodedWorldRingCapacity & (kDecodedWorldRingCapacity - 1)) == 0, "power of two required");

std::array<net::InputCmd, kCmdRedundancy> g_cmd_history{};
size_t g_cmd_count = 0;
uint32_t g_last_cmd_tick = 0;

struct DecodedWorldRing {
    std::array<PortMultiplayer::NetWorldState, kDecodedWorldRingCapacity> slots{};
    std::atomic<size_t> head{0};
    std::atomic<size_t> tail{0};

    void Push(const PortMultiplayer::NetWorldState& state) {
        const size_t h = head.load(std::memory_order_relaxed);
        const size_t t = tail.load(std::memory_order_acquire);
        if (h - t >= kDecodedWorldRingCapacity) {
            tail.store(t + 1, std::memory_order_release);
        }
        slots[h & (kDecodedWorldRingCapacity - 1)] = state;
        head.store(h + 1, std::memory_order_release);
    }

    bool PopLatest(PortMultiplayer::NetWorldState& out) {
        const size_t t = tail.load(std::memory_order_relaxed);
        const size_t h = head.load(std::memory_order_acquire);
        if (t == h) {
            return false;
        }
        out = slots[(h - 1) & (kDecodedWorldRingCapacity - 1)];
        tail.store(h, std::memory_order_release);
        return true;
    }

    void Clear() {
        tail.store(head.load(std::memory_order_relaxed), std::memory_order_release);
    }
};

DecodedWorldRing g_world_ring{};
reg2_schema::SnapshotReassembler g_reassembler{};
reg2_schema::SnapshotDecoder g_decoder{};
PortMultiplayer::NetWorldState g_net_world_scratch{};
bool g_logged_first_snapshot = false;

void ensure_bridge(JNIEnv* env) {
    if (g_vm == nullptr) {
        env->GetJavaVM(&g_vm);
    }
    if (g_bridge_class == nullptr) {
        jclass local = env->FindClass("com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge");
        if (local != nullptr) {
            g_bridge_class = reinterpret_cast<jclass>(env->NewGlobalRef(local));
            g_on_native_state = env->GetStaticMethodID(
                g_bridge_class,
                "onNativeState",
                "(IILjava/lang/String;Z[Ljava/lang/String;)V");
            env->DeleteLocalRef(local);
        }
    }
}

void emit_state(int kind, int port, const std::string& host, bool is_host,
                const std::vector<std::string>& peers) {
    if (g_vm == nullptr || g_bridge_class == nullptr || g_on_native_state == nullptr) {
        return;
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK || env == nullptr) {
            return;
        }
        attached = true;
    }

    jstring jhost = env->NewStringUTF(host.c_str());
    jclass str_cls = env->FindClass("java/lang/String");
    jobjectArray jpeers = env->NewObjectArray(static_cast<jsize>(peers.size()), str_cls, nullptr);
    for (size_t i = 0; i < peers.size(); ++i) {
        jstring s = env->NewStringUTF(peers[i].c_str());
        env->SetObjectArrayElement(jpeers, static_cast<jsize>(i), s);
        env->DeleteLocalRef(s);
    }

    env->CallStaticVoidMethod(g_bridge_class, g_on_native_state, kind, port, jhost,
                              static_cast<jboolean>(is_host), jpeers);

    env->DeleteLocalRef(jpeers);
    env->DeleteLocalRef(str_cls);
    env->DeleteLocalRef(jhost);
    if (attached) {
        g_vm->DetachCurrentThread();
    }
}

void stop_session_locked() {
    g_phase.store(SessionPhase::Idle, std::memory_order_release);
    g_running.store(false);
    g_welcomed.store(false);
    if (g_poll_thread.joinable()) {
        g_mutex.unlock();
        g_poll_thread.join();
        g_mutex.lock();
    }
    g_transport.reset();
    g_server_peer = 0;
    g_peers.clear();
    g_map_name.clear();
    g_world_ring.Clear();
    g_reassembler.Reset();
    g_decoder.Reset();
    g_logged_first_snapshot = false;
    g_cmd_count = 0;
    g_last_cmd_tick = 0;
    PortMultiplayer::ResetWorldState();
}

uint32_t file_crc32(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    uint8_t buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        crc = crc32(crc, buf, static_cast<uInt>(n));
    }
    fclose(f);
    return static_cast<uint32_t>(crc);
}

void send_hello(uint32_t peer, const std::string& player_name) {
    net::Hello hello{};
    hello.version = net::kProtocolVersion;
    hello.name = player_name.empty() ? "Player" : player_name;
    hello.build = "0.10.0 93de89380a";
    hello.carInfo = file_crc32("data/nyc.gci");
    net::BitWriter w;
    net::WriteHello(w, hello);
    g_transport->Send(peer, 0, w.Data().data(), w.ByteCount(), true);
    g_transport->Flush();
}

void handle_packet(const net::TransportEvent& ev) {
    if (ev.data.empty()) return;
    net::BitReader r(ev.data.data(), ev.data.size());
    const uint8_t type = static_cast<uint8_t>(r.Bits(8));
    if (type == net::kMsgSnapshot) {
        net::Snapshot snap{};
        if (g_decoder.Decode(r, snap)) {
            PortMultiplayer::ExtractWorldState(snap, g_net_world_scratch);
            g_world_ring.Push(g_net_world_scratch);
            if (!g_logged_first_snapshot) {
                g_logged_first_snapshot = true;
                __android_log_print(ANDROID_LOG_INFO, "gta2_mp",
                                    "First snapshot tick=%u players=%u cars=%u",
                                    g_net_world_scratch.tick,
                                    static_cast<unsigned>(g_net_world_scratch.playerCount),
                                    static_cast<unsigned>(g_net_world_scratch.carCount));
            }
        }
        return;
    }
    if (type == net::kMsgSnapshotPart) {
        uint32_t tick = 0;
        int index = 0;
        int count = 0;
        std::vector<uint8_t> piece;
        if (net::ReadSnapshotPart(r, &tick, &index, &count, piece)) {
            std::vector<uint8_t> whole;
            if (g_reassembler.FeedPart(tick, static_cast<uint8_t>(index), static_cast<uint8_t>(count), piece, whole)) {
                net::BitReader wr(whole.data(), whole.size());
                if (wr.Bits(8) == net::kMsgSnapshot) {
                    net::Snapshot snap{};
                    if (g_decoder.Decode(wr, snap)) {
                        PortMultiplayer::ExtractWorldState(snap, g_net_world_scratch);
                        g_world_ring.Push(g_net_world_scratch);
                        if (!g_logged_first_snapshot) {
                            g_logged_first_snapshot = true;
                            __android_log_print(ANDROID_LOG_INFO, "gta2_mp",
                                                "First snapshot (part) tick=%u players=%u cars=%u",
                                                g_net_world_scratch.tick,
                                                static_cast<unsigned>(g_net_world_scratch.playerCount),
                                                static_cast<unsigned>(g_net_world_scratch.carCount));
                        }
                    }
                }
            }
        }
        return;
    }
    if (type == net::kMsgReject) {
        net::Reject reject{};
        const bool ok = net::ReadReject(r, reject);
        __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "Reject ok=%d reason='%s'", ok ? 1 : 0, reject.reason.c_str());
        return;
    }
    if (type == net::kMsgWelcome && !g_welcomed.load()) {
        net::Welcome welcome{};
        const bool ok = net::ReadWelcome(r, welcome);
        __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "ReadWelcome ok=%d ver=%u map=%s", ok ? 1 : 0, welcome.version, welcome.map.c_str());
        if (ok && welcome.version == net::kProtocolVersion) {
            g_welcomed.store(true);
            g_phase.store(SessionPhase::Welcomed, std::memory_order_release);
            g_local_slot = welcome.slot;
            g_map_name = welcome.map;
            g_pending_welcome = welcome;
            g_has_pending_welcome.store(true);
            g_peers = {welcome.name.empty() ? "Player" : welcome.name};
            emit_state(kEventJoined, g_port, g_host_addr, false, g_peers);
        }
    }
}

void poll_loop() {
    const auto connect_start = std::chrono::steady_clock::now();
    bool connected = g_is_host;
    while (g_running.load()) {
        net::TransportEvent ev{};
        bool has_event = false;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (!g_transport) {
                return;
            }
            has_event = g_transport->Wait(ev, 15);
            if (g_has_pending_buttons.exchange(false) && g_welcomed.load() && !g_is_host && g_server_peer != 0) {
                const uint32_t latest = g_decoder.LatestTick();
                const uint32_t nextTick = (g_last_cmd_tick + 1 > latest + 2) ? (g_last_cmd_tick + 1) : (latest + 2);
                g_last_cmd_tick = nextTick;
                net::InputCmd cmd{};
                cmd.tick = nextTick;
                cmd.buttons = g_pending_buttons.load();
                g_cmd_history[g_cmd_count % kCmdRedundancy] = cmd;
                ++g_cmd_count;
                const size_t sendCount = g_cmd_count < kCmdRedundancy ? g_cmd_count : kCmdRedundancy;
                std::array<net::InputCmd, kCmdRedundancy> ordered{};
                const size_t oldest = g_cmd_count - sendCount;
                for (size_t i = 0; i < sendCount; ++i) {
                    ordered[i] = g_cmd_history[(oldest + i) % kCmdRedundancy];
                }
                net::BitWriter w;
                net::WriteCommands(w, latest, ordered.data(), static_cast<int>(sendCount));
                g_transport->Send(g_server_peer, 0, w.Data().data(), w.ByteCount(), false);
                g_transport->Flush();
            }
            if (!connected &&
                std::chrono::steady_clock::now() - connect_start > std::chrono::seconds(5)) {
                g_running.store(false);
                emit_state(kEventFailed, g_port, g_host_addr, false, {});
                return;
            }
            if (has_event) {
                switch (ev.type) {
                    case net::TransportEvent::kConnect:
                        __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "kConnect peer=%u", ev.peer);
                        connected = true;
                        g_server_peer = ev.peer;
                        if (!g_is_host) {
                            send_hello(ev.peer, g_peers.empty() ? "Player" : g_peers.front());
                        } else if (g_peers.size() < static_cast<size_t>(net::kMaxPlayers)) {
                            g_peers.push_back("Peer " + std::to_string(g_peers.size()));
                            emit_state(kEventPeersUpdated, g_port, g_host_addr, true, g_peers);
                        }
                        break;
                    case net::TransportEvent::kDisconnect:
                        __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "kDisconnect peer=%u", ev.peer);
                        if (!g_is_host) {
                            g_phase.store(SessionPhase::Idle, std::memory_order_release);
                            g_running.store(false);
                            emit_state(kEventFailed, g_port, g_host_addr, false, {});
                            return;
                        }
                        break;
                    case net::TransportEvent::kReceive:
                        handle_packet(ev);
                        break;
                    case net::TransportEvent::kNone:
                        break;
                }
            }
        }
    }
}

std::string to_std_string(JNIEnv* env, jstring s) {
    if (s == nullptr) return {};
    const char* utf = env->GetStringUTFChars(s, nullptr);
    std::string out(utf ? utf : "");
    if (utf != nullptr) env->ReleaseStringUTFChars(s, utf);
    return out;
}

}  // namespace

extern "C" {

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeHost(
    JNIEnv* env, jobject /* thiz */, jint port, jstring player_name) {
    ensure_bridge(env);
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();

    std::string err;
    g_transport.reset(net::CreateServerTransport(static_cast<uint16_t>(port), net::kMaxPlayers, &err));
    if (!g_transport) {
        emit_state(kEventFailed, port, "", true, {});
        return;
    }

    g_is_host = true;
    g_port = port;
    g_host_addr = "0.0.0.0";
    g_peers = {to_std_string(env, player_name)};
    g_running.store(true);
    g_poll_thread = std::thread(poll_loop);
    emit_state(kEventHostStarted, g_port, g_host_addr, true, g_peers);
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeJoin(
    JNIEnv* env, jobject /* thiz */, jstring host, jint port, jstring player_name) {
    ensure_bridge(env);
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();

    std::string host_str = to_std_string(env, host);
    std::string err;
    g_transport.reset(net::CreateClientTransport(host_str.c_str(), static_cast<uint16_t>(port), &err));
    if (!g_transport) {
        emit_state(kEventFailed, port, host_str, false, {});
        return;
    }

    g_is_host = false;
    g_port = port;
    g_host_addr = host_str;
    g_peers = {to_std_string(env, player_name)};
    g_running.store(true);
    g_poll_thread = std::thread(poll_loop);
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeLeave(
    JNIEnv* env, jobject /* thiz */) {
    ensure_bridge(env);
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();
    emit_state(kEventLeft, 0, "", false, {});
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeStartMatch(
    JNIEnv* /* env */, jobject /* thiz */) {
    // Match start hook: will trigger GTA2's network match launch once game loop integration lands.
}

}  // extern "C"

namespace PortMultiplayer {

bool HasPendingWelcome() {
    return g_has_pending_welcome.load();
}

void ApplyPendingWelcome() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_has_pending_welcome.load()) {
        return;
    }
    const net::Welcome& w = g_pending_welcome;
    __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "ApplyPendingWelcome gmp=%s sty=%s scr=%s slot=%u players=%u",
                        w.gmp.c_str(), w.sty.c_str(), w.scr.c_str(), w.slot, w.players);
    char path[260];
    std::snprintf(path, sizeof(path), "data\\%s", w.gmp.c_str());
    gGameSession_67E8E0.SetMapName_4C5870(path);
    std::snprintf(path, sizeof(path), "data\\%s", w.sty.c_str());
    gGameSession_67E8E0.SetStyleName_4C5890(path);
    std::snprintf(path, sizeof(path), "data\\%s", w.scr.c_str());
    gGameSession_67E8E0.SetScriptName_4C58B0(path);
    const u32 max_players = static_cast<u32>(GTA2_COUNTOF(gNetPlay_7071E8.field_758_n2.field_10_players));
    const u32 players = (w.players > 0 && w.players <= max_players) ? w.players : max_players;
    const u32 slot = w.slot < players ? w.slot : (players - 1);
    gGameSession_67E8E0.SetMultiplayerParams_4C5B80(
        static_cast<char_type>(w.gameType),
        static_cast<s32>(w.fragLimit),
        static_cast<char_type>(slot),
        static_cast<char_type>(players),
        static_cast<s32>(w.timeLimitMin));
    gNetworkGameSettings_707098.field_20190_game_speed = 2; // fast_2 -> 33ms (30fps)
    gNetworkGameSettings_707098.field_20194_frag_limit = static_cast<u32>(w.fragLimit);
    gNetworkGameSettings_707098.field_20198_game_type = static_cast<u32>(w.gameType);
    gNetworkGameSettings_707098.field_201A0_police_on = (w.police != 0) ? 1 : 0;
    gNetworkGameSettings_707098.field_201A4_game_time_limit = static_cast<u32>(w.timeLimitMin);
    gNetPlay_7071E8.field_5D4_player_idx = static_cast<s32>(slot);
    gNetPlay_7071E8.field_758_n2.field_4_players_count = static_cast<u8>(players);
    for (u32 i = 0; i < players; ++i) {
        gNetPlay_7071E8.field_758_n2.field_10_players[i].field_0_in_use = 1;
    }
    g_has_pending_welcome.store(false);
}

void PollFrame(uint32_t buttons) {
    if (g_phase.load(std::memory_order_acquire) != SessionPhase::Welcomed) {
        return;
    }
    g_pending_buttons.store(buttons);
    g_has_pending_buttons.store(true);
    static std::optional<NetWorldState> s_latest_world{};
    NetWorldState popped{};
    if (g_world_ring.PopLatest(popped)) {
        s_latest_world.emplace(popped);
    }
    ApplyWorldFrame(s_latest_world.has_value() ? &(*s_latest_world) : nullptr,
                    static_cast<uint8_t>(g_pending_welcome.slot),
                    g_pending_welcome.police);
}

bool RegisterNatives(JNIEnv* env) {
    jclass cls = env->FindClass("com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge");
    if (cls == nullptr) return false;
    static const JNINativeMethod kMethods[] = {
        {"nativeHost", "(ILjava/lang/String;)V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeHost)},
        {"nativeJoin", "(Ljava/lang/String;ILjava/lang/String;)V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeJoin)},
        {"nativeLeave", "()V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeLeave)},
        {"nativeStartMatch", "()V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeStartMatch)},
    };
    const jint rc = env->RegisterNatives(cls, kMethods, sizeof(kMethods) / sizeof(kMethods[0]));
    env->DeleteLocalRef(cls);
    return rc == JNI_OK;
}

}  // namespace PortMultiplayer
