#pragma once

#include "Core/Dsp/Analyzer.h"
#include "Theme.h"

#include <imgui.h>

#include <cstdint>

namespace XAmp::UI
{
enum class VisualizerMode : std::uint8_t
{
    WinampFft = 0,
    AdTracker = 1,
    CrtScope = 2,
    Waterfall = 3,
};

[[nodiscard]] const char* VisualizerModeShortName(VisualizerMode mode) noexcept;
[[nodiscard]] const char* VisualizerModeName(VisualizerMode mode) noexcept;

void RenderVisualizer(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    VisualizerMode mode,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    bool vuPeakHold,
    float scale);
}
