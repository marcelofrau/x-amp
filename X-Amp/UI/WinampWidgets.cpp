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

    // Crisp 3D outer metallic bevel
    const ImU32 hi = focused ? theme.lcdAccent.ToImU32(0.95f) : theme.bevelHi.ToImU32(0.95f);
    const ImU32 lo = theme.bevelLo.ToImU32(1.0f);
    const float bw = focused ? std::max(2.0f, 2.5f * scale) : std::max(1.5f, 2.0f * scale);

    draw->AddLine({ min.x, min.y }, { max.x, min.y }, hi, bw);
    draw->AddLine({ min.x, min.y }, { min.x, max.y }, hi, bw);
    draw->AddLine({ min.x, max.y }, { max.x, max.y }, lo, bw);
    draw->AddLine({ max.x, min.y }, { max.x, max.y }, lo, bw);

    if (focused)
    {
        draw->AddRect(
            { min.x + 1.0f, min.y + 1.0f },
            { max.x - 1.0f, max.y - 1.0f },
            theme.lcdAccent.ToImU32(0.85f),
            0.0f,
            0,
            std::max(1.5f, 2.0f * scale));
    }

    // Corner rack screws
    const float inset = std::max(6.0f, 8.0f * scale);
    const float r = std::max(2.5f, 3.2f * scale);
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
    draw->AddRectFilled(min, max, theme.titleBg.ToImU32(1.0f));
    draw->AddLine({ min.x, max.y }, { max.x, max.y }, theme.bevelLo.ToImU32(1.0f), 1.0f);

    const float h = max.y - min.y;
    const float cy = (min.y + max.y) * 0.5f;
    const ImVec2 textSize = ImGui::CalcTextSize(title);
    const float plateW = std::min((max.x - min.x) * 0.60f, textSize.x + 44.0f * scale);
    const float plateX0 = (min.x + max.x - plateW) * 0.5f;
    const float plateX1 = plateX0 + plateW;
    const float pad = 16.0f * scale;

    // Classic Winamp horizontal grip stripes left and right
    const ImU32 stripeHi = focused ? theme.lcdAccent.ToImU32(0.85f) : theme.titleStripe.ToImU32(0.95f);
    const ImU32 stripeLo = theme.bevelLo.ToImU32(0.85f);
    const float stripeGap = std::max(3.5f, 4.5f * scale);
    for (int i = -1; i <= 1; ++i)
    {
        const float y = cy + static_cast<float>(i) * stripeGap;
        if (plateX0 - pad > min.x + pad)
        {
            draw->AddLine({ min.x + pad, y }, { plateX0 - 10.0f * scale, y }, stripeHi, 1.5f);
            draw->AddLine({ min.x + pad, y + 1.5f }, { plateX0 - 10.0f * scale, y + 1.5f }, stripeLo, 1.0f);
        }
        if (max.x - pad > plateX1 + pad)
        {
            draw->AddLine({ plateX1 + 10.0f * scale, y }, { max.x - pad, y }, stripeHi, 1.5f);
            draw->AddLine({ plateX1 + 10.0f * scale, y + 1.5f }, { max.x - pad, y + 1.5f }, stripeLo, 1.0f);
        }
    }

    // Sunken obsidian center plate with glowing cyan dots (preview.png signature!)
    const ImVec2 pMin{ plateX0, min.y + 3.0f * scale };
    const ImVec2 pMax{ plateX1, max.y - 3.0f * scale };
    draw->AddRectFilled(pMin, pMax, theme.lcdBg.ToImU32(1.0f), 2.0f * scale);
    draw->AddRect(pMin, pMax, focused ? theme.lcdAccent.ToImU32(0.9f) : theme.bevelHi.ToImU32(0.6f), 2.0f * scale, 0, 1.0f);

    const float dotSz = std::max(3.0f, 4.0f * scale);
    const ImU32 dotCol = focused ? theme.lcdFg.ToImU32(1.0f) : theme.lcdAccent.ToImU32(0.9f);
    draw->AddRectFilled(
        { pMin.x + 8.0f * scale, cy - dotSz * 0.5f },
        { pMin.x + 8.0f * scale + dotSz, cy + dotSz * 0.5f },
        dotCol);
    draw->AddRectFilled(
        { pMax.x - 8.0f * scale - dotSz, cy - dotSz * 0.5f },
        { pMax.x - 8.0f * scale, cy + dotSz * 0.5f },
        dotCol);

    draw->AddText(
        { (pMin.x + pMax.x - textSize.x) * 0.5f, min.y + (h - textSize.y) * 0.5f },
        focused ? theme.lcdFg.ToImU32(1.0f) : theme.titleFg.ToImU32(1.0f),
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
            draw->AddTriangleFilled({ o.x - r * 0.65f, o.y - r }, { o.x - r * 0.65f, o.y + r }, { o.x + r * 0.95f, o.y }, col);
            break;
        case TransportIcon::Pause:
            draw->AddRectFilled({ o.x - r * 0.72f, o.y - r * 0.95f }, { o.x - r * 0.18f, o.y + r * 0.95f }, col);
            draw->AddRectFilled({ o.x + r * 0.18f, o.y - r * 0.95f }, { o.x + r * 0.72f, o.y + r * 0.95f }, col);
            break;
        case TransportIcon::Stop:
            draw->AddRectFilled({ o.x - r * 0.78f, o.y - r * 0.78f }, { o.x + r * 0.78f, o.y + r * 0.78f }, col);
            break;
        case TransportIcon::Rewind:
            draw->AddTriangleFilled({ o.x - r * 0.05f, o.y - r * 0.9f }, { o.x - r * 0.05f, o.y + r * 0.9f }, { o.x - r * 0.95f, o.y }, col);
            draw->AddTriangleFilled({ o.x + r * 0.95f, o.y - r * 0.9f }, { o.x + r * 0.95f, o.y + r * 0.9f }, { o.x + r * 0.05f, o.y }, col);
            break;
        case TransportIcon::FastForward:
            draw->AddTriangleFilled({ o.x - r * 0.95f, o.y - r * 0.9f }, { o.x - r * 0.95f, o.y + r * 0.9f }, { o.x - r * 0.05f, o.y }, col);
            draw->AddTriangleFilled({ o.x + r * 0.05f, o.y - r * 0.9f }, { o.x + r * 0.05f, o.y + r * 0.9f }, { o.x + r * 0.95f, o.y }, col);
            break;
        case TransportIcon::Prev:
            draw->AddRectFilled({ o.x - r * 0.95f, o.y - r * 0.9f }, { o.x - r * 0.62f, o.y + r * 0.9f }, col);
            draw->AddTriangleFilled({ o.x + r * 0.12f, o.y - r * 0.9f }, { o.x + r * 0.12f, o.y + r * 0.9f }, { o.x - r * 0.62f, o.y }, col);
            draw->AddTriangleFilled({ o.x + r * 0.95f, o.y - r * 0.9f }, { o.x + r * 0.95f, o.y + r * 0.9f }, { o.x + r * 0.12f, o.y }, col);
            break;
        case TransportIcon::Next:
            draw->AddTriangleFilled({ o.x - r * 0.95f, o.y - r * 0.9f }, { o.x - r * 0.95f, o.y + r * 0.9f }, { o.x - r * 0.12f, o.y }, col);
            draw->AddTriangleFilled({ o.x - r * 0.12f, o.y - r * 0.9f }, { o.x - r * 0.12f, o.y + r * 0.9f }, { o.x + r * 0.62f, o.y }, col);
            draw->AddRectFilled({ o.x + r * 0.62f, o.y - r * 0.9f }, { o.x + r * 0.95f, o.y + r * 0.9f }, col);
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

bool HorizontalRackSlider(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    float value01,
    float* outValue01,
    bool ledFill,
    bool centeredThumb,
    const Theme& theme,
    float scale)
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

    // Recessed slot
    const ImVec2 slotMin{ pos.x, cy - 4.5f * scale };
    const ImVec2 slotMax{ max.x, cy + 4.5f * scale };
    DrawSunkenLcd(draw, slotMin, slotMax, theme, false, scale);

    if (ledFill)
    {
        const int segs = std::max(12, static_cast<int>(size.x / (8.0f * scale)));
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
        draw->AddRectFilled(
            { slotMin.x + 2.0f, slotMin.y + 2.0f },
            { pos.x + value01 * size.x, slotMax.y - 2.0f },
            theme.lcdAccent.ToImU32(0.75f));
    }

    // Metallic cyan-accent thumb cap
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
