// The level's fixed places the radar marks: the church, the garages and each gang's home, read once from the
// district's script (places.cpp), and how they are grouped.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>

#include "common/gta2_assert.h"
#include "radar/radar_layout.h"

class ScriptManager;

namespace PortRadar
{
// Where the game saves (the script's DO_SAVE_GAME area).
struct Church
{
    Blocks at;
};
// A row of car shops (respray, plates, bomb, oil, gun, mines) the script places side by side.
struct Garage
{
    Blocks at;
};
// A gang's home (its SET_GANG_INFO position), in its arrow's colour (1 to 7, the HUD's arrow sprites).
struct GangHome
{
    Blocks at;
    uint8_t arrowColour;
};
using Place = std::variant<Church, Garage, GangHome>;

// A district has one church, about six garages and three gangs (wil, ste and bil.scr).
inline constexpr size_t kMaxPlaces = 32;
inline constexpr size_t kMaxCarShops = 64;

class Places
{
  public:
    constexpr void Add(const Place& place)
    {
        GTA2_ASSERT(mCount < kMaxPlaces, "more than %zu places on the radar", kMaxPlaces);
        mPlaces[mCount++] = place;
    }
    constexpr std::span<const Place> All() const
    {
        return std::span(mPlaces).first(mCount);
    }
    // Whether the church is at exactly at, as an arrow aimed at it from the same script command is (the church
    // arrow's).
    constexpr bool HasChurchAt(Blocks at) const
    {
        return std::ranges::any_of(All(), [at](const Place& place) {
            const Church* church = std::get_if<Church>(&place);
            return church != nullptr && church->at.x == at.x && church->at.y == at.y;
        });
    }

  private:
    std::array<Place, kMaxPlaces> mPlaces{};
    size_t mCount = 0;
};

// Car shops within this many blocks of a garage's first shop are that garage (a row spans 8).
inline constexpr float kGarageReach = 10.0F;

// The garages a script's car shops make: each the middle of the shops near its first one. Fills out from its start;
// returns how many.
constexpr size_t GaragesOf(std::span<const Blocks> shops, std::span<Garage> out)
{
    std::array<bool, kMaxCarShops> taken{};
    GTA2_ASSERT(shops.size() <= taken.size(), "%zu car shops", shops.size());
    size_t count = 0;
    for (size_t first = 0; first < shops.size(); ++first)
    {
        if (taken[first])
        {
            continue;
        }
        Blocks sum{.x = 0, .y = 0};
        float n = 0;
        for (size_t i = first; i < shops.size(); ++i)
        {
            const auto within = [](float a, float b) { return a - b <= kGarageReach && b - a <= kGarageReach; };
            const bool near = within(shops[i].x, shops[first].x) && within(shops[i].y, shops[first].y);
            if (!taken[i] && near)
            {
                taken[i] = true;
                sum = {.x = sum.x + shops[i].x, .y = sum.y + shops[i].y};
                n += 1;
            }
        }
        GTA2_ASSERT(count < out.size(), "more than %zu garages", out.size());
        out[count++] = Garage{.at = {.x = sum.x / n, .y = sum.y / n}};
    }
    return count;
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace Checks
{
constexpr bool GroupsRowsOfShops()
{
    // Two rows as wil.scr places them: one along x at y 221.5, one along y at x 219.5.
    const std::array<Blocks, 6> shops{{{.x = 202.5F, .y = 221.5F},
                                       {.x = 219.5F, .y = 32.5F},
                                       {.x = 204.5F, .y = 221.5F},
                                       {.x = 219.5F, .y = 34.5F},
                                       {.x = 200.5F, .y = 221.5F},
                                       {.x = 219.5F, .y = 30.5F}}};
    std::array<Garage, 4> out{};
    const size_t n = GaragesOf(shops, out);
    return n == 2 && out[0].at.x == 202.5F && out[0].at.y == 221.5F && out[1].at.x == 219.5F && out[1].at.y == 32.5F;
}
static_assert(GroupsRowsOfShops());

constexpr bool FindsTheChurch()
{
    Places places;
    places.Add(Garage{.at = {.x = 10.5F, .y = 20.5F}});
    places.Add(Church{.at = {.x = 30.5F, .y = 40.5F}});
    return places.HasChurchAt({.x = 30.5F, .y = 40.5F}) && !places.HasChurchAt({.x = 10.5F, .y = 20.5F});
}
static_assert(FindsTheChurch());
} // namespace Checks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// The places the running district's script declares. Game thread, once per level.
Places PlacesOf(ScriptManager& script);
} // namespace PortRadar
