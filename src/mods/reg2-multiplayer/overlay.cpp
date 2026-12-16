// See overlay.h. reG2's own layout is net/engine/overlay.cpp's DrawOverlay; this one reads the same text
// (reg2client::ReadOverlay) and moves what the port's HUD covers.
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/hud_text.h"

#include "common/triple_buffer.h"
#ifdef GTA2_RADAR
#include "radar/radar.h"
#endif
#include "reg2client/session.hpp"

#include "Camera.hpp"
#include "Function.hpp"
#include "Game.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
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
// right-aligned where reG2 has them, a little higher. The connection warning above them. The top of what it took, in
// the HUD's units (kept to the bottom edge)
auto DrawCorner(const std::vector<std::string>& corner, int warning, const Camera& camera) -> int32_t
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
    int32_t y = bottom - ((static_cast<int32_t>(corner.size()) - 1) * kLine);
    for (const std::string& line : corner)
    {
        HudText::Draw(line, xFor(line), y);
        y += kLine;
    }
    const int32_t top = bottom - (static_cast<int32_t>(corner.size()) * kLine);
    if (warning > 0)
    {
        const std::string_view word = warning >= 2 ? "NO SIGNAL" : "LAG";
        HudText::DrawRemap(word, xFor(word), top, warning >= 2 ? kRed : kYellow);
    }
    return top;
}

// The round's panel on the screen as it is, not in the HUD's 640x480: that layout keeps each part to its nearest edge
// (rows past y 320 to the bottom, columns past x 500 to the right), which pulls a tall or wide panel apart on a narrow
// screen. Laid out in the font's units, `scale` pixels each: shrunk from the UI scale as far as kMinShrink to fit
// the screen's width and the room above the corner's lines; what is wider still wraps (a line) or is cut (a table)
struct Fit
{
    float scale;                              // pixels to the font's unit
    float screenWidth;                        // pixels
    [[nodiscard]] auto Width() const -> float // the screen's, in units
    {
        return screenWidth / scale;
    }
};

constexpr int32_t kGap = 24; // between a table's columns
constexpr int32_t kWrapMargin = 32;
constexpr float kMinShrink = 0.6F;

void DrawCentred(std::string_view line, float y, const Fit& fit)
{
    HudText::DrawAt(line, (fit.screenWidth - (static_cast<float>(HudText::Width(line)) * fit.scale)) / 2, y, fit.scale);
}

