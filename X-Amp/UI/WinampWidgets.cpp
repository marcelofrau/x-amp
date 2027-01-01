#include "WinampWidgets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace XAmp::UI::Widgets
{
namespace
{
void DrawCornerScrew(ImDrawList* draw, ImVec2 center, float radius, const Theme& theme)
{
    draw->AddCircleFilled(center, radius, theme.bevelLo.ToImU32(1.0f), 12);
    draw->AddCircleFilled({ center.x - 0.5f, center.y - 0.5f }, radius * 0.78f, theme.chassisAlt.ToImU32(1.0f), 12);
    draw->AddCircle(center, radius, theme.bevelHi.ToImU32(0.55f), 12, 1.0f);
    const float d = radius * 0.45f;
    draw->AddLine({ center.x - d, center.y - d }, { center.x + d, center.y + d }, theme.bevelLo.ToImU32(0.95f), 1.2f);
}

void DrawSevenSegDigit(
    ImDrawList* draw,
    ImVec2 pos,
    float w,
    float h,
    float thick,
    int digit,
    ImU32 litCol,
    ImU32 dimCol)
{
    // Bitmask: 0=top, 1=top-right, 2=bot-right, 3=bottom, 4=bot-left, 5=top-left, 6=middle
    static constexpr std::array<std::uint8_t, 10> kMasks = {
        0b0111111, // 0
        0b0000110, // 1
        0b1011011, // 2
        0b1001111, // 3
        0b1100110, // 4
        0b1101101, // 5
        0b1111101, // 6
        0b0000111, // 7
        0b1111111, // 8
        0b1101111, // 9
    };

    const std::uint8_t mask = (digit >= 0 && digit <= 9) ? kMasks[static_cast<std::size_t>(digit)] : 0;
    const float midY = pos.y + h * 0.5f;
    const float g = std::max(1.0f, thick * 0.45f);

    const auto seg = [&](int bit, ImVec2 a, ImVec2 b) {
        const ImU32 col = ((mask & (1u << bit)) != 0) ? litCol : dimCol;
        draw->AddRectFilled(a, b, col, thick * 0.25f);
    };

    // Horizontal segments (0: top, 6: mid, 3: bottom)
    seg(0, { pos.x + g, pos.y }, { pos.x + w - g, pos.y + thick });
    seg(6, { pos.x + g, midY - thick * 0.5f }, { pos.x + w - g, midY + thick * 0.5f });
    seg(3, { pos.x + g, pos.y + h - thick }, { pos.x + w - g, pos.y + h });

    // Vertical segments
    seg(5, { pos.x, pos.y + g }, { pos.x + thick, midY - g * 0.5f });
    seg(1, { pos.x + w - thick, pos.y + g }, { pos.x + w, midY - g * 0.5f });
    seg(4, { pos.x, midY + g * 0.5f }, { pos.x + thick, pos.y + h - g });
    seg(2, { pos.x + w - thick, midY + g * 0.5f }, { pos.x + w, pos.y + h - g });
}
}

void DrawRackChassis(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    bool focused,
    float scale)
{
    const ImU32 topCol = theme.chassisBg.Scale(1.12f).ToImU32(1.0f);
    const ImU32 botCol = theme.chassisAlt.Scale(0.92f).ToImU32(1.0f);
    draw->AddRectFilledMultiColor(min, max, topCol, topCol, botCol, botCol);

    // Subtle horizontal brushed-steel micro-lines
    const float step = std::max(3.0f, std::round(4.0f * scale));
    const ImU32 brushCol = theme.bevelHi.ToImU32(0.05f);
    for (float y = min.y + step; y < max.y - 2.0f; y += step)
        draw->AddLine({ min.x + 2.0f, y }, { max.x - 2.0f, y }, brushCol, 1.0f);

    // Clean single 1px metallic rack border (no loud double cyan frame)
    const ImU32 hi = focused ? theme.bevelHi.ToImU32(0.55f) : theme.bevelHi.ToImU32(0.35f);
    const ImU32 lo = theme.bevelLo.ToImU32(0.92f);
    const float bw = std::max(1.0f, 1.2f * scale);

    draw->AddLine({ min.x, min.y }, { max.x, min.y }, hi, bw);
    draw->AddLine({ min.x, min.y }, { min.x, max.y }, hi, bw);
    draw->AddLine({ min.x, max.y }, { max.x, max.y }, lo, bw);
    draw->AddLine({ max.x, min.y }, { max.x, max.y }, lo, bw);

    // Subtle corner rack screws
    const float inset = std::max(6.0f, 8.0f * scale);
    const float r = std::max(2.2f, 2.8f * scale);
    DrawCornerScrew(draw, { min.x + inset, min.y + inset }, r, theme);
    DrawCornerScrew(draw, { max.x - inset, min.y + inset }, r, theme);
    DrawCornerScrew(draw, { min.x + inset, max.y - inset }, r, theme);
    DrawCornerScrew(draw, { max.x - inset, max.y - inset }, r, theme);
}

void DrawWinampTitleBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const char* title,
    const Theme& theme,
    bool focused,
    float scale)
{
    draw->AddRectFilled(min, max, theme.titleBg.ToImU32(0.85f));
    draw->AddLine({ min.x + 8.0f * scale, max.y }, { max.x - 8.0f * scale, max.y }, theme.bevelLo.ToImU32(0.85f), 1.0f);

    const float h = max.y - min.y;
    const float cy = std::round((min.y + max.y) * 0.5f);
    const ImVec2 textSize = ImGui::CalcTextSize(title);
    const float titleX0 = (min.x + max.x - textSize.x) * 0.5f;
    const float titleX1 = titleX0 + textSize.x;
    const float pad = 18.0f * scale;
    const float gap = 14.0f * scale;

    // Classic Winamp 3-line brushed horizontal bars flanking the clean borderless title text
    const float linePitch = std::max(3.0f, std::round(4.0f * scale));
    const ImU32 outerLineCol = focused ? theme.bevelHi.ToImU32(0.45f) : theme.titleStripe.ToImU32(0.35f);
    const ImU32 midLineCol = focused ? theme.lcdAccent.ToImU32(0.60f) : theme.titleStripe.ToImU32(0.45f);
    for (int i = -1; i <= 1; ++i)
    {
        const float ly = cy + static_cast<float>(i) * linePitch;
        const ImU32 col = (i == 0) ? midLineCol : outerLineCol;
        if (titleX0 - gap > min.x + pad)
            draw->AddLine({ min.x + pad, ly }, { titleX0 - gap, ly }, col, 1.0f);
        if (max.x - pad > titleX1 + gap)
            draw->AddLine({ titleX1 + gap, ly }, { max.x - pad, ly }, col, 1.0f);
    }

    draw->AddText(
        { std::round(titleX0), std::round(min.y + (h - textSize.y) * 0.5f) },
        focused ? theme.textMuted.ToImU32(0.95f) : theme.titleFg.ToImU32(0.75f),
        title);
}

