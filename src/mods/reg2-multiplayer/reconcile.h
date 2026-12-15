#pragma once
#include "mods/reg2-multiplayer/types.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <variant>

namespace PortMultiplayer {

inline constexpr int32_t kUnpredictedTeleportRaw = 6 << 14;
inline constexpr int32_t kSnapTeleportRaw = 0x50000;
inline constexpr int32_t kCorrectDesyncRaw = 0x18000;
inline constexpr int32_t kNudgeDriftRaw = 0x8000;
inline constexpr int32_t kSnapZDiffRaw = 0x2000;
inline constexpr int16_t kNudgeRotUnits = 96;
inline constexpr int32_t kGta2AnglePeriod = 1440;
inline constexpr uint8_t kMaxEnginePlayers = 6;

using SlotMap = std::array<std::optional<uint8_t>, net::kMaxPlayers>;

constexpr auto WrapAngle(int32_t angle) -> int16_t {
    int32_t res = angle % kGta2AnglePeriod;
    if (res < 0) {
        res += kGta2AnglePeriod;
    }
    return static_cast<int16_t>(res);
}

constexpr auto ShortestAngleDiff(int16_t from, int16_t to) -> int16_t {
    int32_t diff = static_cast<int32_t>(to) - static_cast<int32_t>(from);
    if (diff > kGta2AnglePeriod / 2) {
        diff -= kGta2AnglePeriod;
    } else if (diff < -kGta2AnglePeriod / 2) {
        diff += kGta2AnglePeriod;
    }
    return static_cast<int16_t>(diff);
}

constexpr auto ComputeLeadTicks(uint32_t rttMs) -> uint32_t {
    if (rttMs == 0) {
        return 4u;
    }
    // Match reG2 Client::Lead(): half round-trip in 33ms ticks + 2 ticks slack.
    return std::clamp((rttMs / 2u + 32u) / 33u + 2u, 3u, 16u);
}

struct CommandClock {
    uint32_t tick = 0;
    uint32_t jumpTick = 0;

    constexpr void Reset() {
        tick = 0;
        jumpTick = 0;
    }

