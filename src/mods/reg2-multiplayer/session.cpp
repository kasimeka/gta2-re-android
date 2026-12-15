#include "mods/reg2-multiplayer/session.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wswitch"
#include <reg2_net/bitstream.hpp>
#include <reg2_schema/decoder.hpp>
#include <reg2_schema/schema.hpp>
#include <reg2_transport/transport.hpp>
#pragma clang diagnostic pop

#if defined(__ANDROID__) && !defined(GTA2_HOST_TEST)
#include <android/log.h>
#define MP_LOG(...) __android_log_print(ANDROID_LOG_INFO, "gta2_mp", __VA_ARGS__)
#else
#define MP_LOG(...) ((void)0)
#endif
#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace PortMultiplayer {
namespace {

std::mutex g_mutex;
std::unique_ptr<net::Transport> g_transport;
std::optional<uint32_t> g_server_peer;
std::thread g_poll_thread;
SessionEventCallback g_event_cb = nullptr;

std::atomic<SessionPhase> g_phase{SessionPhase::Idle};
std::atomic<bool> g_running{false};
std::atomic<bool> g_welcomed{false};
std::atomic<bool> g_has_pending_welcome{false};
std::atomic<bool> g_has_pending_map_change{false};
std::atomic<uint32_t> g_latest_snap_tick{0};
std::atomic<uint32_t> g_last_ack_cmd_tick{0};
std::atomic<uint32_t> g_rtt_ms{0};

std::vector<std::string> g_peers;
std::string g_host_addr;
std::string g_map_name;
std::string g_last_reject_reason;
int g_port = net::kDefaultPort;
bool g_is_host = false;
uint8_t g_local_slot = 0;
uint8_t g_police_on = 0;
uint8_t g_game_type = 1;
uint32_t g_frag_limit = 0;
uint16_t g_time_limit_min = 0;
std::optional<uint16_t> g_server_game{};
net::Welcome g_pending_welcome{};
net::MapChange g_pending_map_change{};

SpscRing<WorldFrame, kWorldRingSize> g_world_ring;
SpscRing<net::InputCmd, kCmdRingSize> g_cmd_ring;
struct QueuedChatKey {
    uint16_t dik = 0;
    uint16_t typed = 0;
};
SpscRing<QueuedChatKey, 128> g_chat_keys;
WorldFrame g_net_world_scratch{};

reg2_schema::SnapshotReassembler g_reassembler;
reg2_schema::SnapshotDecoder g_decoder;
bool g_logged_first_snapshot = false;

std::array<net::InputCmd, kCmdRedundancy> g_cmd_history{};
size_t g_cmd_count = 0;
uint32_t g_last_cmd_tick = 0;

std::array<WorldFrame, 2> g_scoreboard_buf{};
std::atomic<uint8_t> g_scoreboard_idx{0};
std::atomic<bool> g_scoreboard_valid{false};
std::array<std::atomic<uint16_t>, net::kMaxPlayers> g_player_pings{};

struct StoredChatEntry {
    char text[96]{};
    uint8_t senderSlot = 0xFF;
    bool isNotice = false;
    int64_t expireMs = 0;
};
struct ChatRingState {
    std::array<StoredChatEntry, kMaxChatLines> entries{};
    size_t count = 0;
};
std::array<ChatRingState, 2> g_chat_buf{};
std::atomic<uint8_t> g_chat_idx{0};
std::array<bool, net::kMaxPlayers> g_prev_chatting{};
std::array<std::array<char, 80>, net::kMaxPlayers> g_prev_chat_text{};

int64_t now_steady_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void push_chat_line(const char* text, uint8_t senderSlot, bool isNotice) {
    if (text == nullptr || text[0] == '\0') {
        return;
    }
    const uint8_t curIdx = g_chat_idx.load(std::memory_order_relaxed);
    const uint8_t nextIdx = static_cast<uint8_t>(1u - curIdx);
    ChatRingState& dst = g_chat_buf[nextIdx];
    dst = g_chat_buf[curIdx];
    if (dst.count >= kMaxChatLines) {
        for (size_t i = 1; i < kMaxChatLines; ++i) {
            dst.entries[i - 1] = dst.entries[i];
        }
        dst.count = kMaxChatLines - 1;
    }
    StoredChatEntry& e = dst.entries[dst.count++];
    std::snprintf(e.text, sizeof(e.text), "%s", text);
    e.senderSlot = senderSlot;
    e.isNotice = isNotice;
    e.expireMs = now_steady_ms() + 14000;
    g_chat_idx.store(nextIdx, std::memory_order_release);
}

void emit_event(SessionEventKind kind, int port, const std::string& host, bool isHost,
                const std::vector<std::string>& peers) {
    if (g_event_cb != nullptr) {
        g_event_cb(kind, port, host, isHost, peers);
    }
}

uint32_t file_crc32(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    uLong crc = crc32(0L, Z_NULL, 0);
    std::array<uint8_t, 4096> buf{};
    size_t n = 0;
    while ((n = fread(buf.data(), 1, buf.size(), f)) > 0) {
        crc = crc32(crc, buf.data(), static_cast<uInt>(n));
    }
    fclose(f);
    return static_cast<uint32_t>(crc);
}

void send_hello(uint32_t peer, const std::string& name) {
    net::Hello hello{};
    hello.version = net::kProtocolVersion;
    hello.build = "0.10.0 93de89380a";
    hello.carInfo = file_crc32("data/nyc.gci");
    hello.name = name.empty() ? "Player" : name;
    net::BitWriter w;
    net::WriteHello(w, hello);
    g_transport->Send(peer, net::kChannelReliable, w.Data().data(), w.ByteCount(), true);
    g_transport->Flush();
}

void push_decoded_snapshot(const net::Snapshot& snap, uint32_t lastCmdTick, const char* kind) {
    (void)kind;
    if (g_has_pending_map_change.load(std::memory_order_acquire)) {
        return;
    }
    ExtractWorldFrame(snap, g_net_world_scratch);
    if (g_net_world_scratch.gameGen.has_value()) {
        if (!g_server_game.has_value()) {
            g_server_game = *g_net_world_scratch.gameGen;
        } else if (*g_net_world_scratch.gameGen != *g_server_game) {
            return;
        }
    }
    g_latest_snap_tick.store(snap.tick, std::memory_order_release);
    if (lastCmdTick > 0) {
        g_last_ack_cmd_tick.store(lastCmdTick, std::memory_order_release);
    }
    g_net_world_scratch.lastCmdTick = lastCmdTick;
    g_world_ring.Push(g_net_world_scratch);

    // Watch player chat fields: when chatting flips 1 -> 0 with non-empty text, push a read-only chat line.
    for (const net::EntityState& e : snap.entities) {
        if (e.type != reg2_schema::kEntityPlayer || e.id < 1 || e.id > net::kMaxPlayers) {
            continue;
        }
        const size_t slot = static_cast<size_t>(e.id - 1);
        const bool chatting = e.f[reg2_schema::kPlayerChatting] != 0;
        if (chatting) {
            char buf[80]{};
            size_t len = 0;
            for (; len < 78; ++len) {
                const uint32_t word = static_cast<uint32_t>(e.f[reg2_schema::kPlayerChat + static_cast<int>(len / 4)]);
                const char ch = static_cast<char>((word >> ((len % 4) * 8)) & 0xFFu);
                if (ch == '\0') {
                    break;
                }
                buf[len] = (ch >= 32 && ch < 127) ? ch : ' ';
            }
            buf[len] = '\0';
            if (len > 0) {
                std::memcpy(g_prev_chat_text[slot].data(), buf, len + 1);
            }
        } else if (g_prev_chatting[slot] && g_prev_chat_text[slot][0] != '\0') {
            const auto& psOpt = g_net_world_scratch.players[slot];
            const char* name = (psOpt.has_value() && psOpt->name[0] != '\0') ? psOpt->name.data() : "Player";
            char line[96];
            std::snprintf(line, sizeof(line), "%.14s: %.76s", name, g_prev_chat_text[slot].data());
            push_chat_line(line, static_cast<uint8_t>(slot), false);
            g_prev_chat_text[slot][0] = '\0';
        }
        g_prev_chatting[slot] = chatting;
    }

    const uint8_t nextIdx = static_cast<uint8_t>(1u - g_scoreboard_idx.load(std::memory_order_relaxed));
    g_scoreboard_buf[nextIdx] = g_net_world_scratch;
    g_scoreboard_idx.store(nextIdx, std::memory_order_release);
    g_scoreboard_valid.store(true, std::memory_order_release);

    if (!g_logged_first_snapshot) {
        g_logged_first_snapshot = true;
        MP_LOG("First snapshot%s tick=%u players=%u cars=%u peds=%u", kind,
               g_net_world_scratch.tick,
               static_cast<unsigned>(g_net_world_scratch.playerCount),
               static_cast<unsigned>(g_net_world_scratch.carCount),
               static_cast<unsigned>(g_net_world_scratch.pedCount));
    }
}

void handle_packet(const net::TransportEvent& ev) {
    if (ev.data.empty()) {
        return;
    }
    net::BitReader r(ev.data.data(), ev.data.size());
    const uint32_t type = r.Bits(8);
    if (type == net::kMsgSnapshot) {
        net::BitReader peek(ev.data.data(), ev.data.size());
        peek.Bits(8);
        net::SnapshotHeader hdr{};
        const uint32_t lastCmdTick = net::ReadSnapshotHeader(peek, hdr) ? hdr.lastCmdTick : 0u;
        net::Snapshot snap{};
        if (g_decoder.Decode(r, snap)) {
            push_decoded_snapshot(snap, lastCmdTick, "");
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
            if (g_reassembler.FeedPart(tick, static_cast<uint8_t>(index), static_cast<uint8_t>(count), piece,
                                       whole)) {
                net::BitReader wr(whole.data(), whole.size());
                if (wr.Bits(8) == net::kMsgSnapshot) {
                    net::BitReader peek(whole.data(), whole.size());
                    peek.Bits(8);
                    net::SnapshotHeader hdr{};
                    const uint32_t lastCmdTick = net::ReadSnapshotHeader(peek, hdr) ? hdr.lastCmdTick : 0u;
                    net::Snapshot snap{};
                    if (g_decoder.Decode(wr, snap)) {
                        push_decoded_snapshot(snap, lastCmdTick, " (part)");
                    }
                }
            }
        }
        return;
    }
    if (type == net::kMsgPings) {
        net::Pings pings{};
        if (net::ReadPings(r, pings)) {
            for (size_t i = 0; i < static_cast<size_t>(net::kMaxPlayers); ++i) {
                g_player_pings[i].store(pings.ms[i], std::memory_order_relaxed);
            }
        }
        return;
    }
    if (type == net::kMsgNotice) {
        std::string text;
        if (net::ReadText(r, text) && !text.empty()) {
            push_chat_line(text.c_str(), 0xFF, true);
        }
        return;
    }
    if (type == net::kMsgReject) {
        net::Reject reject{};
        const bool ok = net::ReadReject(r, reject);
        MP_LOG("Reject ok=%d reason='%s'", ok ? 1 : 0, reject.reason.c_str());
        if (ok && !reject.reason.empty()) {
            g_last_reject_reason = reject.reason;
        }
        return;
    }
    if (type == net::kMsgMapChange && g_welcomed.load(std::memory_order_acquire)) {
        net::MapChange mc{};
        const bool ok = net::ReadMapChange(r, mc);
        MP_LOG("MapChange ok=%d map=%s gmp=%s sty=%s scr=%s game=%u slot=%u players=%u", ok ? 1 : 0, mc.map.c_str(),
               mc.gmp.c_str(), mc.sty.c_str(), mc.scr.c_str(), static_cast<unsigned>(mc.game),
               static_cast<unsigned>(mc.slot), static_cast<unsigned>(mc.players));
        if (ok && !mc.gmp.empty() && !mc.sty.empty() && !mc.scr.empty()) {
            g_server_game = mc.game;
            g_local_slot = mc.slot;
            g_map_name = mc.map;
            g_pending_map_change = mc;
            g_world_ring.Clear();
            g_cmd_ring.Clear();
            g_reassembler.Reset();
            g_logged_first_snapshot = false;
            g_latest_snap_tick.store(0, std::memory_order_release);
            g_last_ack_cmd_tick.store(0, std::memory_order_release);
            g_scoreboard_valid.store(false, std::memory_order_release);
            g_cmd_count = 0;
            g_last_cmd_tick = 0;
            g_has_pending_map_change.store(true, std::memory_order_release);
            char notice[96];
            std::snprintf(notice, sizeof(notice), "Changing map to %.60s...", mc.map.c_str());
            push_chat_line(notice, 0xFF, true);
        }
        return;
    }
    if (type == net::kMsgWelcome && !g_welcomed.load()) {
        net::Welcome welcome{};
        const bool ok = net::ReadWelcome(r, welcome);
        MP_LOG("ReadWelcome ok=%d ver=%u map=%s game=%u", ok ? 1 : 0, welcome.version, welcome.map.c_str(),
               static_cast<unsigned>(welcome.game));
        if (ok && welcome.version == net::kProtocolVersion) {
            g_welcomed.store(true);
            g_phase.store(SessionPhase::Welcomed, std::memory_order_release);
            g_local_slot = welcome.slot;
            g_police_on = welcome.police;
            g_game_type = welcome.gameType;
            g_frag_limit = welcome.fragLimit;
            g_time_limit_min = welcome.timeLimitMin;
            g_map_name = welcome.map;
            g_server_game = welcome.game;
            g_pending_welcome = welcome;
            g_has_pending_welcome.store(true);
            g_peers = {welcome.name.empty() ? "Player" : welcome.name};
            emit_event(SessionEventKind::Joined, g_port, g_host_addr, false, g_peers);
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
            has_event = g_transport->Wait(ev, 5);
            if (!connected && std::chrono::steady_clock::now() - connect_start > std::chrono::seconds(5)) {
                g_running.store(false);
                emit_event(SessionEventKind::Failed, g_port, g_host_addr, false, {});
                return;
            }
            while (has_event) {
                switch (ev.type) {
                    case net::TransportEvent::kConnect:
                        MP_LOG("kConnect peer=%u", ev.peer);
                        connected = true;
                        g_server_peer = ev.peer;
                        if (!g_is_host) {
                            send_hello(ev.peer, g_peers.empty() ? "Player" : g_peers.front());
                        } else if (g_peers.size() < static_cast<size_t>(net::kMaxPlayers)) {
                            g_peers.push_back("Peer " + std::to_string(g_peers.size()));
                            emit_event(SessionEventKind::PeersUpdated, g_port, g_host_addr, true, g_peers);
                        }
                        break;
                    case net::TransportEvent::kDisconnect:
                        MP_LOG("kDisconnect peer=%u", ev.peer);
                        if (!g_is_host) {
                            g_server_peer.reset();
                            g_phase.store(SessionPhase::Idle, std::memory_order_release);
                            g_running.store(false);
                            emit_event(SessionEventKind::Failed, g_port, g_last_reject_reason, false, {});
                            return;
                        }
                        break;
                    case net::TransportEvent::kReceive:
                        handle_packet(ev);
                        break;
                    case net::TransportEvent::kNone:
                        break;
                }
                has_event = g_transport->Poll(ev);
            }
            if (g_welcomed.load() && !g_is_host && g_server_peer.has_value()) {
                const uint32_t rttMs = g_transport->RoundTripMs(*g_server_peer);
                g_rtt_ms.store(rttMs, std::memory_order_release);
                net::InputCmd cmd{};
                bool poppedAny = false;
                while (g_cmd_ring.Pop(cmd)) {
                    if (g_cmd_count > 0 && cmd.tick != g_last_cmd_tick + 1) {
                        g_cmd_count = 0;
                    }
                    g_last_cmd_tick = cmd.tick;
                    g_cmd_history[g_cmd_count % kCmdRedundancy] = cmd;
                    ++g_cmd_count;
                    poppedAny = true;
                }
                if (poppedAny) {
                    const size_t sendCount = g_cmd_count < kCmdRedundancy ? g_cmd_count : kCmdRedundancy;
                    std::array<net::InputCmd, kCmdRedundancy> ordered{};
                    const size_t oldest = g_cmd_count - sendCount;
                    for (size_t i = 0; i < sendCount; ++i) {
                        ordered[i] = g_cmd_history[(oldest + i) % kCmdRedundancy];
                    }
                    const uint32_t latest = g_decoder.LatestTick();
                    net::BitWriter w;
                    net::WriteCommands(w, latest, ordered.data(), static_cast<int>(sendCount));
                    g_transport->Send(*g_server_peer, net::kChannelUnreliable, w.Data().data(), w.ByteCount(),
                                      false);
                    g_transport->Flush();
                    static bool s_logged_first_cmd = false;
                    if (!s_logged_first_cmd) {
                        s_logged_first_cmd = true;
                        MP_LOG("First InputCmd sent peer=%u tick=%u rtt=%u buttons=0x%x",
                               *g_server_peer, cmd.tick, rttMs, cmd.buttons);
                    }
                }
            }
        }
    }
}

void stop_session_locked() {
    g_running.store(false);
    g_phase.store(SessionPhase::Idle, std::memory_order_release);
    g_welcomed.store(false);
    g_has_pending_welcome.store(false);
    g_has_pending_map_change.store(false);
    g_server_game.reset();
    if (g_poll_thread.joinable()) {
        g_mutex.unlock();
        g_poll_thread.join();
        g_mutex.lock();
    }
    g_transport.reset();
    g_server_peer.reset();
    g_peers.clear();
    g_map_name.clear();
    g_last_reject_reason.clear();
    g_world_ring.Clear();
    g_cmd_ring.Clear();
    g_chat_keys.Clear();
    g_reassembler.Reset();
    g_decoder.Reset();
    g_logged_first_snapshot = false;
    g_latest_snap_tick.store(0, std::memory_order_release);
    g_last_ack_cmd_tick.store(0, std::memory_order_release);
    g_rtt_ms.store(0, std::memory_order_release);
    g_scoreboard_valid.store(false, std::memory_order_release);
    g_chat_buf[0] = ChatRingState{};
    g_chat_buf[1] = ChatRingState{};
    g_chat_idx.store(0, std::memory_order_release);
    g_prev_chatting.fill(false);
    for (auto& t : g_prev_chat_text) {
        t[0] = '\0';
    }
    for (auto& p : g_player_pings) {
        p.store(0, std::memory_order_relaxed);
    }
    g_cmd_count = 0;
    g_last_cmd_tick = 0;
}

}  // namespace