void DrawSunkenLcd(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    bool drawDotGrid,
    float scale)
{
    draw->AddRectFilled(min, max, theme.lcdBg.ToImU32(1.0f));

    if (drawDotGrid)
    {
        const float step = std::max(6.0f, std::round(8.0f * scale));
        const ImU32 gridCol = theme.lcdGrid.ToImU32(0.85f);
        for (float y = min.y + step; y < max.y - 2.0f; y += step)
        {
            for (float x = min.x + step; x < max.x - 2.0f; x += step)
                draw->AddRectFilled({ x, y }, { x + 1.5f, y + 1.5f }, gridCol);
        }
    }

    // Sunken inverted bevel (dark top/left, bright bottom/right)
    const ImU32 lo = theme.bevelLo.ToImU32(1.0f);
    const ImU32 hi = theme.bevelHi.ToImU32(0.70f);
    draw->AddLine({ min.x, min.y }, { max.x, min.y }, lo, 1.5f);
    draw->AddLine({ min.x, min.y }, { min.x, max.y }, lo, 1.5f);
    draw->AddLine({ min.x, max.y }, { max.x, max.y }, hi, 1.5f);
    draw->AddLine({ max.x, min.y }, { max.x, max.y }, hi, 1.5f);
}

void DrawSevenSegTime(
    ImDrawList* draw,
    ImVec2 origin,
    float digitHeight,
    double seconds,
    bool negative,
    const Theme& theme)
{
    const int totalSec = std::max(0, static_cast<int>(std::floor(seconds)));
    const int mins = std::min(99, totalSec / 60);
    const int secs = totalSec % 60;

    const float digitW = digitHeight * 0.56f;
    const float thick = std::max(2.5f, digitHeight * 0.13f);
    const float gap = digitHeight * 0.16f;
    const float colonW = digitHeight * 0.24f;
    const ImU32 lit = theme.lcdFg.ToImU32(1.0f);
    const ImU32 dim = theme.lcdFgDim.ToImU32(0.75f);

    float x = origin.x;
    if (negative)
    {
        const float midY = origin.y + digitHeight * 0.5f;
        draw->AddRectFilled(
            { x, midY - thick * 0.5f },
            { x + digitW * 0.45f, midY + thick * 0.5f },
            lit);
        x += digitW * 0.55f;
    }

    DrawSevenSegDigit(draw, { x, origin.y }, digitW, digitHeight, thick, mins / 10, lit, dim);
    x += digitW + gap;
    DrawSevenSegDigit(draw, { x, origin.y }, digitW, digitHeight, thick, mins % 10, lit, dim);
    x += digitW + gap;

    // Colon dots
    const float dotR = std::max(2.0f, thick * 0.65f);
    draw->AddRectFilled(
        { x + colonW * 0.25f, origin.y + digitHeight * 0.28f },
        { x + colonW * 0.25f + dotR, origin.y + digitHeight * 0.28f + dotR },
        lit);
    draw->AddRectFilled(
        { x + colonW * 0.25f, origin.y + digitHeight * 0.66f },
        { x + colonW * 0.25f + dotR, origin.y + digitHeight * 0.66f + dotR },
        lit);
    x += colonW + gap * 0.6f;

    DrawSevenSegDigit(draw, { x, origin.y }, digitW, digitHeight, thick, secs / 10, lit, dim);
    x += digitW + gap;
    DrawSevenSegDigit(draw, { x, origin.y }, digitW, digitHeight, thick, secs % 10, lit, dim);
}

void DrawLedVuBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    float level,
    float peak,
    bool showPeakHold,
    int segments,
    const Theme& theme)
{
    segments = std::max(4, segments);
    const float width = max.x - min.x;
    const float gap = std::max(1.5f, width / static_cast<float>(segments) * 0.22f);
    const float segW = (width - gap * static_cast<float>(segments - 1)) / static_cast<float>(segments);

    const int litCount = static_cast<int>(std::round(std::clamp(level, 0.0f, 1.0f) * static_cast<float>(segments)));
    const int peakIdx = static_cast<int>(std::round(std::clamp(peak, 0.0f, 1.0f) * static_cast<float>(segments - 1)));

    for (int i = 0; i < segments; ++i)
    {
        const float x0 = min.x + static_cast<float>(i) * (segW + gap);
        const float x1 = x0 + segW;
        const float norm = static_cast<float>(i) / static_cast<float>(segments - 1);
        const bool isLit = i < litCount;
        const bool isPeak = showPeakHold && peak > 0.02f && i == peakIdx;

        ImU32 col = theme.vuOff.ToImU32(1.0f);
        if (isPeak)
            col = theme.textHighlight.ToImU32(1.0f);
        else if (isLit)
            col = theme.VuColor(norm).ToImU32(1.0f);

        draw->AddRectFilled({ x0, min.y }, { x1, max.y }, col, 1.0f);
    }
}

void DrawMiniSpectrum(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const float* bars,
    const float* barPeaks,
    std::size_t sourceBarCount,
    int displayBars,
    bool showPeakHold,
    const Theme& theme,
    float scale)
{
    if (!bars || sourceBarCount == 0 || displayBars <= 0)
        return;

    const float totalW = max.x - min.x;
    const float totalH = max.y - min.y;
    if (totalW <= 8.0f || totalH <= 8.0f)
        return;

    const float barGap = std::max(2.0f, 2.5f * scale);
    const float barW = (totalW - barGap * static_cast<float>(displayBars - 1)) / static_cast<float>(displayBars);
    if (barW < 2.0f)
        return;

    const int rows = std::clamp(static_cast<int>(totalH / std::max(3.5f, 4.2f * scale)), 6, 16);
    const float rowGap = std::max(1.0f, 1.4f * scale);
    const float rowH = (totalH - rowGap * static_cast<float>(rows - 1)) / static_cast<float>(rows);

    for (int i = 0; i < displayBars; ++i)
    {
        const std::size_t srcIdx = std::min(
            sourceBarCount - 1,
            static_cast<std::size_t>((static_cast<double>(i) * static_cast<double>(sourceBarCount)) / static_cast<double>(displayBars)));
        const float lvl = std::clamp(bars[srcIdx], 0.0f, 1.0f);
        const float pk = barPeaks ? std::clamp(barPeaks[srcIdx], 0.0f, 1.0f) : 0.0f;

        const float x0 = min.x + static_cast<float>(i) * (barW + barGap);
        const float x1 = x0 + barW;

        const int litRows = static_cast<int>(std::round(lvl * static_cast<float>(rows)));
        const int peakRow = static_cast<int>(std::round(pk * static_cast<float>(rows - 1)));

        for (int r = 0; r < rows; ++r)
        {
            const float y1 = max.y - static_cast<float>(r) * (rowH + rowGap);
            const float y0 = y1 - rowH;
            const float norm = static_cast<float>(r) / static_cast<float>(std::max(1, rows - 1));

            const bool isLit = r < litRows;
            const bool isPeak = showPeakHold && pk > 0.03f && r == peakRow;

            ImU32 col = theme.vuOff.ToImU32(0.55f);
            if (isPeak)
                col = theme.textHighlight.ToImU32(1.0f);
            else if (isLit)
                col = theme.VuColor(norm).ToImU32(1.0f);

            draw->AddRectFilled({ x0, y0 }, { x1, y1 }, col, 0.8f);
        }
    }
}

