#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Core
{
struct SkinRgb
{
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

enum class SkinSheet : std::size_t
{
    Main = 0,
    Titlebar,
    CButtons,
    ShufRep,
    Volume,
    Balance,
    PosBar,
    Numbers,
    PlayPaus,
    MonoSter,
    Text,
    Pledit,
    EqMain,
    Count
};

struct SkinSheetInfo
{
    bool present = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// One cut-out of a skin sheet, isolated in the atlas with its own extruded border so that
// linear filtering can never pick up neighbouring pixels (usually magenta guide lines).
struct SkinSprite
{
    SkinSheet sheet = SkinSheet::Main;
    int sx = 0;
    int sy = 0;
    int sw = 0;
    int sh = 0;
    int visibleW = 0; // Smaller than sw/sh when the skin's sheet is cropped
    int visibleH = 0;
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
};

struct SkinPalette
{
    bool hasVisColor = false;
    // Standard Winamp viscolor.txt (24 entries):
    // 0: background, 1: grid dots, 2..17: spectrum top->bottom, 18..22: oscilloscope, 23: peak dots.
    std::array<SkinRgb, 24> visColors{};

    bool hasPledit = false;
    SkinRgb plNormal{ 0, 255, 0 };
    SkinRgb plCurrent{ 255, 255, 255 };
    SkinRgb plNormalBg{ 0, 0, 0 };
    SkinRgb plSelectedBg{ 0, 0, 198 };

    // Sampled / derived UI chassis colors from main.bmp, titlebar.bmp, cbuttons.bmp.
    SkinRgb bgOuter{ 16, 20, 28 };
    SkinRgb chassisBg{ 34, 40, 54 };
    SkinRgb chassisAlt{ 24, 28, 40 };
    SkinRgb bevelHi{ 92, 102, 124 };
    SkinRgb bevelLo{ 10, 12, 18 };
    SkinRgb titleBg{ 42, 52, 74 };
    SkinRgb titleFg{ 226, 232, 244 };
    SkinRgb lcdBg{ 6, 10, 12 };
    SkinRgb btnBg{ 54, 62, 78 };
    SkinRgb btnFg{ 226, 232, 244 };
    SkinRgb btnActiveBg{ 78, 92, 118 };
    SkinRgb btnActiveFg{ 255, 255, 255 };
    SkinRgb textPrimary{ 226, 232, 244 };
    SkinRgb textMuted{ 146, 158, 180 };
    SkinRgb textHighlight{ 255, 255, 255 };
};

struct WinampSkin
{
    std::string name;
    std::string sourcePath;
    SkinPalette palette{};
    std::array<SkinSheetInfo, static_cast<std::size_t>(SkinSheet::Count)> sheets{};
    bool numbersExtended = false; // true if nums_ex.bmp (12 cells incl. minus), false if numbers.bmp (11 cells)
    std::uint32_t atlasWidth = 0;
    std::uint32_t atlasHeight = 0;
    std::vector<SkinSprite> sprites;
    std::vector<std::uint8_t> atlasRgba;

    [[nodiscard]] bool IsValid() const noexcept
    {
        return atlasWidth > 0 && atlasHeight > 0 &&
            atlasRgba.size() == static_cast<std::size_t>(atlasWidth) * atlasHeight * 4u;
    }

    [[nodiscard]] bool HasSheet(SkinSheet sheet) const noexcept
    {
        const auto idx = static_cast<std::size_t>(sheet);
        return idx < sheets.size() && sheets[idx].present;
    }

    [[nodiscard]] const SkinSheetInfo& Sheet(SkinSheet sheet) const noexcept
    {
        return sheets[static_cast<std::size_t>(sheet)];
    }

    [[nodiscard]] const SkinSprite* FindSprite(SkinSheet sheet, int sx, int sy, int sw, int sh) const noexcept;
};

[[nodiscard]] std::string FormatSkinDisplayName(std::string_view fileName);

// atlasScale: nearest-neighbour pre-upscale (1..3). Under the linear sampler, 1 is plain bilinear and
// 2-3 only blend at source pixel boundaries.
[[nodiscard]] bool LoadWinampSkinFromBytes(
    std::span<const std::uint8_t> wszBytes,
    std::string_view displayName,
    WinampSkin& outSkin,
    std::string* outError = nullptr,
    std::uint32_t atlasScale = 1);
}
