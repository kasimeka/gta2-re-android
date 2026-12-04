// The time of day setting: the game's dusk switch, written where the game reads it, and whether the cycle runs.
#include "time-of-day/time_of_day.h"

#include <Function.hpp>
#include <windows.h>
#include <utility>

#include "common/port_api.h"
#include "game/game.h"
#include "settings/game_registry.h"

void __stdcall Init_FrameRateLightingAndExplodingScores_5D8EB0();

namespace
{
using PortTimeOfDay::Setting;

Setting gSetting = Setting::Cycle;

// The game's dusk lights the night, so it is on through the cycle as at dusk.
constexpr auto DuskOf(Setting setting) -> DWORD
{
    switch (setting)
    {
    case Setting::Cycle:
    case Setting::Dusk:
        return 1;
    case Setting::Noon:
        return 0;
    }
    std::unreachable();
}
static_assert(DuskOf(Setting::Cycle) == 1 && DuskOf(Setting::Noon) == 0);
} // namespace

void PortTimeOfDay::Set(Setting setting)
{
    gSetting = setting;
    gta2_port_reg_set_dword(PortSettings::PathOf(PortSettings::RegistryKey::Screen), "lighting", DuskOf(setting));
    if (PortGame::IsStarted())
    {
        Init_FrameRateLightingAndExplodingScores_5D8EB0(); // rereads the dusk switch (and the frame limit, scores)
    }
}

auto PortTimeOfDay::CycleOn() -> bool
{
    return gSetting == Setting::Cycle;
}
