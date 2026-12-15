#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <reg2_net/player_limit.hpp>

namespace PortMultiplayer {

inline constexpr size_t kMaxNetCars = 128;
inline constexpr size_t kMaxNetPeds = 64;
inline constexpr size_t kPlayerNameCapacity = 16;
inline constexpr size_t kPowerUpCount = 17;
inline constexpr size_t kPredictionRingSize = 64;
inline constexpr size_t kJitterBufferSize = 16;
inline constexpr size_t kCmdRingSize = 32;
inline constexpr size_t kCmdRedundancy = 8;
inline constexpr size_t kWorldRingSize = 16;
inline constexpr uint32_t kInterpDelayTicks = 2;
inline constexpr uint32_t kCarIdBase = 0x01000000u;

enum class SessionPhase : uint8_t {
    Idle,
    Hosting,
    Connecting,
    Welcomed,
};

struct Vec3Raw {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;
};

struct Pose {
    Vec3Raw pos{};
    int16_t rot = 0;
};

struct NetPlayerState {
    uint8_t serverSlot = 0;
    Pose pose{};
    uint32_t buttons = 0;
    int16_t health = 0;
    uint8_t weapon = 0;
    uint16_t weaponAmmo = 0;
    uint8_t reloadTimer = 0;
    int16_t wantedPoints = 0;
    std::array<uint16_t, kPowerUpCount> powerUpTimers{};
    int16_t frags = 0;
    int32_t points = 0;
    int32_t money = 0;
    uint8_t state = 0;
    uint8_t deaths = 0;
    uint8_t deathEvents = 0;
    uint8_t killer = 0;
    std::optional<uint32_t> carNetId{};
    std::array<char, kPlayerNameCapacity + 1> name{};
};

struct NetCarState {
    uint32_t netId = 0;
    Pose pose{};
    uint8_t model = 0;
    uint16_t damage = 0;
    std::optional<int16_t> remap{};
    uint8_t wrecked = 0;
    uint16_t flags = 0;
    bool hasPhysics = false;
    int32_t linvelX = 0;
    int32_t linvelY = 0;
    int32_t angVel = 0;
};

struct NetPedState {
    uint32_t netId = 0;
    Pose pose{};
    uint8_t remap = 0;
    std::optional<uint32_t> carNetId{};
};

struct WorldFrame {
    uint32_t tick = 0;
    uint32_t lastCmdTick = 0;
    uint32_t secondsLeft = 0;
    uint16_t round = 0;
    std::optional<uint16_t> gameGen{};
    uint8_t playerCount = 0;
    std::array<std::optional<NetPlayerState>, net::kMaxPlayers> players{};
    uint16_t carCount = 0;
    std::array<NetCarState, kMaxNetCars> cars{};
    uint16_t pedCount = 0;
    std::array<NetPedState, kMaxNetPeds> peds{};
};

template <typename T, size_t N>
class SpscRing {
  public:
    void Push(const T& item) {
        const size_t t = tail_.load(std::memory_order_relaxed);
        const size_t next = (t + 1) % N;
        if (next == head_.load(std::memory_order_acquire)) {
            head_.store((head_.load(std::memory_order_relaxed) + 1) % N, std::memory_order_release);
        }
        slots_[t] = item;
        tail_.store(next, std::memory_order_release);
    }

    bool Pop(T& out) {
        const size_t h = head_.load(std::memory_order_relaxed);
        if (h == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        out = slots_[h];
        head_.store((h + 1) % N, std::memory_order_release);
        return true;
    }

    bool PopLatest(T& out) {
        bool got = false;
        while (Pop(out)) {
            got = true;
        }
        return got;
    }

    void Clear() {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_release);
    }

  private:
    std::array<T, N> slots_{};
    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};
};

}  // namespace PortMultiplayer
