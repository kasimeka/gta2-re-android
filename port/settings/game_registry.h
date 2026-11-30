#pragma once
// Where the game keeps its settings in the registry, and the values the port starts it with.
#include <windows.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>
#include <variant>

namespace PortSettings
{
// The keys the game reads, all under HKLM: registry.cpp's Open_*_Root (the network root through
// kRegistryRootKey_625018) and Frontend.cpp's FreeLoader::GetCityInstalled_4AE0F0.
enum class RegistryKey
{
    Screen,
    Sound,
    Option,
    Control,
    Network,
    Freeloader,
};

constexpr const char* PathOf(RegistryKey key)
{
    switch (key)
    {
    case RegistryKey::Screen:
        return "hklm\\software\\dma design ltd\\gta2\\screen";
    case RegistryKey::Sound:
        return "hklm\\software\\dma design ltd\\gta2\\sound";
    case RegistryKey::Option:
        return "hklm\\software\\dma design ltd\\gta2\\option";
    case RegistryKey::Control:
        return "hklm\\software\\dma design ltd\\gta2\\control";
    case RegistryKey::Network:
        return "hklm\\software\\dma design ltd\\gta2\\network";
    case RegistryKey::Freeloader:
        return "hklm\\software\\freeloader.com\\gta2";
    }
    std::unreachable();
}

using RegistryValue = std::variant<DWORD, const char*>;

struct RegistryDefault
{
    RegistryKey key{};
    const char* name{};
    RegistryValue value;
};

// Each entry names the upstream function that reads it. The game's 3D sound is on when "do_3d_sound" exists at all,
// so it starts off by being absent.
constexpr std::array kRegistryDefaults{
    // Registry::Get_Screen_String_5871E0, from Video_Render_Inits_5D90E0
    RegistryDefault{RegistryKey::Screen, "rendername", "d3ddll.dll"},
    RegistryDefault{RegistryKey::Screen, "videoname", "dmavideo.dll"},
    // Registry::Get_Screen_Setting_5870D0, from winmain.cpp
    RegistryDefault{RegistryKey::Screen, "window_width", DWORD{640}},
    RegistryDefault{RegistryKey::Screen, "window_height", DWORD{480}},
    RegistryDefault{RegistryKey::Screen, "full_width", DWORD{640}},
    RegistryDefault{RegistryKey::Screen, "full_height", DWORD{480}},
    RegistryDefault{RegistryKey::Screen, "start_mode", DWORD{0}},
    RegistryDefault{RegistryKey::Screen, "lighting", DWORD{1}},
    RegistryDefault{RegistryKey::Screen, "exploding_on", DWORD{1}},
    RegistryDefault{RegistryKey::Screen, "gamma", DWORD{10}},
    RegistryDefault{RegistryKey::Screen, "do_play_movie", DWORD{0}},
    // Registry::Get_Network_Setting_587690, from debug.cpp
    RegistryDefault{RegistryKey::Network, "show_player_names", DWORD{1}},
    // Registry::Get_Option_Int_586F70 from Hud.cpp, Registry::Get_Option_586F00 from TextTable::TextTable
    RegistryDefault{RegistryKey::Option, "text_speed", DWORD{3}},
    RegistryDefault{RegistryKey::Option, "language", "e"},
    // Registry::Get_Sound_Setting_586AE0, from winmain.cpp
    RegistryDefault{RegistryKey::Sound, "SFXVol", DWORD{100}},
    RegistryDefault{RegistryKey::Sound, "CDVol", DWORD{80}},
    // Registry::Get_Control_Setting_587010, from InputDevices::get_registry_controls_498C00: DIK scan codes
    RegistryDefault{RegistryKey::Control, "0", DWORD{0xC8}},  // up
    RegistryDefault{RegistryKey::Control, "1", DWORD{0xD0}},  // down
    RegistryDefault{RegistryKey::Control, "2", DWORD{0xCB}},  // left
    RegistryDefault{RegistryKey::Control, "3", DWORD{0xCD}},  // right
    RegistryDefault{RegistryKey::Control, "4", DWORD{0x1D}},  // attack: left control
    RegistryDefault{RegistryKey::Control, "5", DWORD{0x1C}},  // enter/exit: return
    RegistryDefault{RegistryKey::Control, "6", DWORD{0x39}},  // handbrake/jump: space
    RegistryDefault{RegistryKey::Control, "7", DWORD{0x2C}},  // previous weapon: Z
    RegistryDefault{RegistryKey::Control, "8", DWORD{0x2D}},  // next weapon: X
    RegistryDefault{RegistryKey::Control, "9", DWORD{0x0F}},  // special: tab
    RegistryDefault{RegistryKey::Control, "10", DWORD{0x2A}}, // special 2: left shift (InputMapper), not the game's alt
    // FreeLoader::GetCityInstalled_4AE0F0
    RegistryDefault{RegistryKey::Freeloader, "CityInstalled", DWORD{2}},
};

// A value seeded twice would silently keep only the later one. Names compare as written; the registry ignores case.
constexpr bool EachDefaultOnce()
{
    for (std::size_t i = 0; i < kRegistryDefaults.size(); ++i)
    {
        for (std::size_t j = i + 1; j < kRegistryDefaults.size(); ++j)
        {
            if (kRegistryDefaults[i].key == kRegistryDefaults[j].key &&
                std::string_view{kRegistryDefaults[i].name} == kRegistryDefaults[j].name)
            {
                return false;
            }
        }
    }
    return true;
}
static_assert(EachDefaultOnce());
} // namespace PortSettings
