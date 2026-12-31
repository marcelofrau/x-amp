#pragma once

#include "Core/Dsp/Analyzer.h"
#include "UI/Theme.h"

#include <imgui.h>

#include <array>
#include <cstdint>

namespace XAmp::UI
{
struct VisualFxState
{
    static constexpr std::size_t kParticleCount = 48;
    static constexpr std::size_t kRingCount = 6;
    static constexpr std::size_t kSparkCount = 24;

    struct Particle
    {
        float x = 0.5f;      // normalized [0, 1]
        float y = 0.5f;      // normalized [0, 1]
        float speedY = 0.05f;
        float driftX = 0.0f;
        float radius = 3.0f;
        float phase = 0.0f;
        bool useAccent = false;
    };

    struct BeatRing
    {
        bool active = false;
        float progress = 0.0f; // 0..1
        float intensity = 0.0f;
    };

    struct PeakSpark
    {
        bool active = false;
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float life = 0.0f;
        float maxLife = 0.6f;
    };

    float timeSec = 0.0f;
    float bassSmoothed = 0.0f;
    float prevBass = 0.0f;
    float beatPulse = 0.0f;
    float midSmoothed = 0.0f;
    float beatCooldown = 0.0f;
    std::uint32_t rng = 0xA11CE551u;
    bool initialized = false;

    std::array<Particle, kParticleCount> particles{};
    std::array<BeatRing, kRingCount> rings{};
    std::array<PeakSpark, kSparkCount> sparks{};

    void Update(float dt, const Core::Dsp::Analyzer& analyzer, bool isPlaying) noexcept;
    void SpawnPeakSpark(float normX, float normY, float energy) noexcept;

    void RenderBackdropFx(
        ImDrawList* draw,
        ImVec2 min,
        ImVec2 max,
        const Theme& theme,
        bool drawDotGrid,
        float scale) const;

    void RenderForegroundFx(
        ImDrawList* draw,
        ImVec2 min,
        ImVec2 max,
        const Theme& theme,
        float scale) const;

private:
    float Rand01() noexcept;
};
}