// <text> centred at <y> (pixels), wrapped at spaces to fit the width less a margin; the y under it
auto DrawCentredWrapped(std::string_view text, float y, const Fit& fit) -> float
{
    const float width = fit.Width() - static_cast<float>(kWrapMargin);
    while (!text.empty())
    {
        size_t end = text.size();
        while (static_cast<float>(HudText::Width(text.substr(0, end))) > width &&
               text.rfind(' ', end - 1) != std::string_view::npos && text.rfind(' ', end - 1) > 0)
        {
            end = text.rfind(' ', end - 1);
        }
        DrawCentred(text.substr(0, end), y, fit);
        y += static_cast<float>(kLine) * fit.scale;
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

// Rows with tabs as a table: each column as wide as its widest cell, a column of numbers under its heading
// right-aligned (the font is proportional)
struct Table
{
    std::vector<int32_t> widths;
    std::vector<bool> right;
    int32_t total = 0; // units
};

auto LayOutTable(std::span<const std::string> rows) -> Table
{
    Table t;
    for (size_t r = 0; r < rows.size(); r++)
    {
        const std::vector<std::string_view> cells = Cells(rows[r]);
        t.widths.resize(std::max(t.widths.size(), cells.size()), 0);
        t.right.resize(t.widths.size(), true);
        for (size_t col = 0; col < cells.size(); col++)
        {
            t.widths[col] = std::max(t.widths[col], HudText::Width(cells[col]));
            t.right[col] = t.right[col] && (r == 0 || cells[col].empty() || Numeric(cells[col]));
        }
    }
    for (size_t col = 0; col < t.widths.size(); col++)
    {
        t.total += t.widths[col] + (col > 0 && t.widths[col] > 0 ? kGap : 0);
    }
    return t;
}

// Centred at <y> (pixels); the y under it
auto DrawTable(std::span<const std::string> rows, float y, const Fit& fit) -> float
{
    const Table t = LayOutTable(rows);
    for (const std::string& row : rows)
    {
        const std::vector<std::string_view> cells = Cells(row);
        float x = (fit.screenWidth - (static_cast<float>(t.total) * fit.scale)) / 2;
        for (size_t col = 0; col < cells.size(); col++)
        {
            const int32_t indent = t.right[col] ? t.widths[col] - HudText::Width(cells[col]) : 0;
            HudText::DrawAt(cells[col], x + (static_cast<float>(indent) * fit.scale), y, fit.scale);
            x += static_cast<float>(t.widths[col] + (t.widths[col] > 0 ? kGap : 0)) * fit.scale;
        }
        y += static_cast<float>(kLine) * fit.scale;
    }
    return y;
}

auto IsTableRow(const std::string& line) -> bool
{
    return line.find('\t') != std::string::npos;
}

// The panel's runs of table rows and single lines, in order
template <class Each>
void ForEachPart(const std::vector<std::string>& panel, Each each)
{
    for (size_t i = 0; i < panel.size();)
    {
        size_t end = i + 1;
        if (IsTableRow(panel[i]))
        {
            while (end < panel.size() && IsTableRow(panel[end]))
            {
                end++;
            }
        }
        each(std::span(panel).subspan(i, end - i), IsTableRow(panel[i]));
        i = end;
    }
}

// The panel at full size (the UI scale): its widest part and its lines, in units
struct Extent
{
    int32_t width = 0;
    int32_t lines = 0;
};

auto Measure(const std::vector<std::string>& panel) -> Extent
{
    Extent extent;
    ForEachPart(panel, [&extent](std::span<const std::string> part, bool table) {
        extent.width = std::max(extent.width, table ? LayOutTable(part).total : HudText::Width(part.front()));
        extent.lines += static_cast<int32_t>(part.size());
    });
    return extent;
}

// The round's panel near the top (the HUD's score and wanted level are above it), shrunk to fit above <bottom>
// (pixels), the announcement under it
void DrawPanel(const reg2client::Overlay& overlay, const Camera& camera, float bottom)
{
    constexpr int32_t kPanelTop = 56;
    constexpr int32_t kEdges = 2 * kEdge;
    const float unit = camera.field_A8_ui_scale.ToFloat();
    const auto screenWidth = static_cast<float>(camera.field_68_screen_px_width);
    const float top = static_cast<float>(kPanelTop) * unit;
    const Extent extent = Measure(overlay.panel);
    const float wide = extent.width > 0 ? (screenWidth - (static_cast<float>(kEdges) * unit)) /
                                              (static_cast<float>(extent.width) * unit)
                                        : 1;
    const float tall = extent.lines > 0 ? (bottom - top) / (static_cast<float>(extent.lines * kLine) * unit) : 1;
    const Fit fit{.scale = unit * std::clamp(std::min(wide, tall), kMinShrink, 1.0F), .screenWidth = screenWidth};
    float y = top;
    ForEachPart(overlay.panel, [&y, &fit](std::span<const std::string> part, bool table) {
        if (table)
        {
            y = DrawTable(part, y, fit);
        }
        else if (part.front().empty())
        {
            y += static_cast<float>(kLine) * fit.scale;
        }
        else
        {
            y = DrawCentredWrapped(part.front(), y, fit);
        }
    });
    if (!overlay.announcement.empty())
    {
        constexpr int32_t kBelowPanel = 8;
        constexpr float kQuarterDown = static_cast<float>(kHeight) / 4;
        const float quarter = kQuarterDown * unit;
        DrawCentredWrapped(overlay.announcement,
                           overlay.panel.empty() ? quarter
                                                 : std::max(y + (static_cast<float>(kBelowPanel) * fit.scale), quarter),
                           fit);
    }
    if (!overlay.banner.empty())
    {
        constexpr int32_t kAboveMiddle = 24;
        HudText::Draw(overlay.banner, (kWidth - HudText::Width(overlay.banner)) / 2, (kHeight / 2) - kAboveMiddle);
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
    const Camera& camera = *gViewCamera_676978;
    const int32_t cornerTop = DrawCorner(overlay.corner, overlay.warning, camera);
    // The corner is kept to the bottom edge: its distance to the HUD's bottom is its distance to the screen's
    constexpr int32_t kAboveCorner = 8;
    const float unit = camera.field_A8_ui_scale.ToFloat();
    const float bottom = static_cast<float>(camera.field_6C_screen_px_height) -
                         (static_cast<float>(kHeight - cornerTop + kAboveCorner) * unit);
    DrawPanel(overlay, camera, bottom);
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