void SetSessionEventCallback(SessionEventCallback cb) {
    g_event_cb = cb;
}

void StartHostSession(int port, const std::string& playerName) {
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();
    std::string err;
    g_transport.reset(net::CreateServerTransport(static_cast<uint16_t>(port),
                                                 static_cast<uint32_t>(net::kMaxPlayers), &err));
    if (!g_transport) {
        emit_event(SessionEventKind::Failed, port, "0.0.0.0", true, {});
        return;
    }
    g_is_host = true;
    g_phase.store(SessionPhase::Hosting, std::memory_order_release);
    g_port = port;
    g_host_addr = "0.0.0.0";
    g_peers = {playerName};
    g_running.store(true);
    g_poll_thread = std::thread(poll_loop);
    emit_event(SessionEventKind::HostStarted, g_port, g_host_addr, true, g_peers);
}

void StartJoinSession(const std::string& host, int port, const std::string& playerName) {
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();
    std::string err;
    g_transport.reset(net::CreateClientTransport(host.c_str(), static_cast<uint16_t>(port), &err));
    if (!g_transport) {
        emit_event(SessionEventKind::Failed, port, host, false, {});
        return;
    }
    g_is_host = false;
    g_phase.store(SessionPhase::Connecting, std::memory_order_release);
    g_port = port;
    g_host_addr = host;
    g_peers = {playerName};
    g_running.store(true);
    g_poll_thread = std::thread(poll_loop);
}

