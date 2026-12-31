#pragma once

#include "Core/GamepadLogic.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace XAmp::UI
{
struct PlaceholderPalette
{
    const char* name;
    std::array<float, 4> clearColor;
    std::array<float, 4> panelBg;
    std::array<float, 4> accent;
    std::array<float, 4> text;
    std::array<float, 4> mutedText;
    std::array<float, 4> border;
};

struct M0OverlayContext
{
    std::string deviceFamily;
    std::string adapterName;
    std::string featureLevel;
    std::string logPath;
    std::string hotplugToast;
    std::string keyboardSummary;
    std::uint32_t width = 1280;
    std::uint32_t height = 720;
    float dpi = 96.0f;
    float uiScale = 1.0f;
    float fps = 0.0f;
    float frameMs = 0.0f;
    float pointerX = -1.0f;
    float pointerY = -1.0f;
    bool pointerActive = false;
    bool pointerDown = false;
    bool windowFocused = true;
    std::uint32_t suspendCount = 0;
    std::uint32_t resumeCount = 0;
    std::uint32_t hotplugCount = 0;
};

class M0DebugOverlay
{
public:
    M0DebugOverlay();

    void ApplyImGuiStyle(float uiScale) const;
    void CyclePalette();
    void ResetCounters();

    [[nodiscard]] const PlaceholderPalette& ActivePalette() const noexcept;
    void Render(
        const M0OverlayContext& ctx,
        const Core::GamepadFrameState& pad,
        float deltaSeconds);

private:
    static constexpr std::size_t kButtonCount = 16;

    std::size_t m_paletteIndex = 0;
    std::array<std::uint32_t, kButtonCount> m_pressCounts{};
    std::uint32_t m_repeatCount = 0;
    float m_logRefreshTimer = 0.0f;
    std::vector<std::string> m_cachedLogs;
};
}