void DrawSmoothTriangle(
    ImDrawList* draw,
    ImVec2 center,
    float radius,
    bool pointRight,
    ImU32 col)
{
    const float cx = std::round(center.x);
    const float cy = std::round(center.y);
    const float r = std::max(2.5f, radius);

    // Clockwise vertices in Y-down screen coordinates
    ImVec2 v[3];
    if (pointRight)
    {
        v[0] = { cx - r * 0.62f, cy - r * 0.96f };
        v[1] = { cx + r * 0.98f, cy };
        v[2] = { cx - r * 0.62f, cy + r * 0.96f };
    }
    else
    {
        v[0] = { cx + r * 0.62f, cy - r * 0.96f };
        v[1] = { cx + r * 0.62f, cy + r * 0.96f };
        v[2] = { cx - r * 0.98f, cy };
    }

    // Slightly fillet all 3 corners into a 9-point convex polygon so ImGui's AA fringe
    // never pinches or stair-steps at small radii on 1080p TVs.
    const float bevel = std::clamp(r * 0.22f, 0.85f, 2.4f);
    ImVec2 poly[9];
    int out = 0;
    for (int i = 0; i < 3; ++i)
    {
        const ImVec2 prev = v[(i + 2) % 3];
        const ImVec2 curr = v[i];
        const ImVec2 next = v[(i + 1) % 3];

        const float dx1 = prev.x - curr.x;
        const float dy1 = prev.y - curr.y;
        const float len1 = std::max(0.001f, std::hypot(dx1, dy1));

        const float dx2 = next.x - curr.x;
        const float dy2 = next.y - curr.y;
        const float len2 = std::max(0.001f, std::hypot(dx2, dy2));

        const float b = std::min(bevel, std::min(len1, len2) * 0.36f);
        const ImVec2 a{ curr.x + (dx1 / len1) * b, curr.y + (dy1 / len1) * b };
        const ImVec2 c{ curr.x + (dx2 / len2) * b, curr.y + (dy2 / len2) * b };
        const ImVec2 mid{
            0.25f * a.x + 0.50f * curr.x + 0.25f * c.x,
            0.25f * a.y + 0.50f * curr.y + 0.25f * c.y
        };
        poly[out++] = a;
        poly[out++] = mid;
        poly[out++] = c;
    }

    draw->AddConvexPolyFilled(poly, out, col);
}

void DrawSpeakerIcon(
    ImDrawList* draw,
    ImVec2 center,
    float size,
    bool muted,
    float vol01,
    ImU32 fgCol,
    ImU32 muteCol)
{
    const float cx = std::round(center.x);
    const float cy = std::round(center.y);
    const float h = std::max(8.0f, size);
    const ImU32 col = muted ? muteCol : fgCol;

    // Speaker body + cone
    const float x0 = cx - h * 0.48f;
    const float xBody = cx - h * 0.16f;
    const float xCone = cx + h * 0.16f;
    const float bodyHalf = h * 0.20f;
    const float coneHalf = h * 0.44f;

    draw->AddRectFilled({ x0, cy - bodyHalf }, { xBody, cy + bodyHalf }, col, 1.0f);
    const ImVec2 cone[4] = {
        { xBody - 0.5f, cy - bodyHalf },
        { xCone,        cy - coneHalf },
        { xCone,        cy + coneHalf },
        { xBody - 0.5f, cy + bodyHalf },
    };
    draw->AddConvexPolyFilled(cone, 4, col);

    if (muted || vol01 <= 0.005f)
    {
        const float sx0 = xCone + h * 0.12f;
        const float sx1 = cx + h * 0.52f;
        const float sy = h * 0.24f;
        draw->AddLine({ sx0, cy - sy }, { sx1, cy + sy }, muteCol, std::max(1.4f, h * 0.11f));
        draw->AddLine({ sx0, cy + sy }, { sx1, cy - sy }, muteCol, std::max(1.4f, h * 0.11f));
    }
    else
    {
        const float waveThick = std::max(1.3f, h * 0.10f);
        draw->PathArcTo({ xCone, cy }, h * 0.26f, -0.68f, 0.68f, 8);
        draw->PathStroke(col, 0, waveThick);
        if (vol01 > 0.48f)
        {
            draw->PathArcTo({ xCone, cy }, h * 0.44f, -0.72f, 0.72f, 10);
            draw->PathStroke(col, 0, waveThick);
        }
    }
}