void StopSession() {
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_session_locked();
    emit_event(SessionEventKind::Left, 0, "", false, {});
}

bool HasPendingWelcome() {
    return g_has_pending_welcome.load();
}

bool TakePendingWelcome(net::Welcome& out) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_has_pending_welcome.load()) {
        return false;
    }
    out = g_pending_welcome;
    g_has_pending_welcome.store(false);
    return true;
}

bool HasPendingMapChange() {
    return g_has_pending_map_change.load(std::memory_order_acquire);
}

bool TakePendingMapChange(net::MapChange& out) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_has_pending_map_change.load(std::memory_order_acquire)) {
        return false;
    }
    out = g_pending_map_change;
    g_has_pending_map_change.store(false, std::memory_order_release);
    return true;
}

void EnqueueLocalInput(uint32_t tick, uint32_t buttons) {
    uint16_t typed = 0;
    QueuedChatKey key{};
    if (g_chat_keys.Pop(key)) {
        constexpr uint32_t kKeyEventBits = 0x3FF000u;
        constexpr uint32_t kKeyDownBit = 0x200000u;
        buttons = (buttons & ~kKeyEventBits) | kKeyDownBit | ((static_cast<uint32_t>(key.dik) & 0x1FFu) << 12u);
        typed = key.typed;
    }
    g_cmd_ring.Push(net::InputCmd{tick, buttons, typed});
}

