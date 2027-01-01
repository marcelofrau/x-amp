#include "GamepadGlyphs.h"
#include "WinampWidgets.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

namespace XAmp::UI
{
namespace
{
ImFont* BoldGlyphFont() noexcept
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1])
        return io.Fonts->Fonts[1];
    return ImGui::GetFont();
}

// Draws text centered by the true visual ink bounding box of its glyphs (not full line height with descenders!),
// guaranteeing sub-pixel optical centering inside circular Xbox face buttons and shoulder pills.
void DrawCenteredGlyphLabel(
    ImDrawList* draw,
    ImVec2 center,
    float fontSize,
    ImU32 col,
    const char* text)
{
    ImFont* font = BoldGlyphFont();
    if (!font || !text || !*text || font->FontSize <= 0.0f)
        return;

    const float fontScale = fontSize / font->FontSize;
    float penX = 0.0f;
    float minX = FLT_MAX;
    float maxX = -FLT_MAX;
    float minY = FLT_MAX;
    float maxY = -FLT_MAX;

    for (const char* p = text; *p != '\0'; ++p)
    {
        const ImFontGlyph* g = font->FindGlyph(static_cast<ImWchar>(static_cast<unsigned char>(*p)));
        if (!g)
            continue;
        if (g->Visible)
        {
            minX = std::min(minX, penX + g->X0 * fontScale);
            maxX = std::max(maxX, penX + g->X1 * fontScale);
            minY = std::min(minY, g->Y0 * fontScale);
            maxY = std::max(maxY, g->Y1 * fontScale);
        }
        penX += g->AdvanceX * fontScale;
    }

    if (minX > maxX || minY > maxY)
    {
        const ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
        draw->AddText(font, fontSize, { std::round(center.x - ts.x * 0.5f), std::round(center.y - ts.y * 0.5f) }, col, text);
        return;
    }

    const float drawX = std::round(center.x - (minX + maxX) * 0.5f);
    const float drawY = std::round(center.y - (minY + maxY) * 0.5f);
    draw->AddText(font, fontSize, { drawX, drawY }, col, text);
}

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
    const ImVec2 c{ std::round(pos.x + r), std::round(pos.y + h * 0.5f) };

    // Soft outer shadow + glossy circular button + subtle top specular highlight
    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 145), 24);
    draw->AddCircleFilled(c, r, fillCol, 24);
    draw->AddCircleFilled({ c.x, c.y - r * 0.28f }, r * 0.56f, IM_COL32(255, 255, 255, 36), 18);
    draw->AddCircle(c, r, rimCol, 24, 1.5f);

    const float fontSize = std::max(11.0f, h * 0.62f);
    DrawCenteredGlyphLabel(draw, c, fontSize, textCol, letter);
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
    ImFont* font = BoldGlyphFont();
    const float fontSize = std::max(10.0f, h * 0.52f);
    const ImVec2 ts = font ? font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text) : ImGui::CalcTextSize(text);
    const float w = std::max(h * 1.16f, ts.x + h * 0.50f);
    const float padY = h * 0.08f;
    const ImVec2 min{ std::round(pos.x), std::round(pos.y + padY) };
    const ImVec2 max{ std::round(pos.x + w), std::round(pos.y + h - padY) };
    const float rounding = isTrigger ? (h * 0.34f) : (h * 0.22f);

    draw->AddRectFilled({ min.x, min.y + 1.5f }, { max.x, max.y + 1.5f }, IM_COL32(0, 0, 0, 130), rounding);
    draw->AddRectFilled(min, max, theme.btnBg.ToImU32(1.0f), rounding);
    draw->AddRectFilled(
        { min.x + 1.0f, min.y + 1.0f },
        { max.x - 1.0f, min.y + (max.y - min.y) * 0.42f },
        IM_COL32(255, 255, 255, 22),
        rounding);
    draw->AddRect(min, max, theme.bevelHi.ToImU32(0.95f), rounding, 0, 1.3f);

    const ImVec2 center{ (min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f };
    DrawCenteredGlyphLabel(draw, center, fontSize, theme.textHighlight.ToImU32(1.0f), text);
    return max.x - min.x;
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
    const ImVec2 c{ std::round(pos.x + sz * 0.5f), std::round(pos.y + h * 0.5f) };
    const float arm = sz * 0.46f;
    const float thick = sz * 0.16f;

    const ImU32 baseCol = theme.btnBg.ToImU32(1.0f);
    const ImU32 hiCol = theme.lcdAccent.ToImU32(1.0f);
    const ImU32 rimCol = theme.bevelHi.ToImU32(0.95f);

    draw->AddRectFilled({ c.x - thick, c.y - arm }, { c.x + thick, c.y + arm }, highlightUD ? hiCol : baseCol, 2.0f);
    draw->AddRectFilled({ c.x - arm, c.y - thick }, { c.x + arm, c.y + thick }, highlightLR ? hiCol : baseCol, 2.0f);
    draw->AddRect({ c.x - thick, c.y - arm }, { c.x + thick, c.y + arm }, rimCol, 2.0f, 0, 1.1f);
    draw->AddRect({ c.x - arm, c.y - thick }, { c.x + arm, c.y + thick }, rimCol, 2.0f, 0, 1.1f);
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
    const ImVec2 c{ std::round(pos.x + r), std::round(pos.y + h * 0.5f) };

    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 140), 24);
    draw->AddCircleFilled(c, r, theme.chassisAlt.ToImU32(1.0f), 24);
    draw->AddCircle(c, r, pressedStyle ? theme.lcdAccent.ToImU32(1.0f) : theme.bevelHi.ToImU32(0.95f), 24, 1.5f);
    draw->AddCircle(c, r * 0.72f, theme.bevelHi.ToImU32(0.45f), 18, 1.0f);

    const bool twoChars = (tag && std::strlen(tag) >= 2);
    const float fontSize = std::max(10.0f, h * (twoChars ? 0.48f : 0.56f));
    DrawCenteredGlyphLabel(draw, c, fontSize, theme.textHighlight.ToImU32(1.0f), tag);
    return r * 2.0f;
}