bool TransportButton(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    TransportIcon icon,
    bool active,
    const Theme& theme,
    float scale,
    float pressDepth)
{
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    const float depth = std::clamp(held ? 1.0f : pressDepth, 0.0f, 1.0f);
    const bool sunken = depth > 0.15f;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max{ pos.x + size.x, pos.y + size.y };

    // Dark mechanical socket well underneath the physical keycap
    draw->AddRectFilled(pos, max, theme.bevelLo.Scale(0.65f).ToImU32(1.0f), 2.0f * scale);

    // Physical keycap shifts down-right as it depresses
    const float shift = depth * 2.0f * scale;
    const ImVec2 kMin{ pos.x + shift, pos.y + shift };
    const ImVec2 kMax{ max.x - (1.0f - depth) * 1.0f * scale, max.y - (1.0f - depth) * 1.0f * scale };

    const Rgb baseTop = sunken
        ? theme.chassisAlt.Scale(0.84f)
        : (hovered ? theme.selBg.Scale(1.15f) : theme.btnBg.Scale(1.18f));
    const Rgb baseBot = sunken
        ? theme.btnBg.Scale(0.92f)
        : (hovered ? theme.selBg.Scale(0.92f) : theme.btnBg.Scale(0.82f));

    draw->AddRectFilledMultiColor(
        kMin, kMax,
        baseTop.ToImU32(1.0f), baseTop.ToImU32(1.0f),
        baseBot.ToImU32(1.0f), baseBot.ToImU32(1.0f));

    // Tactile glow flash inside the keycap when triggered from gamepad
    if (depth > 0.05f)
    {
        draw->AddRectFilled(kMin, kMax, theme.lcdAccent.ToImU32(depth * 0.24f), 1.5f * scale);
    }

    // Crisp Winamp 3D metallic bevel (inverts when pressed!)
    const ImU32 hi = sunken ? theme.bevelLo.ToImU32(1.0f) : theme.bevelHi.ToImU32(0.95f);
    const ImU32 lo = sunken ? theme.bevelHi.ToImU32(0.70f) : theme.bevelLo.ToImU32(1.0f);
    const float bw = std::max(1.2f, 1.6f * scale);
    draw->AddLine({ kMin.x, kMin.y }, { kMax.x, kMin.y }, hi, bw);
    draw->AddLine({ kMin.x, kMin.y }, { kMin.x, kMax.y }, hi, bw);
    draw->AddLine({ kMin.x, kMax.y }, { kMax.x, kMax.y }, lo, bw);
    draw->AddLine({ kMax.x, kMin.y }, { kMax.x, kMax.y }, lo, bw);

    if (depth > 0.12f)
    {
        draw->AddRect(pos, max, theme.lcdFg.ToImU32(depth * 0.85f), 2.0f * scale, 0, 1.4f * scale);
    }

    // Top status LED bar (classic Winamp active indicator)
    const float ledH = std::max(2.0f, 2.6f * scale);
    if (active || depth > 0.15f)
    {
        const ImU32 ledCol = depth > 0.15f ? theme.textHighlight.ToImU32(1.0f) : theme.lcdFg.ToImU32(1.0f);
        draw->AddRectFilled(
            { kMin.x + 4.0f * scale, kMin.y + 2.5f * scale },
            { kMax.x - 4.0f * scale, kMin.y + 2.5f * scale + ledH },
            ledCol,
            1.0f);
    }

    const ImVec2 c{
        (kMin.x + kMax.x) * 0.5f,
        (kMin.y + kMax.y) * 0.5f + (active ? 1.5f * scale : 0.5f * scale)
    };
    const float r = std::min(size.x, size.y) * 0.25f;
    const ImU32 fg = (depth > 0.20f)
        ? theme.textHighlight.ToImU32(1.0f)
        : (active ? theme.lcdFg.ToImU32(1.0f) : theme.btnFg.ToImU32(1.0f));
    const ImU32 shadow = theme.bevelLo.ToImU32(0.85f);

    const auto drawGlyph = [&](ImVec2 o, ImU32 col) {
        switch (icon)
        {
        case TransportIcon::Play:
            DrawSmoothTriangle(draw, o, r, true, col);
            break;
        case TransportIcon::Pause:
            draw->AddRectFilled({ o.x - r * 0.72f, o.y - r * 0.95f }, { o.x - r * 0.18f, o.y + r * 0.95f }, col, 1.0f);
            draw->AddRectFilled({ o.x + r * 0.18f, o.y - r * 0.95f }, { o.x + r * 0.72f, o.y + r * 0.95f }, col, 1.0f);
            break;
        case TransportIcon::Stop:
            draw->AddRectFilled({ o.x - r * 0.78f, o.y - r * 0.78f }, { o.x + r * 0.78f, o.y + r * 0.78f }, col, 1.2f);
            break;
        case TransportIcon::Rewind:
            DrawSmoothTriangle(draw, { o.x - r * 0.42f, o.y }, r * 0.76f, false, col);
            DrawSmoothTriangle(draw, { o.x + r * 0.42f, o.y }, r * 0.76f, false, col);
            break;
        case TransportIcon::FastForward:
            DrawSmoothTriangle(draw, { o.x - r * 0.42f, o.y }, r * 0.76f, true, col);
            DrawSmoothTriangle(draw, { o.x + r * 0.42f, o.y }, r * 0.76f, true, col);
            break;
        case TransportIcon::Prev:
            draw->AddRectFilled({ o.x - r * 0.95f, o.y - r * 0.88f }, { o.x - r * 0.62f, o.y + r * 0.88f }, col, 0.8f);
            DrawSmoothTriangle(draw, { o.x - r * 0.18f, o.y }, r * 0.72f, false, col);
            DrawSmoothTriangle(draw, { o.x + r * 0.56f, o.y }, r * 0.72f, false, col);
            break;
        case TransportIcon::Next:
            DrawSmoothTriangle(draw, { o.x - r * 0.56f, o.y }, r * 0.72f, true, col);
            DrawSmoothTriangle(draw, { o.x + r * 0.18f, o.y }, r * 0.72f, true, col);
            draw->AddRectFilled({ o.x + r * 0.62f, o.y - r * 0.88f }, { o.x + r * 0.95f, o.y + r * 0.88f }, col, 0.8f);
            break;
        case TransportIcon::Eject:
            draw->AddTriangleFilled({ o.x, o.y - r * 0.92f }, { o.x - r * 0.92f, o.y + r * 0.25f }, { o.x + r * 0.92f, o.y + r * 0.25f }, col);
            draw->AddRectFilled({ o.x - r * 0.92f, o.y + r * 0.52f }, { o.x + r * 0.92f, o.y + r * 0.92f }, col);
            break;
        }
    };

    // Etched 1px drop shadow under glyph for authentic Winamp molded metal look
    drawGlyph({ c.x + 1.0f, c.y + 1.0f }, shadow);
    drawGlyph(c, fg);

    return clicked;
}