void SendChatMessage(const std::string& text) {
    if (text.empty() || !g_welcomed.load(std::memory_order_acquire)) {
        return;
    }
    if (text[0] == '/') {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_transport && g_server_peer.has_value()) {
            net::BitWriter w;
            net::WriteText(w, net::kMsgCommand, text);
            g_transport->Send(*g_server_peer, net::kChannelReliable, w.Data().data(), w.ByteCount(), true);
            g_transport->Flush();
        }
        push_chat_line(text.c_str(), g_local_slot, true);
        return;
    }
    constexpr uint16_t kDikF10 = 0x44u;
    constexpr uint16_t kDikA = 0x1Eu;
    constexpr uint16_t kDikReturn = 0x1Cu;
    g_chat_keys.Push(QueuedChatKey{kDikF10, 0});
    const size_t maxLen = std::min<size_t>(text.size(), 78u);
    for (size_t i = 0; i < maxLen; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c >= 32u && c < 127u) {
            g_chat_keys.Push(QueuedChatKey{kDikA, static_cast<uint16_t>(c)});
        }
    }
    g_chat_keys.Push(QueuedChatKey{kDikReturn, 0});

    char echo[96];
    const char* name = "Me";
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_peers.empty() && !g_peers.front().empty()) {
            name = g_peers.front().c_str();
        }
        std::snprintf(echo, sizeof(echo), "%.14s: %.76s", name, text.c_str());
    }
    push_chat_line(echo, g_local_slot, false);
}