    constexpr auto Step(uint32_t latestSnapTick, uint32_t lastAckCmdTick, uint32_t lead) -> uint32_t {
        if (latestSnapTick == 0) {
            ++tick;
            return tick;
        }
        const uint32_t target = latestSnapTick + lead;
        if (tick == 0 || tick < latestSnapTick + 1u) {
            tick = target;
            jumpTick = tick;
            return tick;
        }
        // Steer strictly by server-reported slack once server has answered commands past our last jump.
        if (lastAckCmdTick > 0 && lastAckCmdTick > jumpTick) {
            const int32_t slack =
                static_cast<int32_t>(lastAckCmdTick) - static_cast<int32_t>(latestSnapTick + 1u);
            if (slack < -1) {
                // Commands genuinely arriving late (beyond 1-tick UDP jitter): boost forward to +2 slack.
                const uint32_t boost = static_cast<uint32_t>(std::clamp(2 - slack, 1, 16));
                tick += boost;
                jumpTick = tick;
                return tick;
            }
            if (slack > 14) {
                // Commands far too early: step back toward target lead.
                const uint32_t before = tick;
                tick = target;
                jumpTick = before + 1u;
                return tick;
            }
        } else if (tick > target + 16u) {
            const uint32_t before = tick;
            tick = target;
            jumpTick = before + 1u;
            return tick;
        }
        ++tick;
        return tick;
    }
};

constexpr auto BuildSlotMap(uint8_t localServerSlot, uint8_t localEngineIdx) -> SlotMap {
    SlotMap map{};
    if (localServerSlot < net::kMaxPlayers) {
        map[localServerSlot] = localEngineIdx;
    }
    uint8_t nextLocal = 0;
    for (uint8_t s = 0; s < net::kMaxPlayers; ++s) {
        if (s == localServerSlot) {
            continue;
        }
        while (nextLocal < kMaxEnginePlayers && nextLocal == localEngineIdx) {
            ++nextLocal;
        }
        if (nextLocal >= kMaxEnginePlayers) {
            break;
        }
        map[s] = nextLocal++;
    }
    return map;
}

struct NoCorrection {};
struct SmoothNudge {
    int32_t dx = 0;
    int32_t dy = 0;
    int32_t z = 0;
    int16_t dRot = 0;
};
struct DeltaShift {
    int32_t dx = 0;
    int32_t dy = 0;
    int32_t z = 0;
    int16_t dRot = 0;
};
struct HardTeleport {
    Vec3Raw pos{};
    int16_t rot = 0;
};

using Correction = std::variant<NoCorrection, SmoothNudge, DeltaShift, HardTeleport>;

constexpr auto AbsDiff(int32_t a, int32_t b) -> int32_t {
    return a >= b ? (a - b) : (b - a);
}

constexpr auto EvaluateReconcile(Pose curPose, std::optional<Pose> predictedAtSnap, Pose serverAtSnap)
    -> Correction {
    if (!predictedAtSnap.has_value()) {
        const int32_t absX = AbsDiff(curPose.pos.x, serverAtSnap.pos.x);
        const int32_t absY = AbsDiff(curPose.pos.y, serverAtSnap.pos.y);
        const bool zMismatch = serverAtSnap.pos.z > 0 && AbsDiff(curPose.pos.z, serverAtSnap.pos.z) > kSnapZDiffRaw;
        if (absX > kUnpredictedTeleportRaw || absY > kUnpredictedTeleportRaw || zMismatch) {
            return HardTeleport{serverAtSnap.pos, serverAtSnap.rot};
        }
        return NoCorrection{};
    }
    const int32_t errX = serverAtSnap.pos.x - predictedAtSnap->pos.x;
    const int32_t errY = serverAtSnap.pos.y - predictedAtSnap->pos.y;
    const int32_t errZ = serverAtSnap.pos.z - curPose.pos.z;
    const int16_t errRot = ShortestAngleDiff(predictedAtSnap->rot, serverAtSnap.rot);
    const int32_t absX = errX >= 0 ? errX : -errX;
    const int32_t absY = errY >= 0 ? errY : -errY;
    const int32_t absZ = errZ >= 0 ? errZ : -errZ;
    const int32_t absErr = absX > absY ? absX : absY;
    const int16_t absRot = errRot >= 0 ? errRot : static_cast<int16_t>(-errRot);
    // Any Z-level mismatch (under a building/bridge vs on top) must move (x,y,z) together to the server's valid spot.
    if (absErr > kSnapTeleportRaw || (serverAtSnap.pos.z > 0 && absZ > kSnapZDiffRaw)) {
        return HardTeleport{serverAtSnap.pos, serverAtSnap.rot};
    }
    if (absErr > kCorrectDesyncRaw) {
        return DeltaShift{errX, errY, serverAtSnap.pos.z, errRot};
    }
    if (absErr > kNudgeDriftRaw || absZ > kNudgeDriftRaw || absRot > kNudgeRotUnits) {
        const int32_t dx = absErr > kNudgeDriftRaw ? (errX / 8) : 0;
        const int32_t dy = absErr > kNudgeDriftRaw ? (errY / 8) : 0;
        const int32_t nz = absZ > kNudgeDriftRaw ? serverAtSnap.pos.z : 0;
        const int16_t dRot = absRot > kNudgeRotUnits ? static_cast<int16_t>(errRot / 8) : 0;
        return SmoothNudge{dx, dy, nz, dRot};
    }
    return NoCorrection{};
}

constexpr auto InterpolateAngle(int16_t from, int16_t to, float alpha) -> int16_t {
    const int32_t diff = static_cast<int32_t>(ShortestAngleDiff(from, to));
    return WrapAngle(static_cast<int32_t>(from) + static_cast<int32_t>(static_cast<float>(diff) * alpha));
}

constexpr auto InterpolatePose(const Pose& a, const Pose& b, float alpha) -> Pose {
    if (AbsDiff(a.pos.x, b.pos.x) > kSnapTeleportRaw || AbsDiff(a.pos.y, b.pos.y) > kSnapTeleportRaw) {
        return b;
    }
    const auto lerp = [alpha](int32_t v0, int32_t v1) -> int32_t {
        return v0 + static_cast<int32_t>(static_cast<float>(v1 - v0) * alpha);
    };
    return Pose{
        Vec3Raw{lerp(a.pos.x, b.pos.x), lerp(a.pos.y, b.pos.y), lerp(a.pos.z, b.pos.z)},
        InterpolateAngle(a.rot, b.rot, alpha),
    };
}

struct PredictedSample {
    uint32_t tick = 0;
    Pose pose{};
};

constexpr void ShiftPredictionHistory(std::array<PredictedSample, kPredictionRingSize>& history,
                                      uint32_t afterTick, int32_t dx, int32_t dy, int16_t dRot) {
    for (PredictedSample& sample : history) {
        if (sample.tick > afterTick) {
            sample.pose.pos.x += dx;
            sample.pose.pos.y += dy;
            sample.pose.rot = WrapAngle(static_cast<int32_t>(sample.pose.rot) + static_cast<int32_t>(dRot));
        }
    }
}

constexpr void ClearPredictionHistory(std::array<PredictedSample, kPredictionRingSize>& history) {
    history.fill(PredictedSample{});
}

class SnapshotJitterBuffer {
  public:
    struct Bracket {
        const WorldFrame* from = nullptr;
        const WorldFrame* to = nullptr;
        float alpha = 1.0F;
    };