bool LedToggleButton(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    const char* label,
    bool active,
    const Theme& theme,
    float scale,
    float pressDepth)
{
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();

    const float depth = std::clamp(held ? 1.0f : pressDepth, 0.0f, 1.0f);
    const bool sunken = depth > 0.15f;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max{ pos.x + size.x, pos.y + size.y };

    // Socket well
    draw->AddRectFilled(pos, max, theme.bevelLo.Scale(0.65f).ToImU32(1.0f), 2.0f * scale);

    const float shift = depth * 1.8f * scale;
    const ImVec2 kMin{ pos.x + shift, pos.y + shift };
    const ImVec2 kMax{ max.x - (1.0f - depth) * 0.8f * scale, max.y - (1.0f - depth) * 0.8f * scale };

    const Rgb bgTop = sunken ? theme.chassisAlt.Scale(0.86f) : (hovered ? theme.selBg.Scale(1.12f) : theme.btnBg.Scale(1.14f));
    const Rgb bgBot = sunken ? theme.btnBg.Scale(0.92f) : (hovered ? theme.selBg.Scale(0.90f) : theme.btnBg.Scale(0.84f));
    draw->AddRectFilledMultiColor(kMin, kMax, bgTop.ToImU32(1.0f), bgTop.ToImU32(1.0f), bgBot.ToImU32(1.0f), bgBot.ToImU32(1.0f));
    if (depth > 0.05f)
        draw->AddRectFilled(kMin, kMax, theme.lcdAccent.ToImU32(depth * 0.22f), 1.5f * scale);

    const ImU32 hi = sunken ? theme.bevelLo.ToImU32(1.0f) : theme.bevelHi.ToImU32(0.9f);
    const ImU32 lo = sunken ? theme.bevelHi.ToImU32(0.7f) : theme.bevelLo.ToImU32(1.0f);
    draw->AddLine({ kMin.x, kMin.y }, { kMax.x, kMin.y }, hi, 1.2f);
    draw->AddLine({ kMin.x, kMin.y }, { kMin.x, kMax.y }, hi, 1.2f);
    draw->AddLine({ kMin.x, kMax.y }, { kMax.x, kMax.y }, lo, 1.2f);
    draw->AddLine({ kMax.x, kMin.y }, { kMax.x, kMax.y }, lo, 1.2f);

    if (depth > 0.12f)
        draw->AddRect(pos, max, theme.lcdAccent.ToImU32(depth * 0.85f), 2.0f * scale, 0, 1.2f * scale);

    // Top LED bar (signature look from winamp-skin/preview.png!)
    const ImU32 ledCol = depth > 0.15f
        ? theme.textHighlight.ToImU32(1.0f)
        : (active ? theme.lcdAccent.ToImU32(1.0f) : theme.vuOff.ToImU32(1.0f));
    draw->AddRectFilled(
        { kMin.x + 4.0f * scale, kMin.y + 2.5f * scale },
        { kMax.x - 4.0f * scale, kMin.y + 5.0f * scale },
        ledCol);

    const ImVec2 ts = ImGui::CalcTextSize(label);
    draw->AddText(
        { kMin.x + (kMax.x - kMin.x - ts.x) * 0.5f, kMin.y + (kMax.y - kMin.y - ts.y) * 0.5f + 2.0f * scale },
        (depth > 0.2f) ? theme.textHighlight.ToImU32(1.0f) : (active ? theme.lcdFg.ToImU32(1.0f) : theme.btnFg.ToImU32(0.85f)),
        label);

    return clicked;
}