bool PopWorld(WorldFrame& out) {
    return g_world_ring.Pop(out);
}

bool PopLatestWorld(WorldFrame& out) {
    return g_world_ring.PopLatest(out);
}

uint32_t LatestSnapTick() {
    return g_latest_snap_tick.load(std::memory_order_acquire);
}

uint32_t LastAckedCmdTick() {
    return g_last_ack_cmd_tick.load(std::memory_order_acquire);
}

uint32_t CurrentRttMs() {
    return g_rtt_ms.load(std::memory_order_acquire);
}

SessionPhase CurrentPhase() {
    return g_phase.load(std::memory_order_acquire);
}

uint8_t LocalSlot() {
    return g_local_slot;
}

uint8_t PoliceEnabled() {
    return g_police_on;
}

uint8_t GameType() {
    return g_game_type;
}

uint32_t FragLimit() {
    return g_frag_limit;
}

uint16_t TimeLimitMin() {
    return g_time_limit_min;
}

void FormatObjective(uint8_t gameType, uint32_t fragLimit, uint16_t timeLimitMin, char* out, size_t outSize) {
    if (out == nullptr || outSize == 0) {
        return;
    }
    if (gameType == 1) {
        if (fragLimit > 0) {
            std::snprintf(out, outSize, "FIRST TO %u KILLS", static_cast<unsigned>(fragLimit));
        } else {
            std::snprintf(out, outSize, "MOST KILLS (%u MIN)", static_cast<unsigned>(timeLimitMin));
        }
    } else if (gameType == 2) {
        if (fragLimit > 0) {
            std::snprintf(out, outSize, "FIRST TO $%u", static_cast<unsigned>(fragLimit));
        } else {
            std::snprintf(out, outSize, "MOST MONEY (%u MIN)", static_cast<unsigned>(timeLimitMin));
        }
    } else if (gameType == 3) {
        std::snprintf(out, outSize, "TAG (%u MIN)", static_cast<unsigned>(timeLimitMin));
    } else {
        std::snprintf(out, outSize, "MULTIPLAYER (%u MIN)", static_cast<unsigned>(timeLimitMin));
    }
}

