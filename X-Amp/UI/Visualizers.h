#pragma once

#include "Core/Dsp/Analyzer.h"
#include "Theme.h"
#include "VisualFx.h"

#include <imgui.h>

#include <cstdint>
#include <string_view>

namespace XAmp::UI
{
enum class VisualizerMode : std::uint8_t
{
    WinampFft = 0,
    CrtScope = 1,
    Waterfall = 2,
    AdTracker = 3,
};

[[nodiscard]] const char* VisualizerModeShortName(VisualizerMode mode) noexcept;
[[nodiscard]] const char* VisualizerModeName(VisualizerMode mode) noexcept;

// Full-bleed wallpaper-style visualizer stage (no window frame/bevel).
void RenderVisualizerStage(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    VisualizerMode mode,
    const Core::Dsp::Analyzer& analyzer,
    VisualFxState& fx,
    const Theme& theme,
    bool vuPeakHold,
    std::string_view trackTitle,
    std::string_view trackSubtitle,
    float scale);
}
