#include "GamepadGlyphs.h"

#include <algorithm>
#include <cmath>

namespace XAmp::UI
{
namespace
{
float DrawFaceButton(
    ImDrawList* draw,
    ImVec2 pos,
    float h,
    const char* letter,
    ImU32 fillCol,
    ImU32 rimCol,
    ImU32 textCol)
{
    const float r = h * 0.46f;
    const ImVec2 c{ pos.x + r, pos.y + h * 0.5f };

    // Soft outer shadow + glossy circular button + top highlight arc
    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 140), 20);
    draw->AddCircleFilled(c, r, fillCol, 20);
    draw->AddCircleFilled({ c.x, c.y - r * 0.28f }, r * 0.58f, IM_COL32(255, 255, 255, 38), 16);
    draw->AddCircle(c, r, rimCol, 20, 1.5f);

    const ImVec2 ts = ImGui::CalcTextSize(letter);
    draw->AddText({ c.x - ts.x * 0.5f, c.y - ts.y * 0.5f - 0.5f }, textCol, letter);
    return r * 2.0f;
}

float DrawShoulderPill(
    ImDrawList* draw,
    ImVec2 pos,
    float h,
    const char* text,
    bool isTrigger,
    const Theme& theme)
{
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const float w = std::max(h * 1.15f, ts.x + h * 0.52f);
    const float padY = h * 0.08f;
    const ImVec2 min{ pos.x, pos.y + padY };
    const ImVec2 max{ pos.x + w, pos.y + h - padY };
    const float rounding = isTrigger ? (h * 0.34f) : (h * 0.22f);

    draw->AddRectFilled({ min.x, min.y + 1.5f }, { max.x, max.y + 1.5f }, IM_COL32(0, 0, 0, 130), rounding);
    draw->AddRectFilled(min, max, theme.btnBg.ToImU32(1.0f), rounding);
    draw->AddRectFilled(
        { min.x + 1.0f, min.y + 1.0f },
        { max.x - 1.0f, min.y + (max.y - min.y) * 0.42f },
        IM_COL32(255, 255, 255, 22),
        rounding);
    draw->AddRect(min, max, theme.bevelHi.ToImU32(0.95f), rounding, 0, 1.3f);

    draw->AddText({ min.x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f }, theme.textHighlight.ToImU32(1.0f), text);
    return w;
}

float DrawDPadIcon(
    ImDrawList* draw,
    ImVec2 pos,
    float h,
    bool highlightUD,
    bool highlightLR,
    const Theme& theme)
{
    const float sz = h * 0.92f;
    const ImVec2 c{ pos.x + sz * 0.5f, pos.y + h * 0.5f };
    const float arm = sz * 0.46f;
    const float thick = sz * 0.16f;

    const ImU32 baseCol = theme.btnBg.ToImU32(1.0f);
    const ImU32 hiCol = theme.lcdAccent.ToImU32(1.0f);
    const ImU32 rimCol = theme.bevelHi.ToImU32(0.95f);

    // Vertical arm
    draw->AddRectFilled({ c.x - thick, c.y - arm }, { c.x + thick, c.y + arm }, highlightUD ? hiCol : baseCol, 2.0f);
    // Horizontal arm
    draw->AddRectFilled({ c.x - arm, c.y - thick }, { c.x + arm, c.y + thick }, highlightLR ? hiCol : baseCol, 2.0f);
    // Outlines
    draw->AddRect({ c.x - thick, c.y - arm }, { c.x + thick, c.y + arm }, rimCol, 2.0f, 0, 1.1f);
    draw->AddRect({ c.x - arm, c.y - thick }, { c.x + arm, c.y + thick }, rimCol, 2.0f, 0, 1.1f);
    // Center dot
    draw->AddCircleFilled(c, thick * 0.55f, theme.lcdBg.ToImU32(1.0f), 10);
    return sz;
}

