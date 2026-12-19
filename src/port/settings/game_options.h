#pragma once
// The game options the app's settings screen sets: where the game reads each one, and applying them.
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace PortSettings
{
// The ranges the app keeps each number in.
inline constexpr int32_t kMinTextSpeed = 1;
inline constexpr int32_t kMaxTextSpeed = 5;
inline constexpr int32_t kMaxGamma = 20;
inline constexpr int32_t kMaxVolume = 127;

// The game's languages, by the letter of their text file (data/<letter>.gxt); TextTable::TextTable reads it.
enum class GameLanguage : char
{
    English = 'e',
    French = 'f',
    German = 'g',
    Italian = 'i',
    Spanish = 's',
    Japanese = 'j',
    Russian = 'r',
};
inline constexpr std::array kGameLanguages{GameLanguage::English, GameLanguage::French,  GameLanguage::German,
                                           GameLanguage::Italian, GameLanguage::Spanish, GameLanguage::Japanese,
                                           GameLanguage::Russian};

// The keyboard layouts the game has a data/keyboard file for, by their Windows language id (KeyboardLayout::
// GetLayout_4D6000 reads it from GetKeyboardLayoutNameA).
enum class KeyboardLayout : uint16_t
{
    English = 0x0409,
    French = 0x040C,
    German = 0x0407,
    Italian = 0x0410,
    Spanish = 0x040A,
    Russian = 0x0419,
};
inline constexpr std::array kKeyboardLayouts{KeyboardLayout::English, KeyboardLayout::French,  KeyboardLayout::German,
                                             KeyboardLayout::Italian, KeyboardLayout::Spanish, KeyboardLayout::Russian};

// The options as the app sends them, unchecked.
struct GameOptionValues
{
    bool explodingScores;
    bool maxFrameRate;
    bool showPlayerNames;
    int32_t textSpeed; // kMinTextSpeed..kMaxTextSpeed
    int32_t gamma;     // 0..kMaxGamma
    int32_t sfxVolume; // 0..kMaxVolume
    int32_t musicVolume;
    bool sound3d;
};

// The options with every number in range and every id known; Of is the only way in.
class GameOptions
{
  public:
    // [language] a GameLanguage letter, [keyboardLayout] a KeyboardLayout id.
    static constexpr std::optional<GameOptions> Of(const GameOptionValues& values, char16_t language,
                                                   int32_t keyboardLayout)
    {
        const auto within = [](int32_t value, int32_t low, int32_t high) { return value >= low && value <= high; };
        const auto* const knownLanguage =
            std::ranges::find_if(kGameLanguages, [&](GameLanguage l) { return static_cast<char16_t>(l) == language; });
        const auto* const knownLayout = std::ranges::find_if(
            kKeyboardLayouts, [&](KeyboardLayout k) { return static_cast<int32_t>(k) == keyboardLayout; });
        const bool valid = within(values.textSpeed, kMinTextSpeed, kMaxTextSpeed) &&
                           within(values.gamma, 0, kMaxGamma) && within(values.sfxVolume, 0, kMaxVolume) &&
                           within(values.musicVolume, 0, kMaxVolume) && knownLanguage != kGameLanguages.end() &&
                           knownLayout != kKeyboardLayouts.end();
        return valid ? std::optional{GameOptions{values, *knownLanguage, *knownLayout}} : std::nullopt;
    }
    constexpr const GameOptionValues& Values() const
    {
        return values_;
    }
    constexpr GameLanguage Language() const
    {
        return language_;
    }
    constexpr KeyboardLayout Keyboard() const
    {
        return keyboard_;
    }

  private:
    constexpr GameOptions(const GameOptionValues& values, GameLanguage language, KeyboardLayout keyboard)
        : values_(values), language_(language), keyboard_(keyboard)
    {
    }
    GameOptionValues values_;
    GameLanguage language_;
    KeyboardLayout keyboard_;
};

// Stores each option where the game reads it and, once the game runs, applies them to it. Game thread.
void ApplyGameOptions(const GameOptions& options);
} // namespace PortSettings
