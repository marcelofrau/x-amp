#pragma once

#include "UI/Theme.h"

#include <imgui.h>

#include <span>

namespace XAmp::UI
{
enum class XboxGlyph
{
    A,
    B,
    X,
    Y,
    LB,
    RB,
    LbRb,
    LT,
    RT,
    LtRt,
    DPad,
    DPadUD,
    DPadLR,
    LeftStick,
    RightStick,
    L3,
    R3,
    View,
    Menu,
};

enum class LegendActionIcon
{
    None,
    PlayPause,
    Stop,
    Prev,
    Next,
    PrevNext,
    RewFF,
    Visualizer,
    Fullscreen,
};

struct LegendHint
{
    XboxGlyph glyph;
    const char* label = nullptr;
    LegendActionIcon icon = LegendActionIcon::None;
};

// Draws a single vector Xbox controller button glyph and returns its width.
float DrawXboxGlyph(
    ImDrawList* draw,
    ImVec2 pos,
    float height,
    XboxGlyph glyph,
    const Theme& theme);

// Draws a vector playback/action icon for legend bars and returns its width.
float DrawLegendActionIcon(
    ImDrawList* draw,
    ImVec2 pos,
    float height,
    LegendActionIcon icon,
    const Theme& theme);

// Draws the full bottom console-style gamepad legend bar with vector Xbox glyphs.
void DrawGamepadLegendBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    std::span<const LegendHint> hints,
    const char* rightBadge,
    const Theme& theme,
    float scale);
}