void GameObjective(char* out, size_t outSize) {
    FormatObjective(g_game_type, g_frag_limit, g_time_limit_min, out, outSize);
}

void SnapshotScoreboard(ScoreboardSnapshot& out) {
    out.headerLeft[0] = '\0';
    out.headerRight[0] = '\0';
    out.rowCount = 0;
    if (!g_scoreboard_valid.load(std::memory_order_acquire)) {
        return;
    }
    const uint8_t idx = g_scoreboard_idx.load(std::memory_order_acquire);
    const WorldFrame& w = g_scoreboard_buf[idx];
    const uint32_t mins = w.secondsLeft / 60u;
    const uint32_t secs = w.secondsLeft % 60u;
    char obj[64];
    GameObjective(obj, sizeof(obj));
    std::snprintf(out.headerLeft, sizeof(out.headerLeft), "%s  %s",
                  g_map_name.empty() ? "MP" : g_map_name.c_str(), obj);
    std::snprintf(out.headerRight, sizeof(out.headerRight), "%u:%02u",
                  static_cast<unsigned>(mins), static_cast<unsigned>(secs));

    std::array<const NetPlayerState*, net::kMaxPlayers> rows{};
    size_t count = 0;
    for (const auto& opt : w.players) {
        if (opt.has_value()) {
            rows[count++] = &(*opt);
        }
    }
    std::sort(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(count),
              [](const NetPlayerState* a, const NetPlayerState* b) {
                  if (a->frags != b->frags) return a->frags > b->frags;
                  if (a->points != b->points) return a->points > b->points;
                  return a->money > b->money;
              });
    for (size_t i = 0; i < count; ++i) {
        const NetPlayerState* p = rows[i];
        const bool isDead = (p->state & reg2_schema::kPlayerDead) != 0;
        const uint16_t ping = g_player_pings[p->serverSlot].load(std::memory_order_relaxed);
        ScoreboardRow& dst = out.rows[out.rowCount++];
        dst.isLocal = (p->serverSlot == g_local_slot);
        dst.isDead = isDead;
        std::snprintf(dst.name, sizeof(dst.name), "%.14s", p->name.data());
        std::snprintf(dst.frags, sizeof(dst.frags), "%d", static_cast<int>(p->frags));
        std::snprintf(dst.money, sizeof(dst.money), "$%d", p->money);
        if (isDead) {
            std::snprintf(dst.status, sizeof(dst.status), "DEAD");
        } else if (ping == net::kPingBot) {
            std::snprintf(dst.status, sizeof(dst.status), "BOT");
        } else if (ping > 0 && ping < net::kPingBot) {
            std::snprintf(dst.status, sizeof(dst.status), "%ums", static_cast<unsigned>(ping));
        } else {
            dst.status[0] = '\0';
        }
    }
}

void SnapshotChat(ChatSnapshot& out) {
    out.lineCount = 0;
    const int64_t now = now_steady_ms();
    const ChatRingState& st = g_chat_buf[g_chat_idx.load(std::memory_order_acquire)];
    for (size_t i = 0; i < st.count && out.lineCount < kMaxChatLines; ++i) {
        if (st.entries[i].expireMs > now && st.entries[i].text[0] != '\0') {
            ChatLine& dst = out.lines[out.lineCount++];
            std::memcpy(dst.text, st.entries[i].text, sizeof(dst.text));
            dst.senderSlot = st.entries[i].senderSlot;
            dst.isNotice = st.entries[i].isNotice;
        }
    }
}

