#pragma once

#include "Core/WinampSkin.h"

#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace XAmp::UI
{
struct Rgb
{
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    static constexpr Rgb Hex(std::uint32_t value) noexcept
    {
        return {
            static_cast<std::uint8_t>((value >> 16) & 0xFFu),
            static_cast<std::uint8_t>((value >> 8) & 0xFFu),
            static_cast<std::uint8_t>(value & 0xFFu),
        };
    }

    [[nodiscard]] ImVec4 ToImVec4(float alpha = 1.0f) const noexcept
    {
        return {
            static_cast<float>(r) / 255.0f,
            static_cast<float>(g) / 255.0f,
            static_cast<float>(b) / 255.0f,
            alpha,
        };
    }

    [[nodiscard]] ImU32 ToImU32(float alpha = 1.0f) const noexcept
    {
        return ImGui::ColorConvertFloat4ToU32(ToImVec4(alpha));
    }

    [[nodiscard]] static Rgb Lerp(Rgb a, Rgb b, float t) noexcept;
    [[nodiscard]] Rgb Scale(float factor) const noexcept;
};

struct Theme
{
    const char* name;
    const char* shortTag;

    // Chassis / metallic deck surfaces
    Rgb bgOuter;
    Rgb chassisBg;
    Rgb chassisAlt;
    Rgb bevelHi;
    Rgb bevelLo;

    // Title bar & badges
    Rgb titleBg;
    Rgb titleFg;
    Rgb titleStripe;
    Rgb pillPrimaryBg;
    Rgb pillPrimaryFg;
    Rgb pillSecondaryBg;
    Rgb pillSecondaryFg;

    // Sunken LCD / CRT screen
    Rgb lcdBg;
    Rgb lcdGrid;
    Rgb lcdFg;
    Rgb lcdFgDim;
    Rgb lcdAccent;

    // Tactile buttons
    Rgb btnBg;
    Rgb btnFg;
    Rgb btnActiveBg;
    Rgb btnActiveFg;

    // Text
    Rgb textPrimary;
    Rgb textMuted;
    Rgb textHighlight;

    // VU / FFT gradient ramp
    Rgb vuLow;
    Rgb vuMid;
    Rgb vuHigh;
    Rgb vuPeak;
    Rgb vuOff;

    // Oscilloscope / Tracker colors
    Rgb scopeL;
    Rgb scopeR;
    Rgb trackerNote;
    Rgb trackerInst;
    Rgb trackerVol;
    Rgb trackerRowHi;

    // Selection / Playing row in playlist
    Rgb selBg;
    Rgb selFg;
    Rgb playingFg;

    [[nodiscard]] Rgb VuColor(float norm) const noexcept;
};

[[nodiscard]] std::span<const Theme> AllThemes() noexcept;
[[nodiscard]] const Theme& ThemeByIndex(std::size_t idx) noexcept;
[[nodiscard]] Theme ThemeFromWinampSkin(const Core::WinampSkin& skin, const char* namePtr) noexcept;
void ApplyThemeToImGui(const Theme& theme, float uiScale);
}
