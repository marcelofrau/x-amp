#pragma once

#include "Theme.h"

#include <imgui.h>

#include <string_view>

namespace XAmp::UI::Widgets
{
enum class TransportIcon
{
    Prev,
    Rewind,
    Play,
    Pause,
    Stop,
    FastForward,
    Next,
    Eject,
};

void DrawRackChassis(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    bool focused,
    float scale);

void DrawWinampTitleBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const char* title,
    const Theme& theme,
    bool focused,
    float scale);

void DrawSunkenLcd(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    bool drawDotGrid,
    float scale);

void DrawSevenSegTime(
    ImDrawList* draw,
    ImVec2 origin,
    float digitHeight,
    double seconds,
    bool negative,
    const Theme& theme);

void DrawLedVuBar(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    float level,
    float peak,
    bool showPeakHold,
    int segments,
    const Theme& theme);

bool TransportButton(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    TransportIcon icon,
    bool active,
    const Theme& theme,
    float scale,
    float pressDepth = 0.0f);

bool LedToggleButton(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    const char* label,
    bool active,
    const Theme& theme,
    float scale,
    float pressDepth = 0.0f);

bool HorizontalRackSlider(
    const char* id,
    ImVec2 pos,
    ImVec2 size,
    float value01,
    float* outValue01,
    bool ledFill,
    bool centeredThumb,
    const Theme& theme,
    float scale);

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
    float scale);
}