void FormatScoreboard(std::string& out) {
    out.clear();
    if (!g_scoreboard_valid.load(std::memory_order_acquire)) {
        return;
    }
    const uint8_t idx = g_scoreboard_idx.load(std::memory_order_acquire);
    const WorldFrame& w = g_scoreboard_buf[idx];
    const uint32_t mins = w.secondsLeft / 60u;
    const uint32_t secs = w.secondsLeft % 60u;
    char obj[64];
    GameObjective(obj, sizeof(obj));
    char header[160];
    std::snprintf(header, sizeof(header), "%s  %s  %u:%02u",
                  g_map_name.empty() ? "Multiplayer" : g_map_name.c_str(), obj, mins, secs);
    out = header;

    std::array<const NetPlayerState*, net::kMaxPlayers> rows{};
    size_t count = 0;
    for (const auto& opt : w.players) {
        if (opt.has_value()) {
            rows[count++] = &(*opt);
        }
    }
    std::sort(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(count),
              [](const NetPlayerState* a, const NetPlayerState* b) {
                  if (a->frags != b->frags) return a->frags > b->frags;
                  if (a->points != b->points) return a->points > b->points;
                  return a->money > b->money;
              });
    for (size_t i = 0; i < count; ++i) {
        const NetPlayerState* p = rows[i];
        const bool isLocal = (p->serverSlot == g_local_slot);
        const bool isDead = (p->state & reg2_schema::kPlayerDead) != 0;
        const uint16_t ping = g_player_pings[p->serverSlot].load(std::memory_order_relaxed);
        char flags[24];
        if (ping == net::kPingBot) {
            std::snprintf(flags, sizeof(flags), "%s", isDead ? "BOT DEAD" : "BOT");
        } else if (ping > 0 && ping < net::kPingBot) {
            std::snprintf(flags, sizeof(flags), isDead ? "%ums DEAD" : "%ums", static_cast<unsigned>(ping));
        } else {
            std::snprintf(flags, sizeof(flags), "%s", isDead ? "DEAD" : "");
        }
        char line[160];
        std::snprintf(line, sizeof(line), "\n%d\t%s\t%d\t%u\t%d\t%s",
                      isLocal ? 1 : 0, p->name.data(), static_cast<int>(p->frags),
                      static_cast<unsigned>(p->deaths), p->money, flags);
        out += line;
    }
}

constexpr Vec3Raw SanitizeRawPos(int32_t x, int32_t y, int32_t z) {
    constexpr int32_t kMapMaxRaw = 256 << 14;
    constexpr int32_t kZMaxRaw = 8 << 14;
    return Vec3Raw{
        std::clamp(x, 0, kMapMaxRaw),
        std::clamp(y, 0, kMapMaxRaw),
        std::clamp(z, 0, kZMaxRaw),
    };
}

