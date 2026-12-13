#pragma once
#include <array>
#include <cstdint>
#include <reg2_net/player_limit.hpp>

namespace net {
struct Snapshot;
}

namespace PortMultiplayer {

inline constexpr size_t kMaxNetCars = 128;

struct NetPlayerState {
    bool active = false;
    uint8_t serverSlot = 0;
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;
    int16_t rot = 0;
    uint32_t buttons = 0;
    int16_t health = 0;
    uint8_t weapon = 0;
    int16_t frags = 0;
    int32_t points = 0;
    int32_t money = 0;
    uint8_t state = 0;
    uint8_t deaths = 0;
    uint32_t carRef = 0;
    char name[17]{};
};

struct NetCarState {
    uint32_t netId = 0;
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;
    int16_t rot = 0;
    uint8_t model = 0;
    uint16_t damage = 0;
    int16_t remap = -1;
    uint8_t wrecked = 0;
    uint16_t flags = 0;
};

struct NetWorldState {
    uint32_t tick = 0;
    uint32_t secondsLeft = 0;
    uint16_t round = 0;
    uint8_t playerCount = 0;
    std::array<NetPlayerState, net::kMaxPlayers> players{};
    uint16_t carCount = 0;
    std::array<NetCarState, kMaxNetCars> cars{};
};

void ExtractWorldState(const net::Snapshot& snap, NetWorldState& out);
void ApplyWorldFrame(const NetWorldState* latest, uint8_t localServerSlot, uint8_t policeOn);
void ResetWorldState();

}  // namespace PortMultiplayer
