#include "radar/blips/places.h"

#include "ScriptManager.hpp"
#include "ScriptThread.hpp"
#include "enums.hpp"
#include "radar/radar_layout.h"

#include <Fix16_Vec.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <types.hpp>

namespace
{
using PortRadar::Blocks;

// ScriptManager::field_46C_base_pointers: every command the district's script holds.
constexpr u16 kCommandSlots = 6000;
// The arrow colours a gang can have (the HUD's arrow sprites 1 to 7); 0 is a gang declared without one.
constexpr uint8_t kLastArrowColour = 7;

auto BlocksOf(const Fix16_Vec& v) -> Blocks
{
    return {.x = v.x.ToFloat(), .y = v.y.ToFloat()};
}

auto IsObjectDeclaration(u16 type) -> bool
{
    return type >= SCRCMD_OBJ_DECSET_2D && type <= SCRCMD_OBJ_DECSET_3D_STR;
}
} // namespace

auto PortRadar::PlacesOf(ScriptManager& script) -> Places
{
    Places places;
    std::array<Blocks, kMaxCarShops> shops{};
    size_t shopCount = 0;
    for (u16 slot = 0; slot < kCommandSlots; ++slot)
    {
        const SCR_CMD_HEADER* command = script.GetBasePointer_512770(slot);
        if (command == nullptr)
        {
            continue;
        }
        const u16 type = command->field_2_type;
        if (type == SCRCMD_DO_SAVE_GAME)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the command type names its struct
            places.Add(Church{.at = BlocksOf(static_cast<const SCR_DO_SAVE_GAME*>(command)->field_C_rect.field_0_pos)});
        }
        else if (type == SCRCMD_SET_GANG_INFO1 || type == SCRCMD_SET_GANG_INFO2)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the command type names its struct
            const auto* gang = static_cast<const SCR_SET_GANG_INFO*>(command);
            const Blocks home = BlocksOf(gang->field_10_pos);
            // A gang the district only names (bil.scr's fourth) has no home and no arrow.
            if (gang->field_E_arrow_id > 0 && gang->field_E_arrow_id <= kLastArrowColour && (home.x > 0 || home.y > 0))
            {
                places.Add(GangHome{.at = home, .arrowColour = gang->field_E_arrow_id});
            }
        }
        else if (IsObjectDeclaration(type))
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the command type names its struct
            const auto* object = static_cast<const SCR_OBJ_DATA*>(command);
            if (object->field_18_obj_id == objects::car_shop_130)
            {
                GTA2_ASSERT(shopCount < shops.size(), "more than %zu car shops", shops.size());
                shops[shopCount++] = BlocksOf(object->field_C_pos);
            }
        }
    }
    std::array<Garage, kMaxPlaces> garages{};
    const size_t garageCount = GaragesOf(std::span(shops).first(shopCount), garages);
    for (const Garage& garage : std::span(garages).first(garageCount))
    {
        places.Add(garage);
    }
    return places;
}