void ExtractWorldFrame(const net::Snapshot& snap, WorldFrame& out) {
    out.tick = snap.tick;
    out.secondsLeft = 0;
    out.round = 0;
    out.gameGen.reset();
    out.playerCount = 0;
    out.carCount = 0;
    out.pedCount = 0;
    for (auto& p : out.players) {
        p.reset();
    }

    for (const net::EntityState& e : snap.entities) {
        if (e.type == reg2_schema::kEntityWorld) {
            out.secondsLeft = static_cast<uint32_t>(e.f[reg2_schema::kWorldSecondsLeft]);
            out.round = static_cast<uint16_t>(e.f[reg2_schema::kWorldRound]);
            out.gameGen = static_cast<uint16_t>(e.f[reg2_schema::kWorldGame]);
        } else if (e.type == reg2_schema::kEntityPlayer && e.id >= 1 && e.id <= net::kMaxPlayers) {
            const uint8_t slot = static_cast<uint8_t>(e.id - 1);
            NetPlayerState& p = out.players[slot].emplace();
            p.serverSlot = slot;
            p.pose.pos = SanitizeRawPos(e.f[reg2_schema::kPlayerX], e.f[reg2_schema::kPlayerY],
                                        e.f[reg2_schema::kPlayerZ]);
            p.pose.rot = static_cast<int16_t>(e.f[reg2_schema::kPlayerRot]);
            p.buttons = static_cast<uint32_t>(e.f[reg2_schema::kPlayerButtons]);
            p.health = static_cast<int16_t>(e.f[reg2_schema::kPlayerHealth]);
            p.weapon = static_cast<uint8_t>(e.f[reg2_schema::kPlayerWeapon]);
            if (p.weapon >= 1 && p.weapon <= reg2_schema::kPlayerWeapons) {
                p.weaponAmmo = static_cast<uint16_t>(e.f[reg2_schema::kPlayerAmmo0 + (p.weapon - 1)]);
            } else {
                p.weaponAmmo = 0;
            }
            p.reloadTimer = static_cast<uint8_t>(e.f[reg2_schema::kPlayerReload]);
            p.wantedPoints = static_cast<int16_t>(e.f[reg2_schema::kPlayerWanted]);
            static_assert(kPowerUpCount == reg2_schema::kPowerUps);
            for (size_t k = 0; k < kPowerUpCount; ++k) {
                p.powerUpTimers[k] = static_cast<uint16_t>(e.f[reg2_schema::kPlayerPowerUp + static_cast<int>(k)]);
            }
            p.frags = static_cast<int16_t>(e.f[reg2_schema::kPlayerFrags]);
            p.points = e.f[reg2_schema::kPlayerPoints];
            p.money = e.f[reg2_schema::kPlayerMoney];
            p.state = static_cast<uint8_t>(e.f[reg2_schema::kPlayerState]);
            p.deaths = static_cast<uint8_t>(e.f[reg2_schema::kPlayerDeaths]);
            p.deathEvents = static_cast<uint8_t>(e.f[reg2_schema::kPlayerDeathEvents]);
            p.killer = static_cast<uint8_t>(e.f[reg2_schema::kPlayerKiller]);
            const uint32_t carRef = static_cast<uint32_t>(e.f[reg2_schema::kPlayerCar]);
            const bool inCar = e.f[reg2_schema::kPlayerInCar] != 0 && carRef != 0;
            p.carNetId = inCar ? std::optional<uint32_t>{kCarIdBase + (carRef - 1u)} : std::nullopt;
            for (int w = 0; w < 4; ++w) {
                const uint32_t word = static_cast<uint32_t>(e.f[reg2_schema::kPlayerName + w]);
                for (int b = 0; b < 4; ++b) {
                    const size_t idx = static_cast<size_t>(w * 4 + b);
                    if (idx < kPlayerNameCapacity) {
                        p.name[idx] = static_cast<char>((word >> (b * 8)) & 0xFFu);
                    }
                }
            }
            p.name[kPlayerNameCapacity] = '\0';
            ++out.playerCount;
        } else if (e.type == reg2_schema::kEntityCar && out.carCount < kMaxNetCars) {
            NetCarState& c = out.cars[out.carCount++];
            c.netId = e.id;
            c.pose.pos = SanitizeRawPos(e.f[reg2_schema::kCarX], e.f[reg2_schema::kCarY], e.f[reg2_schema::kCarZ]);
            c.pose.rot = static_cast<int16_t>(e.f[reg2_schema::kCarRot]);
            c.model = static_cast<uint8_t>(e.f[reg2_schema::kCarModel]);
            c.damage = static_cast<uint16_t>(e.f[reg2_schema::kCarDamage]);
            c.remap = e.f[reg2_schema::kCarRemap] >= 0
                          ? std::optional<int16_t>{static_cast<int16_t>(e.f[reg2_schema::kCarRemap])}
                          : std::nullopt;
            c.wrecked = static_cast<uint8_t>(e.f[reg2_schema::kCarWrecked]);
            c.flags = static_cast<uint16_t>(e.f[reg2_schema::kCarFlags]);
            // reG2/port/net/engine/cars.cpp kPhysics offsets: mCp1.x=13, mLinvel1=(15,16), mAngVelRad=27
            c.hasPhysics = e.f[reg2_schema::kCarPhysics + 13] != 0;
            if (c.hasPhysics) {
                c.linvelX = e.f[reg2_schema::kCarPhysics + 15];
                c.linvelY = e.f[reg2_schema::kCarPhysics + 16];
                c.angVel = e.f[reg2_schema::kCarPhysics + 27];
            } else {
                c.linvelX = 0;
                c.linvelY = 0;
                c.angVel = 0;
            }
        } else if (e.type == reg2_schema::kEntityPed && out.pedCount < kMaxNetPeds) {
            NetPedState& ped = out.peds[out.pedCount++];
            ped.netId = e.id;
            ped.pose.pos = SanitizeRawPos(e.f[reg2_schema::kPedX], e.f[reg2_schema::kPedY], e.f[reg2_schema::kPedZ]);
            ped.pose.rot = static_cast<int16_t>(e.f[reg2_schema::kPedRot]);
            ped.remap = static_cast<uint8_t>(e.f[reg2_schema::kPedRemap]);
            const uint32_t carRef = static_cast<uint32_t>(e.f[reg2_schema::kPedCar]);
            ped.carNetId = carRef != 0 ? std::optional<uint32_t>{kCarIdBase + (carRef - 1u)} : std::nullopt;
        }
    }
}

}  // namespace PortMultiplayer
