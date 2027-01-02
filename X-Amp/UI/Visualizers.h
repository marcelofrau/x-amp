#pragma once

#include "Core/Dsp/Analyzer.h"
#include "Theme.h"
#include "VisualFx.h"

#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

namespace XAmp::UI
{
enum class VisualizerCategory : std::uint8_t
{
    All = 0,
    Favorites = 1,
    XAmp = 2,
    Pulsr = 3,
    Spectrum = 4,
    RetroMeters = 5,
    AmbientFx = 6,
    ThreeDTerrain = 7,
};

inline constexpr std::size_t kVisualizerCategoryCount = 8;

enum class VisualizerMode : std::uint8_t
{
    // --- X-Amp Native (0..3) ---
    WinampFft = 0,
    CrtScope = 1,
    Waterfall = 2,
    AdTracker = 3,

    // --- pulsrweb's looks (4..14 — 11 looks) ---
    PulsrStowage = 4,
    PulsrIndigo = 5,
    PulsrIdkfa = 6,
    PulsrSpaghettify = 7,
    PulsrSpines = 8,
    PulsrClearwater = 9,
    PulsrMotocross = 10,
    PulsrBside = 11,
    PulsrOg = 12,
    PulsrP100 = 13,
    PulsrVapor = 14,

    // --- X-Files Spectrum & Waves (15..19 — 5 visualizers) ---
    XfRadialSpectrum = 15,
    XfInvertedBars = 16,
    XfIsometricEqualizer = 17,
    XfWaveform = 18,
    XfWaveformTunnel = 19,

    // --- X-Files Retro, Classic & Meters (20..23 — 4 visualizers) ---
    XfAnalogVuMeter = 20,
    XfGeiss = 21,
    XfPlasma = 22,
    XfKaleidoscope = 23,

    // --- X-Files Particles, Ambient & Scenes (24..30 — 7 visualizers) ---
    XfNeonHarbor = 24,
    XfFireParticles = 25,
    XfInfernoCore = 26,
    XfNeonGlare = 27,
    XfBokehDusk = 28,
    XfFireflyBokeh = 29,
    XfLightTrails = 30,

    // --- X-Files 3D, Tunnels & Terrains (31..37 — 7 visualizers) ---
    XfThreeDOClassic = 31,
    XfComanche = 32,
    XfTerrainGenerator = 33,
    XfFloatingVoxelIsland = 34,
    XfMirrorTunnel = 35,
    XfRealTunnel = 36,
    XfStarfield = 37,

    // Saved settings hold these numbers, so what is new goes last.
    Emblem = 38,
};

inline constexpr std::size_t kTotalVisualizers = 39;

struct VisualizerMeta
{
    VisualizerMode mode;
    const char* id;
    const char* name;
    const char* shortName;
    const char* source; // "X-Amp", "Pulsr", "X-Files"
    VisualizerCategory category;
    const char* description;
};

[[nodiscard]] std::span<const VisualizerMeta> AllVisualizers() noexcept;
[[nodiscard]] const VisualizerMeta& GetVisualizerMeta(VisualizerMode mode) noexcept;
[[nodiscard]] const char* VisualizerModeShortName(VisualizerMode mode) noexcept;
[[nodiscard]] const char* VisualizerModeName(VisualizerMode mode) noexcept;
[[nodiscard]] const char* VisualizerCategoryName(VisualizerCategory cat) noexcept;
[[nodiscard]] std::optional<VisualizerMode> FindVisualizerById(std::string_view id) noexcept;

[[nodiscard]] constexpr bool IsVisualizerFavorite(std::uint64_t mask, VisualizerMode mode) noexcept
{
    const auto idx = static_cast<std::uint8_t>(mode);
    return idx < 64u && ((mask & (std::uint64_t{ 1 } << idx)) != 0);
}

[[nodiscard]] constexpr std::uint64_t ToggleVisualizerFavorite(std::uint64_t mask, VisualizerMode mode) noexcept
{
    const auto idx = static_cast<std::uint8_t>(mode);
    return idx < 64u ? (mask ^ (std::uint64_t{ 1 } << idx)) : mask;
}

// Draws a visualizer on the GPU by its id and gives the texture to show, or 0 if it has no such form.
using VisualPainter = std::function<std::uintptr_t(std::string_view id, int width, int height, const Core::Dsp::Analyzer& analyzer, float deltaSeconds)>;
void SetVisualPainter(VisualPainter painter);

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
