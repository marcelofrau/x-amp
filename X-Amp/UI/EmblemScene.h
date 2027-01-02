#pragma once

#include "Core/Dsp/Analyzer.h"
#include "UI/Theme.h"
#include "UI/VisualFx.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>

namespace XAmp::UI
{
namespace Emblem
{
// The artwork's own colours: the scene looks the same under every theme.
inline constexpr Rgb kGreen = Rgb::Hex(0x4FE07A);
inline constexpr Rgb kOrange = Rgb::Hex(0xFF8A2E);
inline constexpr Rgb kGold = Rgb::Hex(0xFFD58A);
inline constexpr Rgb kSilver = Rgb::Hex(0xE4E8EA);
inline constexpr Rgb kDim = Rgb::Hex(0x9AA6A8);

inline float Smooth(float low, float high, float x)
{
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
}

struct EmblemLayout
{
    float hubX;    // Middle of the emblem, as a fraction of the width
    float horizon; // The line the meters stand on, as a fraction of the height
    float size;
    float zoom;    // Of the backdrop
};

// Textures of Assets/about; 0 leaves out what needs them.
void SetEmblemPictures(std::uintptr_t backdrop, std::uintptr_t sprites) noexcept;

// The emblem over live meters with spiked balls around it, filling `size` from the window's
// top left corner. It comes in over the first two seconds of `t`.
void RenderEmblemScene(
    ImDrawList* draw,
    ImVec2 size,
    const EmblemLayout& layout,
    const Core::Dsp::Analyzer& sound,
    const VisualFxState& fx,
    float t,
    float scale);

// False if the pictures are not loaded.
bool RenderEmblemWordmark(ImDrawList* draw, ImVec2 centre, float width, float t, float alpha);
}
