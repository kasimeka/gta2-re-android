// The view both the radar and the pause map draw: the level's map picture (radar/picture), painted once per level,
// with the blips (radar/blips) over it.
#include "radar/view.h"
#include "radar/blips/blip_draws.h"
#include "radar/blips/places.h"
#include "radar/picture/map_picture.h"
#include "radar/radar_layout.h"

#include "GameSession.hpp"
#include "ScriptManager.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

#include "rendering/frame.h"
#include "rendering/rendering.h"
#include "rendering/texture_pool.h"

using PortRadar::Picture;

namespace
{
constexpr float kBorderWidth = 2.0F;
constexpr uint32_t kMapTint = 0xD8FFFFFFU;
constexpr uint32_t kBorderColour = 0xC0000000U;
// Which level a map picture shows: its map and style files.
// GameSession keeps file names in fields this long.
constexpr size_t kNameChars = 32;
struct LevelKey
{
    std::array<char, kNameChars> map{};
    std::array<char, kNameChars> style{};
    auto operator==(const LevelKey&) const -> bool = default;
};

auto KeyOf(GameSession& session) -> LevelKey
{
    LevelKey key{};
    const std::string_view map(session.GetMapName_4C5940());
    const std::string_view style(session.GetStyleName_4C5950());
    std::memcpy(key.map.data(), map.data(), std::min(map.size(), key.map.size() - 1));
    std::memcpy(key.style.data(), style.data(), std::min(style.size(), key.style.size() - 1));
    return key;
}

struct Painted
{
    LevelKey level;
    Picture picture;
};
std::optional<Painted> gPicture;
// Painted here, then copied into the renderer. All zero until used, so it stays in .bss.
constexpr size_t kPixelsAlign = 16;
alignas(kPixelsAlign) std::array<uint8_t, PortRadar::MapPicture::kBytes> gPixels{};

// The current level's picture, painted the first time the radar shows in it.
auto PictureOfLevel() -> const Picture&
{
    const LevelKey level = KeyOf(gGameSession_67E8E0);
    if (!gPicture || gPicture->level != level)
    {
        PortRadar::ForgetPicture();
        PortRadar::MapPicture::Build(*gMap_0x370_6F6268, *gGtx_0x106C_703DD4, gPixels);
        gPicture =
            Painted{.level = level,
                    .picture = {.texture = PortRendering::CreateMapTexture(gPixels),
                                .places = gScriptManager_6F8060 != nullptr ? PortRadar::PlacesOf(*gScriptManager_6F8060)
                                                                           : PortRadar::Places{}}};
    }
    return gPicture->picture;
}

} // namespace

void PortRadar::ForgetPicture()
{
    if (gPicture)
    {
        PortRendering::ReleaseTexture(gPicture->picture.texture);
        gPicture.reset();
    }
}

void PortRadar::DrawView(const Hud_Arrow_7C_Array& arrows, const Ped& player, const Window& window, const Box& box,
                         float uiScale)
{
    const Picture& picture = PictureOfLevel();
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, BorderQuad(box, kBorderWidth * uiScale, kBorderColour));
    PortRendering::DrawTriangles(picture.texture, Blend::Alpha, MapQuad(window, box, kMapTint));
    DrawPlaces(picture.places, window, box, uiScale);
    DrawArrowBlips(arrows, picture.places, player, window, box, uiScale);
    DrawPlayer(player, window, box, uiScale);
}