void DrawLedStatusPill(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const char* label,
    bool active,
    const Theme& theme,
    float scale)
{
    draw->AddRectFilled(min, max, theme.lcdBg.ToImU32(active ? 0.92f : 0.65f), 3.0f * scale);
    draw->AddRect(
        min,
        max,
        active ? theme.lcdAccent.ToImU32(0.60f) : theme.bevelLo.ToImU32(0.85f),
        3.0f * scale,
        0,
        1.0f);

    const float h = max.y - min.y;
    const float cy = (min.y + max.y) * 0.5f;
    const float dotR = std::max(2.5f, 3.0f * scale);
    const ImVec2 dotC{ min.x + 9.0f * scale, cy };
    if (active)
    {
        draw->AddCircleFilled(dotC, dotR * 1.65f, theme.lcdFg.ToImU32(0.24f), 12);
        draw->AddCircleFilled(dotC, dotR, theme.lcdFg.ToImU32(1.0f), 12);
    }
    else
    {
        draw->AddCircleFilled(dotC, dotR * 0.9f, theme.vuOff.ToImU32(0.95f), 12);
    }

    const ImVec2 ts = ImGui::CalcTextSize(label);
    const float textAreaX = min.x + 16.0f * scale;
    const float textAreaW = std::max(1.0f, (max.x - 4.0f * scale) - textAreaX);
    draw->AddText(
        { std::round(textAreaX + (textAreaW - ts.x) * 0.5f), std::round(min.y + (h - ts.y) * 0.5f) },
        active ? theme.lcdFg.ToImU32(0.98f) : theme.textMuted.ToImU32(0.55f),
        label);
}

bool HorizontalRackSlider(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    float value01,
    float* outValue01,
    bool ledFill,
    bool centeredThumb,
    const Theme& theme,
    float scale,
    bool showThumb)
{
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton(id, size);
    bool changed = false;
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(0))
    {
        const float rel = (ImGui::GetIO().MousePos.x - pos.x) / std::max(1.0f, size.x);
        const float clamped = std::clamp(rel, 0.0f, 1.0f);
        if (outValue01 && std::abs(clamped - value01) > 1e-4f)
        {
            *outValue01 = clamped;
            changed = true;
        }
        value01 = clamped;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max{ pos.x + size.x, pos.y + size.y };
    const float cy = (pos.y + max.y) * 0.5f;
    const float halfH = showThumb ? (4.5f * scale) : std::max(5.5f, size.y * 0.34f);

    // Recessed slot
    const ImVec2 slotMin{ pos.x, cy - halfH };
    const ImVec2 slotMax{ max.x, cy + halfH };
    DrawSunkenLcd(draw, slotMin, slotMax, theme, false, scale);

    if (ledFill)
    {
        const int segs = std::max(14, static_cast<int>(size.x / (7.5f * scale)));
        DrawLedVuBar(draw, { slotMin.x + 2.0f, slotMin.y + 2.0f }, { slotMax.x - 2.0f, slotMax.y - 2.0f },
            value01, 0.0f, false, segs, theme);
    }
    else if (centeredThumb)
    {
        const float midX = (pos.x + max.x) * 0.5f;
        const float curX = pos.x + value01 * size.x;
        draw->AddRectFilled(
            { std::min(midX, curX), slotMin.y + 2.0f },
            { std::max(midX, curX), slotMax.y - 2.0f },
            theme.lcdAccent.ToImU32(0.85f));
        draw->AddLine({ midX, pos.y + 2.0f }, { midX, max.y - 2.0f }, theme.bevelHi.ToImU32(0.8f), 1.5f);
    }
    else
    {
        const float fillEnd = std::clamp(pos.x + value01 * size.x, slotMin.x + 2.0f, slotMax.x - 2.0f);
        if (fillEnd > slotMin.x + 2.5f)
        {
            draw->AddRectFilledMultiColor(
                { slotMin.x + 2.0f, slotMin.y + 2.0f },
                { fillEnd, slotMax.y - 2.0f },
                theme.lcdFg.ToImU32(0.88f),
                theme.lcdAccent.ToImU32(1.0f),
                theme.lcdAccent.ToImU32(0.95f),
                theme.lcdFg.ToImU32(0.75f));
            // Crisp glowing playhead tip (pure visual indicator, no draggable thumb!)
            draw->AddRectFilled(
                { std::max(slotMin.x + 2.0f, fillEnd - 2.5f * scale), slotMin.y + 1.5f },
                { fillEnd, slotMax.y - 1.5f },
                theme.textHighlight.ToImU32(0.95f));
        }
    }

    if (showThumb)
    {
        const float thumbW = std::max(14.0f, 18.0f * scale);
        const float thumbX = std::clamp(pos.x + value01 * size.x - thumbW * 0.5f, pos.x, max.x - thumbW);
        const ImVec2 tMin{ thumbX, pos.y + 1.0f };
        const ImVec2 tMax{ thumbX + thumbW, max.y - 1.0f };
        draw->AddRectFilled(tMin, tMax, theme.btnBg.ToImU32(1.0f), 2.0f * scale);
        draw->AddRect(tMin, tMax, theme.bevelHi.ToImU32(0.95f), 2.0f * scale, 0, 1.0f);
        draw->AddRectFilled(
            { tMin.x + 4.0f * scale, cy - 2.5f * scale },
            { tMax.x - 4.0f * scale, cy + 2.5f * scale },
            theme.lcdAccent.ToImU32(1.0f),
            1.0f);
    }

    return changed;
}

