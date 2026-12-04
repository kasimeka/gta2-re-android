#include "church-arrow/church_arrow.h"

#include "Hud.hpp"
#include "ScriptManager.hpp"
#include "ScriptThread.hpp"

#include <Fix16_Vec.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <types.hpp>
#include <utility>

#include "common/gta2_assert.h"

using PortChurchArrow::ChurchArrowMode;

namespace
{
// A player-colour arrow sprite (Hud_Arrow::SetPlayerArrowColour_5D0DC0), which single player never shows, so the church
// arrow reads apart from the mission and gang arrows.
constexpr s16 kArrowSprite = 7;
// Hud_Arrow::Reset_4CA610's colour: the arrow alone, with no letter drawn over it.
constexpr s32 kPlainArrow = 4;

// The arrow this slice placed: which HUD's arrows (a level's HUD may be another object) and which of them.
struct Placed
{
    const Hud_Arrow_7C_Array* arrows;
    size_t index;
};

enum class Step : uint8_t
{
    Keep,
    Place,
    Remove,
};

constexpr auto Decide(ChurchArrowMode mode, const std::optional<Placed>& placed) -> Step
{
    switch (mode)
    {
    case ChurchArrowMode::Hidden:
        return placed ? Step::Remove : Step::Keep;
    case ChurchArrowMode::Shown:
        return placed ? Step::Keep : Step::Place;
    }
    std::unreachable();
}
constexpr std::optional<Placed> kSomePlaced = Placed{.arrows = nullptr, .index = 0};
static_assert(Decide(ChurchArrowMode::Shown, std::nullopt) == Step::Place &&
              Decide(ChurchArrowMode::Hidden, kSomePlaced) == Step::Remove);
static_assert(Decide(ChurchArrowMode::Shown, kSomePlaced) == Step::Keep &&
              Decide(ChurchArrowMode::Hidden, std::nullopt) == Step::Keep);

ChurchArrowMode gMode = ChurchArrowMode::Hidden;
std::optional<Placed> gPlaced;

template <typename Arrows>
auto ArrowAt(Arrows& arrows, size_t index) -> auto&
{
    GTA2_ASSERT(index < std::size(arrows.field_0_array), "church arrow index %zu out of range", index);
    return arrows.field_0_array[index];
}

// Still ours: the game releases every arrow when a level ends, and the slot may then be handed to a script.
auto Intact(const Hud_Arrow_7C_Array& arrows, const Placed& placed) -> bool
{
    if (placed.arrows != &arrows)
    {
        return false;
    }
    const Hud_ArrowTargets& targets = ArrowAt(arrows, placed.index).field_18_targets;
    return targets.field_10_gang_info.field_6_in_use != 0 &&
           targets.field_18_primary_target.field_10_target_type == ArrowTargetType::XYZ_Coord_1 &&
           targets.field_2C_arrow_sprt_idx == kArrowSprite;
}

// The church: the area the district's script saves the game in (its DO_SAVE_GAME command), none outside a level.
auto FindChurch() -> std::optional<Fix16_Vec>
{
    if (gScriptManager_6F8060 == nullptr)
    {
        return std::nullopt;
    }
    const SCR_CMD_HEADER* command = gScriptManager_6F8060->FindCommandByType_512100(SCRCMD_DO_SAVE_GAME, 0);
    if (command == nullptr)
    {
        return std::nullopt;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the command type names its struct
    return static_cast<const SCR_DO_SAVE_GAME*>(command)->field_C_rect.field_0_pos;
}

auto Place(Hud_Arrow_7C_Array& arrows) -> std::optional<Placed>
{
    const std::optional<Fix16_Vec> church = FindChurch();
    const auto* const first = std::begin(arrows.field_0_array);
    const auto* const last = std::end(arrows.field_0_array);
    // AllocArrow_5D1050 dereferences what FindFreeArrow_5D1020 returns, so only call it when an arrow is free.
    const bool anyFree = std::any_of(
        first, last, [](const Hud_Arrow& a) { return a.field_18_targets.field_10_gang_info.field_6_in_use == 0; });
    if (!church || !anyFree)
    {
        return std::nullopt;
    }
    Hud_Arrow* const arrow = arrows.AllocArrow_5D1050();
    arrow->SetArrowAim_476840(church->x, church->y, church->z);
    arrow->SetArrowColour_5D0510(kPlainArrow);
    arrow->field_18_targets.field_2C_arrow_sprt_idx = kArrowSprite;
    return Placed{.arrows = &arrows, .index = static_cast<size_t>(arrow - first)};
}

// What SCRCMD_REMOVE_ARROW_508E80 does, and the slot freed as ReleaseAllArrows_5D10B0 frees it.
void Remove(Hud_Arrow_7C_Array& arrows, size_t index)
{
    Hud_ArrowTargets& targets = ArrowAt(arrows, index).field_18_targets;
    targets.field_18_primary_target.field_10_target_type = ArrowTargetType::Nothing_0;
    targets.field_3C_secondary_target.field_10_target_type = ArrowTargetType::Nothing_0;
    targets.field_10_gang_info.field_6_in_use = 0;
}
} // namespace

void PortChurchArrow::SetMode(ChurchArrowMode mode)
{
    gMode = mode;
}

void PortChurchArrow::Update(Hud_Arrow_7C_Array& arrows)
{
    if (gPlaced && !Intact(arrows, *gPlaced))
    {
        gPlaced.reset();
    }
    switch (Decide(gMode, gPlaced))
    {
    case Step::Keep:
        return;
    case Step::Place:
        gPlaced = Place(arrows);
        return;
    case Step::Remove:
        if (const std::optional<Placed> placed = std::exchange(gPlaced, std::nullopt))
        {
            Remove(arrows, placed->index);
        }
        return;
    }
}
