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

    // --- X-Files Spectrum & Waves (15..24 — 10 visualizers) ---
    XfRadialSpectrum = 15,
    XfCircularRadialSpectrum = 16,
    XfSpiralSpectrum = 17,
    XfInvertedBars = 18,
    XfIsometricEqualizer = 19,
    XfWaveform = 20,
    XfWaveformTunnel = 21,
    XfThreeDWave = 22,
    XfRetroOscilloscope = 23,
    XfLissajous = 24,

    // --- X-Files Retro, Classic & Meters (25..31 — 7 visualizers) ---
    XfAnalogVuMeter = 25,
    XfClassicVuMeter = 26,
    XfSynthwaveVuMeter = 27,
    XfXbox360Boot = 28,
    XfGeiss = 29,
    XfPlasma = 30,
    XfKaleidoscope = 31,

    // --- X-Files Particles, Ambient & Scenes (32..44 — 13 visualizers) ---
    XfNightCity = 32,
    XfNeonHarbor = 33,
    XfCrystalCave = 34,
    XfFireParticles = 35,
    XfInfernoCore = 36,
    XfParticleBurst = 37,
    XfRipplePulse = 38,
    XfFeedbackTrail = 39,
    XfOrbitingCircles = 40,
    XfNeonGlare = 41,
    XfBokehDusk = 42,
    XfFireflyBokeh = 43,
    XfLightTrails = 44,

    // --- X-Files 3D, Tunnels & Terrains (45..55 — 11 visualizers) ---
    XfThreeDOClassic = 45,
    XfThreeDO = 46,
    XfComanche = 47,
    XfTerrainGenerator = 48,
    XfLowPolyMountains = 49,
    XfVoxelMatrix = 50,
    XfVoxelCanyon = 51,
    XfFloatingVoxelIsland = 52,
    XfMirrorTunnel = 53,
    XfRealTunnel = 54,
    XfStarfield = 55,
};

inline constexpr std::size_t kTotalVisualizers = 56;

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