bool VerticalEqFader(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    float valueDb,
    float* outValueDb,
    bool selected,
    bool eqEnabled,
    const char* label,
    const Theme& theme,
    float scale)
{
    const float labelH = 20.0f * scale;
    const float valH = 18.0f * scale;
    const ImVec2 trackMin{ pos.x, pos.y + valH };
    const ImVec2 trackMax{ pos.x + size.x, pos.y + size.y - labelH };
    const float trackH = std::max(24.0f, trackMax.y - trackMin.y);

    ImGui::SetCursorScreenPos(trackMin);
    ImGui::InvisibleButton(id, { size.x, trackH });
    bool changed = false;
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(0))
    {
        const float rel = 1.0f - std::clamp((ImGui::GetIO().MousePos.y - trackMin.y) / trackH, 0.0f, 1.0f);
        const float db = std::round((rel * 24.0f - 12.0f) * 2.0f) * 0.5f;
        if (outValueDb && std::abs(db - valueDb) > 0.01f)
        {
            *outValueDb = std::clamp(db, -12.0f, 12.0f);
            changed = true;
        }
        valueDb = std::clamp(db, -12.0f, 12.0f);
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cx = (pos.x + pos.x + size.x) * 0.5f;
    const float slotW = std::max(8.0f, 10.0f * scale);

    if (selected)
    {
        draw->AddRect(
            { pos.x - 1.0f, pos.y },
            { pos.x + size.x + 1.0f, pos.y + size.y },
            theme.lcdAccent.ToImU32(0.9f),
            2.0f * scale,
            0,
            1.5f);
    }

    // Recessed slot
    const ImVec2 sMin{ cx - slotW * 0.5f, trackMin.y + 4.0f };
    const ImVec2 sMax{ cx + slotW * 0.5f, trackMax.y - 4.0f };
    DrawSunkenLcd(draw, sMin, sMax, theme, false, scale);

    const float norm = std::clamp((valueDb + 12.0f) / 24.0f, 0.0f, 1.0f);
    const float midY = (sMin.y + sMax.y) * 0.5f;
    const float curY = sMax.y - norm * (sMax.y - sMin.y);

    // 0 dB center hairline
    draw->AddLine({ sMin.x - 4.0f * scale, midY }, { sMax.x + 4.0f * scale, midY }, theme.textMuted.ToImU32(0.55f), 1.0f);

    // Glowing cyan/emerald fill anchored at 0 dB (winamp-skin/preview.png look!)
    const ImU32 fillCol = eqEnabled
        ? (valueDb >= 0.0f ? theme.lcdAccent.ToImU32(0.92f) : theme.vuLow.ToImU32(0.85f))
        : theme.textMuted.ToImU32(0.35f);
    draw->AddRectFilled(
        { sMin.x + 2.0f, std::min(midY, curY) },
        { sMax.x - 2.0f, std::max(midY, curY) },
        fillCol);

    // Metallic fader cap with center notch
    const float capW = std::min(size.x - 4.0f, 22.0f * scale);
    const float capH = std::max(10.0f, 14.0f * scale);
    const ImVec2 cMin{ cx - capW * 0.5f, std::clamp(curY - capH * 0.5f, sMin.y, sMax.y - capH) };
    const ImVec2 cMax{ cx + capW * 0.5f, cMin.y + capH };
    draw->AddRectFilled(cMin, cMax, theme.btnBg.ToImU32(1.0f), 1.5f * scale);
    draw->AddRect(cMin, cMax, selected ? theme.lcdAccent.ToImU32(1.0f) : theme.bevelHi.ToImU32(0.9f), 1.5f * scale, 0, 1.0f);
    draw->AddLine(
        { cMin.x + 3.0f * scale, (cMin.y + cMax.y) * 0.5f },
        { cMax.x - 3.0f * scale, (cMin.y + cMax.y) * 0.5f },
        eqEnabled ? theme.textHighlight.ToImU32(0.95f) : theme.textMuted.ToImU32(0.6f),
        1.5f);

    // Top numeric dB value
    char valBuf[16]{};
    std::snprintf(valBuf, sizeof(valBuf), "%+.0f", valueDb);
    const ImVec2 vs = ImGui::CalcTextSize(valBuf);
    draw->AddText(
        { cx - vs.x * 0.5f, pos.y + 1.0f },
        selected ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f),
        valBuf);

    // Bottom frequency label
    const ImVec2 ls = ImGui::CalcTextSize(label);
    draw->AddText(
        { cx - ls.x * 0.5f, trackMax.y + 3.0f * scale },
        selected ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.9f),
        label);

    return changed;
}
}
