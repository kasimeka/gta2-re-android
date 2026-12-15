#include "mods/reg2-multiplayer/client_policy.h"
#include "mods/reg2-multiplayer/reconcile.h"
#include "mods/reg2-multiplayer/session.h"
#include "mods/reg2-multiplayer/types.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#include <reg2_net/bitstream.hpp>
#include <reg2_net/protocol.hpp>
#include <reg2_net/snapshot.hpp>
#include <reg2_schema/schema.hpp>
#include <reg2_transport/transport.hpp>
#pragma clang diagnostic pop

#include <cassert>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <variant>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #cond); \
            std::abort();                                                        \
        }                                                                        \
    } while (0)

using namespace PortMultiplayer;

namespace {

void TestExtractWorldFrameSanitizesAndDecodes() {
    net::Snapshot snap{};
    snap.tick = 100;

    net::EntityState p{};
    p.type = reg2_schema::kEntityPlayer;
    p.id = 1;
    p.f[reg2_schema::kPlayerX] = INT32_MAX;
    p.f[reg2_schema::kPlayerY] = -50000;
    p.f[reg2_schema::kPlayerZ] = 999999;
    p.f[reg2_schema::kPlayerInCar] = 1;
    p.f[reg2_schema::kPlayerCar] = 42;           // CarRef = mCarId + 1 -> mCarId = 41
    p.f[reg2_schema::kPlayerDeathEvents] = 3;
    p.f[reg2_schema::kPlayerKiller] = 2;
    p.f[reg2_schema::kPlayerName] = 0x44434241;  // "ABCD"
    snap.entities.push_back(p);

    net::EntityState c{};
    c.type = reg2_schema::kEntityCar;
    c.id = kCarIdBase + 41u;
    c.f[reg2_schema::kCarX] = 50 << 14;
    c.f[reg2_schema::kCarY] = 60 << 14;
    c.f[reg2_schema::kCarZ] = 2 << 14;
    c.f[reg2_schema::kCarPhysics + 13] = 50 << 14;  // mCp1.x != 0 -> hasPhysics
    c.f[reg2_schema::kCarPhysics + 15] = 1234;      // mLinvel1.x
    c.f[reg2_schema::kCarPhysics + 16] = -5678;     // mLinvel1.y
    c.f[reg2_schema::kCarPhysics + 27] = 90;        // mAngVelRad
    snap.entities.push_back(c);

    WorldFrame frame{};
    ExtractWorldFrame(snap, frame);

    CHECK(frame.players[0].has_value());
    CHECK(frame.players[0]->pose.pos.x == (256 << 14));
    CHECK(frame.players[0]->pose.pos.y == 0);
    CHECK(frame.players[0]->pose.pos.z == (8 << 14));
    CHECK(frame.players[0]->carNetId == std::optional<uint32_t>{kCarIdBase + 41u});
    CHECK(frame.players[0]->deathEvents == 3);
    CHECK(frame.players[0]->killer == 2);
    CHECK(std::strcmp(frame.players[0]->name.data(), "ABCD") == 0);
    CHECK(frame.carCount == 1);
    CHECK(frame.cars[0].hasPhysics);
    CHECK(frame.cars[0].linvelX == 1234);
    CHECK(frame.cars[0].linvelY == -5678);
    CHECK(frame.cars[0].angVel == 90);
}

void TestReconcileAndJitterBuffer() {
    CHECK(ComputeLeadTicks(0) == 4u);
    CHECK(ComputeLeadTicks(200) == 6u);  // half RTT 100ms -> (100+32)/33 + 2 = 6

    CommandClock clock{};
    CHECK(clock.Step(100, 0, 5) == 105u);      // initial jump to snap + lead
    CHECK(clock.Step(101, 105, 5) == 106u);    // normal +1
    CHECK(clock.Step(102, 106, 5) == 107u);    // slack = 106 - 103 = +3 (healthy) -> +1
    CHECK(clock.Step(103, 106, 5) == 108u);    // slack = 106 - 104 = +2 -> +1
    // Late commands while tick >= snap + 1 (slack = 106 - 108 = -2) -> boost forward by 2 - (-2) = 4
    CHECK(clock.Step(107, 106, 5) == 112u);

    const Pose cur{Vec3Raw{100 << 14, 100 << 14, 2 << 14}, 100};
    const Pose srvSmall{Vec3Raw{(100 << 14) + 0xA000, 100 << 14, 2 << 14}, 100};
    CHECK(std::holds_alternative<SmoothNudge>(EvaluateReconcile(cur, cur, srvSmall)));

    const Pose srvRotOnly{Vec3Raw{100 << 14, 100 << 14, 2 << 14}, 220};
    const Correction rotCorr = EvaluateReconcile(cur, cur, srvRotOnly);
    CHECK(std::holds_alternative<SmoothNudge>(rotCorr));
    CHECK(std::get<SmoothNudge>(rotCorr).dRot == 15);

    const Pose srvMed{Vec3Raw{(100 << 14) + 0x1C000, 100 << 14, 2 << 14}, 130};
    const Correction medCorr = EvaluateReconcile(cur, cur, srvMed);
    CHECK(std::holds_alternative<DeltaShift>(medCorr));
    CHECK(std::get<DeltaShift>(medCorr).dRot == 30);

    const Pose srvFar{Vec3Raw{(100 << 14) + 0x60000, 100 << 14, 2 << 14}, 0};
    CHECK(std::holds_alternative<HardTeleport>(EvaluateReconcile(cur, cur, srvFar)));

    CHECK(InterpolateAngle(1430, 10, 0.5F) == 0);
    CHECK(InterpolateAngle(10, 1430, 0.5F) == 0);

    SnapshotJitterBuffer jb;
    WorldFrame f1{};
    f1.tick = 10;
    WorldFrame f2{};
    f2.tick = 12;
    jb.Push(f1);
    jb.Push(f2);
    const auto br = jb.SampleBracket(11);
    CHECK(br.has_value());
    CHECK(br->from->tick == 10 && br->to->tick == 12);
    CHECK(br->alpha > 0.49F && br->alpha < 0.51F);

    const SlotMap map = BuildSlotMap(4, 2);
    CHECK(map[4] == std::optional<uint8_t>{2});

    // Regression test: shifting in-flight prediction history (pos + rot) prevents multi-tick oscillation
    std::array<PredictedSample, kPredictionRingSize> hist{};
    for (uint32_t t = 100; t < 110; ++t) {
        hist[t % kPredictionRingSize] = PredictedSample{t, Pose{Vec3Raw{100 << 14, 100 << 14, 2 << 14}, 100}};
    }
    const Pose srvAt100{Vec3Raw{(100 << 14) + 0x1C000, 100 << 14, 2 << 14}, 130};
    const Correction c100 = EvaluateReconcile(hist[109 % kPredictionRingSize].pose, hist[100 % kPredictionRingSize].pose, srvAt100);
    CHECK(std::holds_alternative<DeltaShift>(c100));
    const auto& ds = std::get<DeltaShift>(c100);
    CHECK(ds.dx == 0x1C000 && ds.dRot == 30);
    ShiftPredictionHistory(hist, 100, ds.dx, ds.dy, ds.dRot);
    const Pose srvAt101{Vec3Raw{(100 << 14) + 0x1C000, 100 << 14, 2 << 14}, 130};
    const Correction c101 = EvaluateReconcile(hist[109 % kPredictionRingSize].pose, hist[101 % kPredictionRingSize].pose, srvAt101);
    CHECK(std::holds_alternative<NoCorrection>(c101));
}

void TestLoopbackSessionLifecycle() {
    std::string err;
    constexpr uint16_t kPort = 27991;
    std::unique_ptr<net::Transport> srv(net::CreateServerTransport(kPort, 4, &err));
    CHECK(srv != nullptr);

    StartJoinSession("127.0.0.1", kPort, "Tester");

    bool gotHello = false;
    bool gotCmd = false;
    uint32_t srvPeer = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);

