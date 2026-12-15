// The in-game MP menu (the MP button): the scoreboard in the top half, the radar's map forced open below it.
#include "mods/reg2-multiplayer/menu.h"

#ifdef GTA2_RADAR
#include "radar/map/pause_map.h"
#endif
#ifdef GTA2_DUAL_SCREEN
#include "dual-screen/dual_screen.h"
#endif
#include "rendering/frame.h"
#include "rendering/rendering.h"
#include "rendering/view.h"
#include "reg2client/netplay.hpp"
#include "reg2client/session.hpp"

#include <windows.h>
#include <types.hpp>
#include "Draw.hpp"
#include "Game.hpp"
#include "Player.hpp"
#include "gtx_0x106C.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <span>
#include <string_view>
#include <vector>

namespace PortReg2Multiplayer
{
namespace
{
std::atomic<bool> gMenuOpen{false};

// The panel's text: a row's name, or a number, as the game's wide text
constexpr size_t kWideChars = 112;
using Wide = std::array<wchar_t, kWideChars>;

void ToWide(std::string_view text, Wide& out)
{
    const size_t n = std::min(text.size(), out.size() - 1);
    std::ranges::transform(text.substr(0, n), out.begin(),
                           [](char c) { return static_cast<wchar_t>(static_cast<unsigned char>(c)); });
    out.at(n) = L'\0';
}

void DrawRect(float x0, float y0, float x1, float y1, uint32_t rgba)
{
    const std::array<FrameVertex, 6> quad{{
        {x0, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        {x1, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        {x1, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        {x0, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        {x1, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        {x0, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
    }};
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, quad);
}

void Text(std::string_view text, s32 x, s32 y, u16 remap)
{
    Wide wide{};
    ToWide(text, wide);
    DrawText_5D7720(wide.data(), Fix16(x), Fix16(y), static_cast<u16>(gStyleTextFont_703BAA),
                    palette_types_enum::font_remaps_8, remap, 0, 0);
}

// A row's last column: dead, a bot, or its ping
auto Status(const reg2client::PlayerRow& row, std::span<char> out) -> std::string_view
{
    constexpr int kBot = -2;
    const int n = row.dead           ? std::snprintf(out.data(), out.size(), "DEAD")
                  : row.ping == kBot ? std::snprintf(out.data(), out.size(), "BOT")
                  : row.ping > 0     ? std::snprintf(out.data(), out.size(), "%dms", row.ping)
                                     : 0;
    return {out.data(), static_cast<size_t>(std::clamp(n, 0, static_cast<int>(out.size()) - 1))};
}
} // namespace

void SetMenuOpen(bool open)
{
    gMenuOpen.store(open, std::memory_order_release);
#ifdef GTA2_RADAR
    PortRadarMap::SetForcedOpen(open);
#endif
}

void DrawMenu()
{
    if (!gMenuOpen.load(std::memory_order_acquire) || gGame_0x40_67E008 == nullptr ||
        gGame_0x40_67E008->field_38_local_player == nullptr)
    {
        return;
    }
    const Camera& cam = gGame_0x40_67E008->field_38_local_player->field_14C_view_camera;
    float left = 0.0F;
    float top = 0.0F;
    float right = static_cast<float>(cam.field_68_screen_px_width);
    float bottom = static_cast<float>(cam.field_6C_screen_px_height);
#ifdef GTA2_DUAL_SCREEN
    if (PortDualScreen::Active())
    {
        left = -PortDualScreen::ViewportHudRightGap();
        top = -PortDualScreen::ViewportHudTopLift();
        right = static_cast<float>(cam.field_68_screen_px_width) + PortDualScreen::ViewportHudRightGap();
        bottom = static_cast<float>(kRefRows) + PortDualScreen::ViewportHudBottomGap();
    }
#endif

    static std::vector<reg2client::PlayerRow> rows;
    reg2client::Standings(rows);

    // A dark translucent backdrop with a border, in the top half; the map has the bottom half
    const float panelL = left + 8.0F;
    const float panelR = right - 8.0F;
    const float panelT = top + 6.0F;
    const float panelB = top + ((bottom - top) * 0.50F) - 4.0F;
    DrawRect(panelL - 2.0F, panelT - 2.0F, panelR + 2.0F, panelB + 2.0F, 0xC8000000U);
    DrawRect(panelL, panelT, panelR, panelB, 0xD810141CU);

    const float panelW = panelR - panelL;
    const auto xName = static_cast<s32>(panelL + 8.0F);
    const auto xFrags = static_cast<s32>(panelL + (panelW * 0.40F));
    const auto xMoney = static_cast<s32>(panelL + (panelW * 0.54F));
    const auto xStatus = static_cast<s32>(panelL + (panelW * 0.78F));

    constexpr u16 kHeaderRemap = 5;
    constexpr u16 kColumnRemap = 3;
    const auto yHeader = static_cast<s32>(panelT + 8.0F);
    std::string_view map = reg2client::GameNetUi::GetMapScrName();
    Text(map.substr(0, map.rfind('.')), xName, yHeader, kHeaderRemap);

    const s32 yCols = yHeader + 20;
    Text("PLAYER", xName, yCols, kColumnRemap);
    Text("KILLS", xFrags, yCols, kColumnRemap);
    Text("CASH", xMoney, yCols, kColumnRemap);
    Text("PING", xStatus, yCols, kColumnRemap);

    const s32 yStart = yCols + 18;
    const s32 availH = static_cast<s32>(panelB) - yStart - 6;
    const s32 rowStep = !rows.empty() && availH > 0 ? std::clamp(availH / static_cast<s32>(rows.size()), 14, 18) : 16;
    s32 y = yStart;
    for (const reg2client::PlayerRow& row : rows)
    {
        if (y + 12 >= static_cast<s32>(panelB))
        {
            break;
        }
        constexpr u16 kYouRemap = 5;
        constexpr u16 kDeadRemap = 2;
        const u16 remap = row.you ? kYouRemap : (row.dead ? kDeadRemap : 0);
        std::array<char, 24> number{};
        Text(row.name.substr(0, 14), xName, y, remap);
        Text({number.data(), static_cast<size_t>(std::snprintf(number.data(), number.size(), "%d", row.frags))}, xFrags,
             y, remap);
        Text({number.data(), static_cast<size_t>(std::snprintf(number.data(), number.size(), "$%d", row.money))},
             xMoney, y, remap);
        Text(Status(row, number), xStatus, y, remap);
        y += rowStep;
    }
}
} // namespace PortReg2Multiplayer
