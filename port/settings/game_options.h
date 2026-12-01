#pragma once
// The game options the app's settings screen sets: where the game reads each one, and applying them.
#include <cstdint>
#include <optional>

namespace PortSettings
{
// The ranges the app keeps each number in.
inline constexpr int32_t kMinTextSpeed = 1;
inline constexpr int32_t kMaxTextSpeed = 5;
inline constexpr int32_t kMaxGamma = 20;
inline constexpr int32_t kMaxVolume = 127;

// The options as the app sends them, unchecked.
struct GameOptionValues
{
    bool duskLighting;
    bool explodingScores;
    bool maxFrameRate;
    bool showPlayerNames;
    int32_t textSpeed; // kMinTextSpeed..kMaxTextSpeed
    int32_t gamma;     // 0..kMaxGamma
    int32_t sfxVolume; // 0..kMaxVolume
    int32_t musicVolume;
    bool sound3d;
};

// Options whose numbers are all within their ranges; Of is the only way in.
class GameOptions
{
  public:
    static constexpr std::optional<GameOptions> Of(const GameOptionValues& values)
    {
        const auto within = [](int32_t value, int32_t low, int32_t high) { return value >= low && value <= high; };
        const bool valid = within(values.textSpeed, kMinTextSpeed, kMaxTextSpeed) &&
                           within(values.gamma, 0, kMaxGamma) && within(values.sfxVolume, 0, kMaxVolume) &&
                           within(values.musicVolume, 0, kMaxVolume);
        return valid ? std::optional{GameOptions{values}} : std::nullopt;
    }
    constexpr const GameOptionValues& Values() const
    {
        return values_;
    }

  private:
    explicit constexpr GameOptions(const GameOptionValues& values) : values_(values)
    {
    }
    GameOptionValues values_;
};

// Stores each option where the game reads it and, once the game runs, applies them to it. Game thread.
void ApplyGameOptions(const GameOptions& options);
} // namespace PortSettings
