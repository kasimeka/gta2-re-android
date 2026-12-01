#pragma once
// The game options the app's settings screen sets: where the game reads each one, and applying them.
#include <cstdint>

namespace PortSettings
{
// The ranges the app keeps each number in.
inline constexpr int32_t kMinTextSpeed = 1;
inline constexpr int32_t kMaxTextSpeed = 5;
inline constexpr int32_t kMaxGamma = 20;
inline constexpr int32_t kMaxVolume = 127;

struct GameOptions
{
    bool duskLighting;
    bool explodingScores;
    bool maxFrameRate;
    bool showPlayerNames;
    uint32_t textSpeed; // kMinTextSpeed..kMaxTextSpeed
    int32_t gamma;      // 0..kMaxGamma
    uint8_t sfxVolume;  // 0..kMaxVolume
    uint8_t musicVolume;
    bool sound3d;
};

// Stores each option where the game reads it and, once the game runs, applies them to it. Game thread.
void ApplyGameOptions(const GameOptions& options);
} // namespace PortSettings