    while (std::chrono::steady_clock::now() < deadline && (!gotHello || !gotCmd)) {
        net::TransportEvent ev{};
        if (srv->Wait(ev, 5)) {
            if (ev.type == net::TransportEvent::kReceive && !ev.data.empty()) {
                net::BitReader r(ev.data.data(), ev.data.size());
                const uint32_t type = r.Bits(8);
                if (type == net::kMsgHello) {
                    gotHello = true;
                    srvPeer = ev.peer;
                    net::Welcome w{};
                    w.version = net::kProtocolVersion;
                    w.slot = 1;
                    w.players = 4;
                    w.gameType = 1;
                    w.fragLimit = 4;
                    w.timeLimitMin = 10;
                    w.map = "Industrial-6P";
                    w.gmp = "bil-multi.gmp";
                    w.sty = "bil.sty";
                    w.scr = "Industrial-6P.scr";
                    w.name = "Tester";
                    net::BitWriter ww;
                    net::WriteWelcome(ww, w);
                    srv->Send(srvPeer, net::kChannelReliable, ww.Data().data(), ww.ByteCount(), true);
                    srv->Flush();
                } else if (type == net::kMsgCommands) {
                    gotCmd = true;
                }
            }
        }
        if (HasPendingWelcome()) {
            EnqueueLocalInput(10, 0x15u);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK(gotHello);
    CHECK(HasPendingWelcome());
    CHECK(gotCmd);

    // Server triggers a mid-session map change; client must queue it with the new map/slot/generation.
    net::MapChange mc{};
    mc.map = "Residential-6P";
    mc.gmp = "ste-multi.gmp";
    mc.sty = "ste.sty";
    mc.scr = "Residential-6P.scr";
    mc.game = 2;
    mc.players = 6;
    mc.slot = 3;
    mc.endTick = 120;
    net::BitWriter mw;
    net::WriteMapChange(mw, mc);
    srv->Send(srvPeer, net::kChannelReliable, mw.Data().data(), mw.ByteCount(), true);
    srv->Flush();

    const auto mcDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < mcDeadline && !HasPendingMapChange()) {
        net::TransportEvent ev{};
        srv->Wait(ev, 5);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(HasPendingMapChange());
    net::MapChange gotMc{};
    CHECK(TakePendingMapChange(gotMc));
    CHECK(gotMc.gmp == "ste-multi.gmp");
    CHECK(gotMc.sty == "ste.sty");
    CHECK(gotMc.scr == "Residential-6P.scr");
    CHECK(gotMc.game == 2);
    CHECK(gotMc.slot == 3);
    CHECK(!HasPendingMapChange());

    StopSession();
    CHECK(CurrentPhase() == SessionPhase::Idle);
}

void TestClientPreventionPolicy() {
    for (const ScriptOpcode allowed : kClientAllowedScriptOpcodes) {
        CHECK(DecideScriptCommand(allowed) == ScriptCommandDecision::Run);
    }
    // Entity-spawning & world-mutating opcodes must be skipped on the client.
    CHECK(DecideScriptCommand(ScriptOpcode{0}) == ScriptCommandDecision::Skip);
    CHECK(DecideScriptCommand(ScriptOpcode{100}) == ScriptCommandDecision::Skip);
    CHECK(DecideScriptCommand(ScriptOpcode{400}) == ScriptCommandDecision::Skip);

    const ClientSkipFlags duringStart = ComputeClientSkipFlags(true);
    CHECK(duringStart.skipRecycling);
    CHECK(duringStart.skipDummies);
    CHECK(!duringStart.skipMission);
    CHECK(duringStart.skipPolice);
    CHECK(duringStart.skipFireEngines);
    CHECK(duringStart.skipAmbulance);
    CHECK(duringStart.skipBuses);

    const ClientSkipFlags afterStart = ComputeClientSkipFlags(false);
    CHECK(afterStart.skipMission);
    CHECK(afterStart.skipPolice);

    const ClientSkipFlags sp = SingleplayerDefaultSkipFlags();
    CHECK(!sp.skipRecycling);
    CHECK(!sp.skipDummies);
    CHECK(!sp.skipMission);
    CHECK(!sp.skipPolice);
    CHECK(!sp.skipFireEngines);
    CHECK(!sp.skipAmbulance);
    CHECK(!sp.skipBuses);
}

}  // namespace

int main() {
    TestExtractWorldFrameSanitizesAndDecodes();
    TestReconcileAndJitterBuffer();
    TestLoopbackSessionLifecycle();
    TestClientPreventionPolicy();
    std::printf("All reg2_multiplayer tests passed.\n");
    return 0;
}