    void Reset() {
        for (auto& slot : slots_) {
            slot.reset();
        }
        latestTick_ = 0;
    }

    void Push(const WorldFrame& frame) {
        size_t target = 0;
        uint32_t oldestTick = UINT32_MAX;
        for (size_t i = 0; i < slots_.size(); ++i) {
            if (!slots_[i].has_value() || slots_[i]->tick == frame.tick) {
                target = i;
                break;
            }
            if (slots_[i]->tick < oldestTick) {
                oldestTick = slots_[i]->tick;
                target = i;
            }
        }
        slots_[target] = frame;
        if (frame.tick > latestTick_) {
            latestTick_ = frame.tick;
        }
    }

    auto Latest() const -> const WorldFrame* {
        const WorldFrame* best = nullptr;
        for (const auto& slot : slots_) {
            if (slot.has_value() && (best == nullptr || slot->tick > best->tick)) {
                best = &(*slot);
            }
        }
        return best;
    }

    auto LatestTick() const -> uint32_t {
        return latestTick_;
    }

    auto SampleBracket(double renderTick) const -> std::optional<Bracket> {
        const WorldFrame* before = nullptr;
        const WorldFrame* after = nullptr;
        for (const auto& slot : slots_) {
            if (!slot.has_value()) {
                continue;
            }
            const double t = static_cast<double>(slot->tick);
            if (t <= renderTick && (before == nullptr || slot->tick > before->tick)) {
                before = &(*slot);
            }
            if (t >= renderTick && (after == nullptr || slot->tick < after->tick)) {
                after = &(*slot);
            }
        }
        if (before != nullptr && after != nullptr) {
            if (before == after || after->tick == before->tick) {
                return Bracket{before, after, 1.0F};
            }
            const double span = static_cast<double>(after->tick - before->tick);
            const float alpha = static_cast<float>((renderTick - static_cast<double>(before->tick)) / span);
            return Bracket{before, after, std::clamp(alpha, 0.0F, 1.0F)};
        }
        const WorldFrame* fallback = after != nullptr ? after : before;
        if (fallback != nullptr) {
            return Bracket{fallback, fallback, 1.0F};
        }
        return std::nullopt;
    }

  private:
    std::array<std::optional<WorldFrame>, kJitterBufferSize> slots_{};
    uint32_t latestTick_ = 0;
};

}  // namespace PortMultiplayer
