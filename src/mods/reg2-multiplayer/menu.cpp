// The in-game MP menu (the MP button): the scoreboard in the top half, the radar's map forced open below it.
#include "mods/reg2-multiplayer/menu.h"
#include "mods/reg2-multiplayer/hud_text.h"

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

#include <types.hpp>
#include "Game.hpp"
#include "Player.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <charconv>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace PortReg2Multiplayer
{
namespace
{
std::atomic<bool> gMenuOpen{false};

struct Rect
{
    float left, top, right, bottom;
};

void DrawRect(const Rect& rect, uint32_t rgba)
{
    const auto corner = [rgba](float x, float y) {
        return FrameVertex{.x = x,
                           .y = y,
                           .w = 1.0F,
                           .u = 0.0F,
                           .v = 0.0F,
                           .rgba = rgba,
                           .wx = 0.0F,
                           .wy = 0.0F,
                           .wz = 0.0F,
                           .lit = LitKind::Unlit};
    };
    const std::array<FrameVertex, 6> quad{
        corner(rect.left, rect.top), corner(rect.right, rect.top),    corner(rect.right, rect.bottom),
        corner(rect.left, rect.top), corner(rect.right, rect.bottom), corner(rect.left, rect.bottom),
    };
    PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, quad);
}

void Text(std::string_view text, s32 x, s32 y, u16 remap)
{
    HudText::DrawRemap(text, x, y, remap);
}

// <prefix><value><suffix> in <out>
auto Number(std::span<char> out, std::string_view prefix, int value, std::string_view suffix = {}) -> std::string_view
{
    char* end = std::ranges::copy(prefix.substr(0, out.size()), out.data()).out;
    end = std::to_chars(end, out.data() + out.size(), value).ptr;
    const auto room = static_cast<size_t>(out.data() + out.size() - end);
    end = std::ranges::copy(suffix.substr(0, room), end).out;
    return {out.data(), static_cast<size_t>(end - out.data())};
}

// A row's last column: dead, a bot, or its ping
auto Status(const reg2client::PlayerRow& row, std::span<char> out) -> std::string_view
{
    constexpr int kBot = -2;
    if (row.dead)
    {
        return "DEAD";
    }
    if (row.ping == kBot)
    {
        return "BOT";
    }
    return row.ping > 0 ? Number(out, "", row.ping, "ms") : std::string_view{};
}

auto RemapOf(const reg2client::PlayerRow& row) -> u16
{
    constexpr u16 kYouRemap = 5;
    constexpr u16 kDeadRemap = 2;
    if (row.you)
    {
        return kYouRemap;
    }
    return row.dead ? kDeadRemap : 0;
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
    auto right = static_cast<float>(cam.field_68_screen_px_width);
    auto bottom = static_cast<float>(cam.field_6C_screen_px_height);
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
    constexpr float kMarginX = 8.0F;
    constexpr float kMarginTop = 6.0F;
    constexpr float kMarginBottom = 4.0F;
    constexpr float kBorder = 2.0F;
    constexpr float kTopHalf = 0.5F;
    constexpr uint32_t kBorderRgba = 0xC8000000U;
    constexpr uint32_t kPanelRgba = 0xD810141CU;
    const Rect panel{.left = left + kMarginX,
                     .top = top + kMarginTop,
                     .right = right - kMarginX,
                     .bottom = top + ((bottom - top) * kTopHalf) - kMarginBottom};
    DrawRect({.left = panel.left - kBorder,
              .top = panel.top - kBorder,
              .right = panel.right + kBorder,
              .bottom = panel.bottom + kBorder},
             kBorderRgba);
    DrawRect(panel, kPanelRgba);

    const float panelW = panel.right - panel.left;
    const auto xName = static_cast<s32>(panel.left + kMarginX);
    const auto xFrags = static_cast<s32>(panel.left + (panelW * 0.40F));
    const auto xMoney = static_cast<s32>(panel.left + (panelW * 0.54F));
    const auto xStatus = static_cast<s32>(panel.left + (panelW * 0.78F));

    constexpr u16 kHeaderRemap = 5;
    constexpr u16 kColumnRemap = 3;
    const auto yHeader = static_cast<s32>(panel.top + kMarginX);
    const std::string_view map = reg2client::GameNetUi::GetMapScrName();
    Text(map.substr(0, map.rfind('.')), xName, yHeader, kHeaderRemap);

    const s32 yCols = yHeader + 20;
    Text("PLAYER", xName, yCols, kColumnRemap);
    Text("KILLS", xFrags, yCols, kColumnRemap);
    Text("CASH", xMoney, yCols, kColumnRemap);
    Text("PING", xStatus, yCols, kColumnRemap);

    constexpr s32 kRowHeight = 12;
    constexpr s32 kMinRowStep = 14;
    constexpr s32 kMaxRowStep = 18;
    constexpr size_t kNameChars = 14;
    const s32 yStart = yCols + kMaxRowStep;
    const s32 availH = static_cast<s32>(panel.bottom) - yStart - 6;
    const s32 rowStep =
        !rows.empty() && availH > 0 ? std::clamp(availH / static_cast<s32>(rows.size()), kMinRowStep, kMaxRowStep) : 16;
    s32 y = yStart;
    for (const reg2client::PlayerRow& row : rows)
    {
        if (y + kRowHeight >= static_cast<s32>(panel.bottom))
        {
            break;
        }
        const u16 remap = RemapOf(row);
        constexpr size_t kNumberChars = 24;
        std::array<char, kNumberChars> number{};
        Text(row.name.substr(0, kNameChars), xName, y, remap);
        Text(Number(number, "", row.frags), xFrags, y, remap);
        Text(Number(number, "$", row.money), xMoney, y, remap);
        Text(Status(row, number), xStatus, y, remap);
        y += rowStep;
    }
}
} // namespace PortReg2Multiplayer