float DrawViewIcon(ImDrawList* draw, ImVec2 pos, float h, const Theme& theme)
{
    const float r = h * 0.46f;
    const ImVec2 c{ std::round(pos.x + r), std::round(pos.y + h * 0.5f) };
    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 140), 24);
    draw->AddCircleFilled(c, r, theme.btnBg.ToImU32(1.0f), 24);
    draw->AddCircle(c, r, theme.bevelHi.ToImU32(0.95f), 24, 1.3f);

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
    const ImVec2 c{ std::round(pos.x + r), std::round(pos.y + h * 0.5f) };
    draw->AddCircleFilled({ c.x, c.y + 1.5f }, r, IM_COL32(0, 0, 0, 140), 24);
    draw->AddCircleFilled(c, r, theme.btnBg.ToImU32(1.0f), 24);
    draw->AddCircle(c, r, theme.bevelHi.ToImU32(0.95f), 24, 1.3f);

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

float DrawLegendActionIcon(
    ImDrawList* draw,
    ImVec2 pos,
    float height,
    LegendActionIcon icon,
    const Theme& theme)
{
    const float cy = pos.y + height * 0.5f;
    const float r = height * 0.34f;
    const ImU32 fg = theme.textPrimary.ToImU32(0.95f);
    const ImU32 accent = theme.lcdFg.ToImU32(0.95f);

    switch (icon)
    {
    case LegendActionIcon::PlayPause:
    {
        // Crisp filleted Play triangle + Pause bars
        const float x0 = pos.x;
        Widgets::DrawSmoothTriangle(draw, { x0 + r * 0.65f, cy }, r * 0.98f, true, accent);
        const float px = x0 + r * 1.95f;
        const float bw = std::max(2.0f, r * 0.42f);
        draw->AddRectFilled({ px, cy - r * 0.92f }, { px + bw, cy + r * 0.92f }, fg, 0.8f);
        draw->AddRectFilled({ px + bw * 1.65f, cy - r * 0.92f }, { px + bw * 2.65f, cy + r * 0.92f }, fg, 0.8f);
        return (px + bw * 2.65f) - x0;
    }
    case LegendActionIcon::Stop:
    {
        const float s = r * 1.55f;
        draw->AddRectFilled({ pos.x, cy - s * 0.5f }, { pos.x + s, cy + s * 0.5f }, fg, 1.2f);
        return s;
    }
    case LegendActionIcon::Prev:
    {
        // |<
        const float bw = std::max(2.0f, r * 0.34f);
        const float tr = r * 0.82f;
        float x = pos.x;
        draw->AddRectFilled({ x, cy - r * 0.88f }, { x + bw, cy + r * 0.88f }, fg, 0.8f);
        x += bw + tr * 0.98f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, false, fg);
        return (x + tr * 0.85f) - pos.x;
    }
    case LegendActionIcon::Next:
    {
        // >|
        const float bw = std::max(2.0f, r * 0.34f);
        const float tr = r * 0.82f;
        float x = pos.x + tr * 0.85f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, true, fg);
        x += tr * 0.98f;
        draw->AddRectFilled({ x, cy - r * 0.88f }, { x + bw, cy + r * 0.88f }, fg, 0.8f);
        return (x + bw) - pos.x;
    }
    case LegendActionIcon::PrevNext:
    {
        // |<<  >>|
        const float bw = std::max(2.0f, r * 0.34f);
        const float tr = r * 0.78f;
        float x = pos.x;
        draw->AddRectFilled({ x, cy - r * 0.88f }, { x + bw, cy + r * 0.88f }, fg, 0.8f);
        x += bw + tr * 0.95f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, false, fg);
        x += tr * 1.95f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, true, fg);
        x += tr * 0.98f;
        draw->AddRectFilled({ x, cy - r * 0.88f }, { x + bw, cy + r * 0.88f }, fg, 0.8f);
        return (x + bw) - pos.x;
    }
    case LegendActionIcon::RewFF:
    {
        // <<  >>
        const float tr = r * 0.72f;
        float x = pos.x + tr * 0.85f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, false, fg);
        x += tr * 1.25f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, false, fg);
        x += tr * 2.05f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, true, fg);
        x += tr * 1.25f;
        Widgets::DrawSmoothTriangle(draw, { x, cy }, tr, true, fg);
        return (x + tr * 0.95f) - pos.x;
    }
    case LegendActionIcon::Visualizer:
    {
        // 4 crisp vertical spectrum bars
        const float bw = std::max(2.2f, r * 0.42f);
        const float gap = std::max(1.8f, r * 0.28f);
        constexpr float kHeights[4] = { 0.55f, 1.0f, 0.72f, 0.42f };
        const float base = cy + r;
        float x = pos.x;
        for (int i = 0; i < 4; ++i)
        {
            const float bh = r * 2.0f * kHeights[i];
            draw->AddRectFilled({ x, base - bh }, { x + bw, base }, i == 1 ? accent : fg, 0.8f);
            x += bw + gap;
        }
        return (x - gap) - pos.x;
    }
    case LegendActionIcon::Fullscreen:
    {
        // 4 crisp expand corners
        const float w = r * 2.3f;
        const float h = r * 1.75f;
        const float x0 = pos.x;
        const float y0 = cy - h * 0.5f;
        const float x1 = x0 + w;
        const float y1 = y0 + h;
        const float c = r * 0.65f;
        const float t = std::max(1.6f, height * 0.08f);
        draw->AddLine({ x0, y0 }, { x0 + c, y0 }, fg, t);
        draw->AddLine({ x0, y0 }, { x0, y0 + c }, fg, t);
        draw->AddLine({ x1 - c, y0 }, { x1, y0 }, fg, t);
        draw->AddLine({ x1, y0 }, { x1, y0 + c }, fg, t);
        draw->AddLine({ x0, y1 }, { x0 + c, y1 }, fg, t);
        draw->AddLine({ x0, y1 - c }, { x0, y1 }, fg, t);
        draw->AddLine({ x1 - c, y1 }, { x1, y1 }, fg, t);
        draw->AddLine({ x1, y1 - c }, { x1, y1 }, fg, t);
        return w;
    }
    case LegendActionIcon::None:
        break;
    }
    return 0.0f;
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
    const float barCenterY = (min.y + max.y) * 0.5f;
    const float glyphH = std::clamp(barH * 0.68f, 20.0f, 32.0f);
    const float glyphY = min.y + (barH - glyphH) * 0.5f;
    const float textY = std::round(barCenterY - ImGui::GetTextLineHeight() * 0.5f);

    float rightLimit = max.x - 16.0f * scale;
    if (rightBadge && *rightBadge)
    {
        ImFont* boldFont = BoldGlyphFont();
        const float badgeFontSize = ImGui::GetFontSize() * 0.92f;
        const ImVec2 bTs = boldFont ? boldFont->CalcTextSizeA(badgeFontSize, FLT_MAX, 0.0f, rightBadge) : ImGui::CalcTextSize(rightBadge);
        const float pillW = bTs.x + 22.0f * scale;
        const float pillH = barH * 0.64f;
        const ImVec2 pMin{ std::round(max.x - 16.0f * scale - pillW), std::round(barCenterY - pillH * 0.5f) };
        const ImVec2 pMax{ std::round(pMin.x + pillW), std::round(pMin.y + pillH) };
        draw->AddRectFilled(pMin, pMax, theme.lcdBg.ToImU32(0.92f), 4.0f * scale);
        draw->AddRect(pMin, pMax, theme.lcdAccent.ToImU32(0.75f), 4.0f * scale, 0, 1.2f);
        DrawCenteredGlyphLabel(draw, { (pMin.x + pMax.x) * 0.5f, (pMin.y + pMax.y) * 0.5f }, badgeFontSize, theme.lcdAccent.ToImU32(1.0f), rightBadge);
        rightLimit = pMin.x - 16.0f * scale;
    }

    float x = min.x + 18.0f * scale;
    for (const LegendHint& hint : hints)
    {
        const bool hasLabel = (hint.label != nullptr && *hint.label != '\0');
        const ImVec2 ts = hasLabel ? ImGui::CalcTextSize(hint.label) : ImVec2{ 0.0f, 0.0f };
        const float iconEst = (hint.icon != LegendActionIcon::None) ? (glyphH * 1.5f) : 0.0f;
        const float estW = glyphH * 1.4f + iconEst + ts.x + 22.0f * scale;
        if (x + estW > rightLimit)
            break;

        const float gw = DrawXboxGlyph(draw, { x, glyphY }, glyphH, hint.glyph, theme);
        x += gw + 7.0f * scale;
        if (hint.icon != LegendActionIcon::None)
        {
            const float iw = DrawLegendActionIcon(draw, { x, glyphY }, glyphH, hint.icon, theme);
            x += iw + (hasLabel ? 6.0f * scale : 0.0f);
        }
        if (hasLabel)
        {
            draw->AddText({ std::round(x), textY }, theme.textPrimary.ToImU32(0.95f), hint.label);
            x += ts.x;
        }
        x += 20.0f * scale;
    }
}
}