float DrawStickIcon(
    ImDrawList* draw,
    ImVec2 pos,
    float h,
    const char* tag,
    bool pressedStyle,
    const Theme& theme)
{
    const float r = h * 0.46f;
    const ImVec2 c{ pos.x + r, pos.y + h * 0.5f };

    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 140), 20);
    draw->AddCircleFilled(c, r, theme.chassisAlt.ToImU32(1.0f), 20);
    draw->AddCircle(c, r, pressedStyle ? theme.lcdAccent.ToImU32(1.0f) : theme.bevelHi.ToImU32(0.95f), 20, 1.5f);
    draw->AddCircle(c, r * 0.68f, theme.bevelHi.ToImU32(0.55f), 16, 1.0f);

    const ImVec2 ts = ImGui::CalcTextSize(tag);
    draw->AddText({ c.x - ts.x * 0.5f, c.y - ts.y * 0.5f }, theme.textHighlight.ToImU32(1.0f), tag);
    return r * 2.0f;
}

float DrawViewIcon(ImDrawList* draw, ImVec2 pos, float h, const Theme& theme)
{
    const float r = h * 0.46f;
    const ImVec2 c{ pos.x + r, pos.y + h * 0.5f };
    draw->AddCircleFilled(c, r, theme.btnBg.ToImU32(1.0f), 20);
    draw->AddCircle(c, r, theme.bevelHi.ToImU32(0.95f), 20, 1.3f);

    const float bw = r * 0.62f;
    const float bh = r * 0.52f;
    const ImU32 fg = theme.textHighlight.ToImU32(1.0f);
    draw->AddRect({ c.x - bw * 0.72f, c.y - bh * 0.75f }, { c.x + bw * 0.28f, c.y + bh * 0.25f }, fg, 1.0f, 0, 1.3f);
    draw->AddRectFilled({ c.x - bw * 0.22f, c.y - bh * 0.20f }, { c.x + bw * 0.78f, c.y + bh * 0.80f }, theme.btnBg.ToImU32(1.0f), 1.0f);
    draw->AddRect({ c.x - bw * 0.22f, c.y - bh * 0.20f }, { c.x + bw * 0.78f, c.y + bh * 0.80f }, fg, 1.0f, 0, 1.3f);
    return r * 2.0f;
}

float DrawMenuIcon(ImDrawList* draw, ImVec2 pos, float h, const Theme& theme)
{
    const float r = h * 0.46f;
    const ImVec2 c{ pos.x + r, pos.y + h * 0.5f };
    draw->AddCircleFilled(c, r, theme.btnBg.ToImU32(1.0f), 20);
    draw->AddCircle(c, r, theme.bevelHi.ToImU32(0.95f), 20, 1.3f);

    const float hw = r * 0.48f;
    const float gap = r * 0.30f;
    const ImU32 fg = theme.textHighlight.ToImU32(1.0f);
    for (int i = -1; i <= 1; ++i)
    {
        const float y = c.y + static_cast<float>(i) * gap;
        draw->AddLine({ c.x - hw, y }, { c.x + hw, y }, fg, 1.8f);
    }
    return r * 2.0f;
}
}

float DrawXboxGlyph(
    ImDrawList* draw,
    ImVec2 pos,
    float height,
    XboxGlyph glyph,
    const Theme& theme)
{
    switch (glyph)
    {
    case XboxGlyph::A:
        return DrawFaceButton(draw, pos, height, "A", IM_COL32(28, 168, 76, 255), IM_COL32(130, 255, 168, 255), IM_COL32(255, 255, 255, 255));
    case XboxGlyph::B:
        return DrawFaceButton(draw, pos, height, "B", IM_COL32(210, 48, 58, 255), IM_COL32(255, 148, 154, 255), IM_COL32(255, 255, 255, 255));
    case XboxGlyph::X:
        return DrawFaceButton(draw, pos, height, "X", IM_COL32(36, 118, 228, 255), IM_COL32(142, 198, 255, 255), IM_COL32(255, 255, 255, 255));
    case XboxGlyph::Y:
        return DrawFaceButton(draw, pos, height, "Y", IM_COL32(226, 168, 24, 255), IM_COL32(255, 232, 138, 255), IM_COL32(16, 14, 8, 255));
    case XboxGlyph::LB:
        return DrawShoulderPill(draw, pos, height, "LB", false, theme);
    case XboxGlyph::RB:
        return DrawShoulderPill(draw, pos, height, "RB", false, theme);
    case XboxGlyph::LbRb:
    {
        const float w1 = DrawShoulderPill(draw, pos, height, "LB", false, theme);
        const float gap = height * 0.14f;
        const float w2 = DrawShoulderPill(draw, { pos.x + w1 + gap, pos.y }, height, "RB", false, theme);
        return w1 + gap + w2;
    }
    case XboxGlyph::LT:
        return DrawShoulderPill(draw, pos, height, "LT", true, theme);
    case XboxGlyph::RT:
        return DrawShoulderPill(draw, pos, height, "RT", true, theme);
    case XboxGlyph::LtRt:
    {
        const float w1 = DrawShoulderPill(draw, pos, height, "LT", true, theme);
        const float gap = height * 0.14f;
        const float w2 = DrawShoulderPill(draw, { pos.x + w1 + gap, pos.y }, height, "RT", true, theme);
        return w1 + gap + w2;
    }
    case XboxGlyph::DPad:
        return DrawDPadIcon(draw, pos, height, true, true, theme);
    case XboxGlyph::DPadUD:
        return DrawDPadIcon(draw, pos, height, true, false, theme);
    case XboxGlyph::DPadLR:
        return DrawDPadIcon(draw, pos, height, false, true, theme);
    case XboxGlyph::LeftStick:
        return DrawStickIcon(draw, pos, height, "L", false, theme);
    case XboxGlyph::RightStick:
        return DrawStickIcon(draw, pos, height, "R", false, theme);
    case XboxGlyph::L3:
        return DrawStickIcon(draw, pos, height, "L3", true, theme);
    case XboxGlyph::R3:
        return DrawStickIcon(draw, pos, height, "R3", true, theme);
    case XboxGlyph::View:
        return DrawViewIcon(draw, pos, height, theme);
    case XboxGlyph::Menu:
        return DrawMenuIcon(draw, pos, height, theme);
    }
    return height;
}

void DrawGamepadLegendBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    std::span<const LegendHint> hints,
    const char* rightBadge,
    const Theme& theme,
    float scale)
{
    // Sleek console footer bar with subtle glass gradient and crisp top accent line
    const ImU32 topCol = theme.titleBg.Scale(0.95f).ToImU32(0.96f);
    const ImU32 botCol = theme.bgOuter.ToImU32(0.98f);
    draw->AddRectFilledMultiColor(min, max, topCol, topCol, botCol, botCol);
    draw->AddLine({ min.x, min.y }, { max.x, min.y }, theme.bevelHi.ToImU32(0.75f), 1.5f);
    draw->AddLine({ min.x, min.y + 1.5f }, { max.x, min.y + 1.5f }, theme.lcdAccent.ToImU32(0.28f), 1.0f);

    const float barH = max.y - min.y;
    const float glyphH = std::clamp(barH * 0.68f, 20.0f, 32.0f);
    const float glyphY = min.y + (barH - glyphH) * 0.5f;
    const float textY = min.y + (barH - ImGui::GetTextLineHeight()) * 0.5f;

    float rightLimit = max.x - 16.0f * scale;
    if (rightBadge && *rightBadge)
    {
        const ImVec2 bTs = ImGui::CalcTextSize(rightBadge);
        const float pillW = bTs.x + 22.0f * scale;
        const float pillH = barH * 0.64f;
        const ImVec2 pMin{ max.x - 16.0f * scale - pillW, min.y + (barH - pillH) * 0.5f };
        const ImVec2 pMax{ pMin.x + pillW, pMin.y + pillH };
        draw->AddRectFilled(pMin, pMax, theme.lcdBg.ToImU32(0.92f), 4.0f * scale);
        draw->AddRect(pMin, pMax, theme.lcdAccent.ToImU32(0.75f), 4.0f * scale, 0, 1.2f);
        draw->AddText({ pMin.x + 11.0f * scale, min.y + (barH - bTs.y) * 0.5f }, theme.lcdAccent.ToImU32(1.0f), rightBadge);
        rightLimit = pMin.x - 16.0f * scale;
    }

    float x = min.x + 18.0f * scale;
    for (const LegendHint& hint : hints)
    {
        const ImVec2 ts = ImGui::CalcTextSize(hint.label);
        const float estW = glyphH * 1.4f + ts.x + 24.0f * scale;
        if (x + estW > rightLimit)
            break;

        const float gw = DrawXboxGlyph(draw, { x, glyphY }, glyphH, hint.glyph, theme);
        x += gw + 7.0f * scale;
        draw->AddText({ x, textY }, theme.textPrimary.ToImU32(0.95f), hint.label);
        x += ts.x + 20.0f * scale;
    }
}
}
