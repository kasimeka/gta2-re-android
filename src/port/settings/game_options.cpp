// Game options from the settings screen, written to the game's registry and applied to the running game.
#include "settings/game_options.h"

#include <Function.hpp>
#include <types.hpp>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

#include "common/gta2_assert.h"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "game/game.h"
#include "settings/game_registry.h"
#include "settings/settings.h"

#include "Frontend.hpp"
#include "Hud.hpp"
#include "KanjiFont.hpp"
#include "TextTable.hpp"
#include "debug.hpp"
#include "root_sound.hpp"

void __stdcall Init_FrameRateLightingAndExplodingScores_5D8EB0();

namespace
{
using PortSettings::GameOptions;
using PortSettings::RegistryKey;

// The 3D sound setting last applied to the running game; none before the first apply.
std::optional<bool> gApplied3dSound;
// The options the app sent last; none before the first. The app sends them before the game boots, so seeding the
// registry's defaults writes them again on top.
std::optional<GameOptions> gSent;

struct Remove
{
};
// A registry value set to a number or a string, or removed.
using RegistryChange = std::variant<DWORD, const char*, Remove>;
struct RegistryWrite
{
    RegistryKey key{};
    const char* name{};
    RegistryChange change;
};
constexpr std::size_t kGameOptionWrites = 9;

constexpr auto LetterOf(PortSettings::GameLanguage language) -> const char*
{
    using PortSettings::GameLanguage;
    switch (language)
    {
    case GameLanguage::English:
        return "e";
    case GameLanguage::French:
        return "f";
    case GameLanguage::German:
        return "g";
    case GameLanguage::Italian:
        return "i";
    case GameLanguage::Spanish:
        return "s";
    case GameLanguage::Japanese:
        return "j";
    case GameLanguage::Russian:
        return "r";
    }
    std::unreachable();
}
static_assert(std::ranges::all_of(PortSettings::kGameLanguages, [](PortSettings::GameLanguage language) {
    const char letter = static_cast<char>(language);
    return std::string_view{LetterOf(language)} == std::string_view{&letter, 1};
}));

// Each option stored where the game reads it: Init_FrameRateLightingAndExplodingScores_5D8EB0 and the game's own
// later reads (3D sound, volumes) take them from there. Its dusk switch is the time of day slice's.
constexpr auto RegistryWrites(const GameOptions& checked) -> std::array<RegistryWrite, kGameOptionWrites>
{
    const PortSettings::GameOptionValues& options = checked.Values();
    return {{
        {.key = RegistryKey::Screen, .name = "exploding_on", .change = DWORD{options.explodingScores}},
        {.key = RegistryKey::Screen, .name = "max_frame_rate", .change = DWORD{options.maxFrameRate}},
        {.key = RegistryKey::Network, .name = "show_player_names", .change = DWORD{options.showPlayerNames}},
        {.key = RegistryKey::Option, .name = "text_speed", .change = static_cast<DWORD>(options.textSpeed)},
        {.key = RegistryKey::Screen, .name = "gamma", .change = static_cast<DWORD>(options.gamma)},
        {.key = RegistryKey::Sound, .name = "SFXVol", .change = static_cast<DWORD>(options.sfxVolume)},
        {.key = RegistryKey::Sound, .name = "CDVol", .change = static_cast<DWORD>(options.musicVolume)},
        // 3D sound is on when the value exists at all, whatever it holds.
        {.key = RegistryKey::Sound,
         .name = "do_3d_sound",
         .change = options.sound3d ? RegistryChange{DWORD{1}} : RegistryChange{Remove{}}},
        {.key = RegistryKey::Option, .name = "language", .change = LetterOf(checked.Language())},
    }};
}
// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
constexpr PortSettings::GameOptionValues kTestValues{.explodingScores = false,
                                                     .maxFrameRate = false,
                                                     .showPlayerNames = false,
                                                     .textSpeed = 3,
                                                     .gamma = 10,
                                                     .sfxVolume = 127,
                                                     .musicVolume = 0,
                                                     .sound3d = false};
constexpr std::optional<GameOptions> kTestOptions = GameOptions::Of(kTestValues, u'r', 0x0419);
constexpr std::array<RegistryWrite, kGameOptionWrites> kTestWrites = RegistryWrites(*kTestOptions);
static_assert(std::holds_alternative<Remove>(std::ranges::find_if(kTestWrites, [](const RegistryWrite& w) {
                                                 return std::string_view{w.name} == "do_3d_sound";
                                             })->change));
static_assert(kTestOptions->Language() == PortSettings::GameLanguage::Russian &&
              kTestOptions->Keyboard() == PortSettings::KeyboardLayout::Russian);
static_assert(!GameOptions::Of({.explodingScores = false,
                                .maxFrameRate = false,
                                .showPlayerNames = false,
                                .textSpeed = 0,
                                .gamma = 0,
                                .sfxVolume = 0,
                                .musicVolume = 0,
                                .sound3d = false},
                               u'e', 0x0409));
static_assert(!GameOptions::Of({.explodingScores = false,
                                .maxFrameRate = false,
                                .showPlayerNames = false,
                                .textSpeed = 3,
                                .gamma = 0,
                                .sfxVolume = 0,
                                .musicVolume = 0,
                                .sound3d = false},
                               u'x', 0x0409));
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

void Write(const RegistryWrite& w)
{
    const char* path = PortSettings::PathOf(w.key);
    std::visit(Overloaded{
                   [&](DWORD value) { gta2_port_reg_set_dword(path, w.name, value); },
                   [&](const char* value) { gta2_port_reg_set_string(path, w.name, value); },
                   [&](Remove) { gta2_port_reg_delete(path, w.name); },
               },
               w.change);
}

// Stores each option where the game reads it.
void Store(const GameOptions& checked)
{
    for (const RegistryWrite& w : RegistryWrites(checked))
    {
        Write(w);
    }
    gta2_port_set_keyboard_layout(static_cast<uint16_t>(checked.Keyboard()));
}

// The frontend and the level make the kanji font when they start in Japanese and free it when they end; a switch to
// Japanese in between makes it too. A switch away keeps it: text already on screen may still be drawn with it.
void EnsureKanjiFont()
{
    if (gKanjiFont_6F5168 == nullptr)
    {
        gKanjiFont_6F5168 = new KanjiFont(); // NOLINT(cppcoreguidelines-owning-memory): the game owns and frees it
        gKanjiFont_6F5168->InitGlyphCaches_4D2B40();
    }
}

// Re-entering these pages has effects of its own: the intro reopens its video, parental control clears the password.
constexpr auto SafeToReenter(u16 page) -> bool
{
    return page != MENUPAGE_PLAY_INTRO && page != MENUPAGE_PARENTAL_CONTROL;
}

// The game loads its text and picks its fonts when its menu or a level starts; a language picked meanwhile reloads the
// table in place and picks the fonts again, as the game's own refreshes do. Nothing keeps a pointer into the table
// between refreshes: the HUD and the menus copy the text they show.
void SwitchLanguage(PortSettings::GameLanguage language)
{
    TextTable* const text = gText_0x14_704DFC;
    if (text == nullptr || text->field_10_lang_code == static_cast<char_type>(language))
    {
        return;
    }
    std::destroy_at(text);
    std::construct_at(text); // reads the language option Store just wrote
    GTA2_ASSERT(text->field_10_lang_code == static_cast<char_type>(language), "the language option holds '%c'",
                text->field_10_lang_code);
    text->Load_5B5E90();
    if (language == PortSettings::GameLanguage::Japanese)
    {
        EnsureKanjiFont();
    }
    if (Frontend* const frontend = gFrontend_67DC84)
    {
        frontend->SetFontTypes_4AF0E0();
        // The pages copied their text when built; the current page's own text (names, scores) is filled on entry.
        frontend->SetupMenuStringsOptionsElements_4B0220();
        if (SafeToReenter(frontend->field_132_current_page_idx))
        {
            frontend->ChangeMenuPage_4B3170(frontend->field_132_current_page_idx);
        }
    }
    if (gHud_2B00_706620 != nullptr)
    {
        gHud_2B00_706620->RecalcTextLayout_5D6AB0();
    }
}

// Applies everything to the running game, which itself only reads most of these at start-up.
void ApplyToRunningGame(const GameOptions& checked)
{
    SwitchLanguage(checked.Language());
    const PortSettings::GameOptionValues& options = checked.Values();
    Init_FrameRateLightingAndExplodingScores_5D8EB0(); // frame rate limit, exploding scores (and the dusk switch)
    SetGamma_5D9910(options.gamma);
    gRoot_sound_66B038.SetSfxVol_40F0B0(static_cast<u8>(options.sfxVolume));
    gRoot_sound_66B038.SetCDVol_40F0F0(static_cast<u8>(options.musicVolume));
    // Switching 3D sound reallocates every sound channel, cutting off what plays (a car's engine), and without a 3D
    // provider it falls back and reallocates again on every apply: only switch it when the setting changes.
    if (gApplied3dSound != options.sound3d)
    {
        gApplied3dSound = options.sound3d;
        gRoot_sound_66B038.Set3DSound_40F160(static_cast<char_type>(options.sound3d));
        bDo_3d_sound_67D6C2 = options.sound3d;
    }
    bShow_player_names_67D54C = options.showPlayerNames;
    if (gHud_2B00_706620 != nullptr)
    {
        gHud_2B00_706620->field_13C4_text_speed = static_cast<u32>(options.textSpeed);
    }
}

} // namespace

void PortSettings::ApplyGameOptions(const GameOptions& options)
{
    gSent = options;
    Store(options);
    if (PortGame::IsStarted())
    {
        ApplyToRunningGame(options);
    }
}

namespace PortSettings
{
namespace
{
struct WriteValue
{
    const char* path;
    const char* name;
    void operator()(DWORD value) const
    {
        gta2_port_reg_set_dword(path, name, value);
    }
    void operator()(const char* value) const
    {
        gta2_port_reg_set_string(path, name, value);
    }
};
} // namespace

void SeedRegistryDefaults()
{
    for (const RegistryDefault& entry : kRegistryDefaults)
    {
        std::visit(WriteValue{.path = PathOf(entry.key), .name = entry.name}, entry.value);
    }
    if (gSent)
    {
        Store(*gSent);
    }
}

} // namespace PortSettings
