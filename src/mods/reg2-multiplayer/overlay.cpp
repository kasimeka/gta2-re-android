// See overlay.h. reG2's own layout is net/engine/overlay.cpp's DrawOverlay; this one reads the same text
// (reg2client::ReadOverlay) and moves what the port's HUD covers.
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/hud_text.h"

#include "common/triple_buffer.h"
#ifdef GTA2_RADAR
#include "radar/radar.h"
#endif
#include "reg2client/session.hpp"

#include <windows.h>
#include <types.hpp>
#include "Camera.hpp"
#include "Game.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

EXTERN_GLOBAL(Camera*, gViewCamera_676978);

namespace PortReg2Multiplayer
{
namespace
{
// The HUD's units (reG2 lays its overlay out in them too)
constexpr int32_t kWidth = 640;
constexpr int32_t kHeight = 480;
constexpr int32_t kLine = 16;
constexpr int32_t kEdge = 8;
// The corner's lines without a radar to sit above: reG2's place, three lines higher, clear of the HUD's lower edge
constexpr int32_t kCornerBottom = kHeight - 24 - (3 * kLine);
constexpr uint16_t kYellow = 7;
constexpr uint16_t kRed = 5;

// What the chat shows, for the UI thread: the netcode keeps 5 lines, each a short line of text
constexpr size_t kChatLines = 5;
constexpr size_t kChatChars = 120;
struct ChatFeed
{
    std::array<std::array<char, kChatChars>, kChatLines> lines{};
    size_t count = 0;
};
TripleBuffer<ChatFeed> gChat;

void PublishChat(const std::vector<std::string>& lines)
{
    ChatFeed& feed = gChat.Back();
    feed.count = std::min(lines.size(), kChatLines);
    for (size_t i = 0; i < feed.count; i++)
    {
        const std::string& line = lines.at(lines.size() - feed.count + i);
        const size_t n = std::min(line.size(), kChatChars - 1);
        std::ranges::copy(line.substr(0, n), feed.lines.at(i).begin());
        feed.lines.at(i).at(n) = '\0';
    }
    gChat.Publish();
}

// The round's line and the ping, the last at the bottom: above the radar when it shows, left-aligned with it; else
// right-aligned where reG2 has them, a little higher. The connection warning above them.
void DrawCorner(const std::vector<std::string>& corner, int warning, const Camera& camera)
{
    int32_t bottom = kCornerBottom;
    std::optional<int32_t> left;
#ifdef GTA2_RADAR
    if (const auto radar = PortRadar::ShownBox(camera))
    {
        constexpr int32_t kAboveRadar = 4;
        bottom = static_cast<int32_t>(radar->topLeft.y) - kAboveRadar - kLine;
        left = static_cast<int32_t>(radar->topLeft.x);
    }
#else
    (void)camera;
#endif
    const auto xFor = [&left](std::string_view text) { return left.value_or(kWidth - kEdge - HudText::Width(text)); };
    int32_t y = bottom - (static_cast<int32_t>(corner.size()) - 1) * kLine;
    for (const std::string& line : corner)
    {
        HudText::Draw(line, xFor(line), y);
        y += kLine;
    }
    if (warning > 0)
    {
        const std::string_view word = warning >= 2 ? "NO SIGNAL" : "LAG";
        HudText::DrawRemap(word, xFor(word), bottom - static_cast<int32_t>(corner.size()) * kLine,
                           warning >= 2 ? kRed : kYellow);
    }
}

// <text> centred at <y>, wrapped at spaces to fit the width less a margin; the y under it
auto DrawCentredWrapped(std::string_view text, int32_t y) -> int32_t
{
    constexpr int32_t kMargin = 32;
    while (!text.empty())
    {
        size_t end = text.size();
        while (HudText::Width(text.substr(0, end)) > kWidth - kMargin &&
               text.rfind(' ', end - 1) != std::string_view::npos && text.rfind(' ', end - 1) > 0)
        {
            end = text.rfind(' ', end - 1);
        }
        const std::string_view line = text.substr(0, end);
        HudText::Draw(line, (kWidth - HudText::Width(line)) / 2, y);
        y += kLine;
        text = end < text.size() ? text.substr(end + 1) : std::string_view();
    }
    return y;
}

auto Cells(std::string_view row) -> std::vector<std::string_view>
{
    std::vector<std::string_view> cells;
    for (size_t start = 0;;)
    {
        const size_t tab = row.find('\t', start);
        cells.push_back(row.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start));
        if (tab == std::string_view::npos)
        {
            return cells;
        }
        start = tab + 1;
    }
}

auto Numeric(std::string_view cell) -> bool
{
    return cell == "-" || (!cell.empty() && cell.front() >= '0' && cell.front() <= '9');
}

// Rows with tabs as a centred table: each column as wide as its widest cell, a column of numbers under its heading
// right-aligned (the font is proportional); the y under it
auto DrawTable(std::span<const std::string> rows, int32_t y) -> int32_t
{
    constexpr int32_t kGap = 24;
    std::vector<int32_t> widths;
    std::vector<bool> right;
    for (size_t r = 0; r < rows.size(); r++)
    {
        const std::vector<std::string_view> cells = Cells(rows[r]);
        widths.resize(std::max(widths.size(), cells.size()), 0);
        right.resize(widths.size(), true);
        for (size_t c = 0; c < cells.size(); c++)
        {
            widths[c] = std::max(widths[c], HudText::Width(cells[c]));
            right[c] = right[c] && (r == 0 || cells[c].empty() || Numeric(cells[c]));
        }
    }
    int32_t total = 0;
    for (size_t c = 0; c < widths.size(); c++)
    {
        total += widths[c] + (c > 0 && widths[c] > 0 ? kGap : 0);
    }
    for (const std::string& row : rows)
    {
        const std::vector<std::string_view> cells = Cells(row);
        int32_t x = (kWidth - total) / 2;
        for (size_t c = 0; c < cells.size(); c++)
        {
            HudText::Draw(cells[c], right[c] ? x + widths[c] - HudText::Width(cells[c]) : x, y);
            x += widths[c] + (widths[c] > 0 ? kGap : 0);
        }
        y += kLine;
    }
    return y;
}

auto IsTableRow(const std::string& line) -> bool
{
    return line.find('\t') != std::string::npos;
}

// The round's panel near the top (the HUD's score and wanted level are above it), the announcement under it
void DrawPanel(const reg2client::Overlay& overlay)
{
    constexpr int32_t kPanelTop = 56;
    int32_t y = kPanelTop;
    for (size_t i = 0; i < overlay.panel.size();)
    {
        if (IsTableRow(overlay.panel[i]))
        {
            size_t end = i;
            while (end < overlay.panel.size() && IsTableRow(overlay.panel[end]))
            {
                end++;
            }
            y = DrawTable(std::span(overlay.panel).subspan(i, end - i), y);
            i = end;
            continue;
        }
        y = overlay.panel[i].empty() ? y + kLine : DrawCentredWrapped(overlay.panel[i], y);
        i++;
    }
    if (!overlay.announcement.empty())
    {
        DrawCentredWrapped(overlay.announcement, overlay.panel.empty() ? kHeight / 4 : std::max(y + 8, kHeight / 4));
    }
    if (!overlay.banner.empty())
    {
        HudText::Draw(overlay.banner, (kWidth - HudText::Width(overlay.banner)) / 2, (kHeight / 2) - 24);
    }
    if (!overlay.centre.empty())
    {
        HudText::Draw(overlay.centre, (kWidth - HudText::Width(overlay.centre)) / 2, kHeight / 3);
    }
}
} // namespace

void DrawNetOverlay()
{
    static reg2client::Overlay overlay;
    reg2client::ReadOverlay(overlay);
    PublishChat(overlay.chat);
    if (gViewCamera_676978 == nullptr)
    {
        return;
    }
    DrawCorner(overlay.corner, overlay.warning, *gViewCamera_676978);
    DrawPanel(overlay);
}

void ChatLines(std::string& out)
{
    out.clear();
    const ChatFeed& feed = gChat.Latest();
    for (size_t i = 0; i < feed.count; i++)
    {
        out += feed.lines.at(i).data();
        out += '\n';
    }
}
} // namespace PortReg2Multiplayer
