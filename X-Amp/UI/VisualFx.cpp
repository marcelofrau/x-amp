#include "VisualFx.h"

#include <algorithm>
#include <cmath>

namespace XAmp::UI
{
float VisualFxState::Rand01() noexcept
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<float>(rng & 0xFFFFu) / 65535.0f;
}

void VisualFxState::Update(float dtIn, const Core::Dsp::Analyzer& analyzer, bool isPlaying) noexcept
{
    const float dt = std::clamp(std::isfinite(dtIn) ? dtIn : 0.016f, 0.001f, 0.06f);
    timeSec += dt;

    if (!initialized)
    {
        initialized = true;
        for (Particle& p : particles)
        {
            p.x = Rand01();
            p.y = Rand01();
            p.speedY = 0.025f + Rand01() * 0.065f;
            p.driftX = (Rand01() - 0.5f) * 0.03f;
            p.radius = 2.0f + Rand01() * 4.2f;
            p.phase = Rand01() * 6.28318f;
            p.useAccent = (Rand01() > 0.5f);
        }
    }

    const float rawBass = isPlaying
        ? std::clamp((analyzer.bars[0] + analyzer.bars[1] + analyzer.bars[2] + analyzer.bars[3]) * 0.25f, 0.0f, 1.0f)
        : 0.0f;
    const float rawMid = isPlaying
        ? std::clamp((analyzer.bars[10] + analyzer.bars[12] + analyzer.bars[14] + analyzer.bars[16]) * 0.25f, 0.0f, 1.0f)
        : 0.0f;

    const float atk = 1.0f - std::exp(-dt * 24.0f);
    const float rel = 1.0f - std::exp(-dt * 5.0f);
    bassSmoothed += (rawBass - bassSmoothed) * (rawBass > bassSmoothed ? atk : rel);
    midSmoothed += (rawMid - midSmoothed) * (rawMid > midSmoothed ? atk : rel);

    // Beat transient onset detector -> triggers shockwave ring + pulse!
    beatCooldown = std::max(0.0f, beatCooldown - dt);
    const float bassDelta = rawBass - prevBass;
    prevBass = rawBass;

    if (isPlaying && beatCooldown <= 0.0f && rawBass > 0.48f && bassDelta > 0.08f)
    {
        beatPulse = std::min(1.0f, beatPulse + 0.65f + bassDelta);
        beatCooldown = 0.22f;
        for (BeatRing& r : rings)
        {
            if (!r.active)
            {
                r.active = true;
                r.progress = 0.0f;
                r.intensity = std::clamp(rawBass, 0.4f, 1.0f);
                break;
            }
        }
    }
    beatPulse = std::max(0.0f, beatPulse - dt * 2.8f);

    // Advance expanding shockwave rings
    for (BeatRing& r : rings)
    {
        if (!r.active)
            continue;
        r.progress += dt * 0.85f;
        if (r.progress >= 1.0f)
            r.active = false;
    }

    // Advance floating bokeh particles (surge upward smoothly on bass!)
    const float boost = 1.0f + bassSmoothed * 2.8f + beatPulse * 1.8f;
    for (Particle& p : particles)
    {
        p.y -= p.speedY * boost * dt;
        p.x += (p.driftX + std::sin(timeSec * 0.8f + p.phase) * 0.014f) * dt;
        if (p.y < -0.05f)
        {
            p.y = 1.05f;
            p.x = Rand01();
        }
        if (p.x < -0.05f) p.x = 1.05f;
        if (p.x > 1.05f) p.x = -0.05f;
    }

    // Advance peak sparks
    for (PeakSpark& s : sparks)
    {
        if (!s.active)
            continue;
        s.life -= dt;
        if (s.life <= 0.0f)
        {
            s.active = false;
            continue;
        }
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        s.vy += 0.35f * dt; // gentle gravity
    }
}

void VisualFxState::SpawnPeakSpark(float normX, float normY, float energy) noexcept
{
    for (PeakSpark& s : sparks)
    {
        if (!s.active)
        {
            s.active = true;
            s.x = normX;
            s.y = normY;
            s.vx = (Rand01() - 0.5f) * 0.08f;
            s.vy = -(0.12f + Rand01() * 0.16f) * std::clamp(energy, 0.5f, 1.3f);
            s.maxLife = 0.45f + Rand01() * 0.35f;
            s.life = s.maxLife;
            return;
        }
    }
}

void VisualFxState::RenderBackdropFx(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    bool drawDotGrid,
    float scale) const
{
    const float w = max.x - min.x;
    const float h = max.y - min.y;

    // 1. Deep multi-stop atmospheric background reacting subtly to bass & mid energy
    const Rgb topL = Rgb::Lerp(theme.bgOuter, theme.lcdBg, 0.72f);
    const Rgb topR = Rgb::Lerp(theme.bgOuter, theme.titleBg, 0.25f + midSmoothed * 0.15f);
    const Rgb botL = Rgb::Lerp(theme.lcdBg, theme.titleStripe, 0.16f + bassSmoothed * 0.24f);
    const Rgb botR = Rgb::Lerp(theme.lcdBg, theme.selBg, 0.14f + midSmoothed * 0.20f);
    draw->AddRectFilledMultiColor(
        min, max,
        topL.ToImU32(1.0f), topR.ToImU32(1.0f),
        botR.ToImU32(1.0f), botL.ToImU32(1.0f));

    // 2. Soft feathered multi-ring aurora orbs (drifting smoothly with time + bass pulse)
    const ImVec2 orb1{
        min.x + w * (0.46f + 0.10f * std::sin(timeSec * 0.35f)),
        min.y + h * (0.52f + 0.07f * std::cos(timeSec * 0.27f)),
    };
    const ImVec2 orb2{
        min.x + w * (0.58f + 0.12f * std::cos(timeSec * 0.29f + 1.4f)),
        min.y + h * (0.44f + 0.09f * std::sin(timeSec * 0.33f + 0.8f)),
    };

    const float baseR1 = std::min(w, h) * (0.46f + bassSmoothed * 0.14f + beatPulse * 0.06f);
    const float baseR2 = std::min(w, h) * (0.36f + midSmoothed * 0.12f);
    for (int layer = 7; layer >= 1; --layer)
    {
        const float frac = static_cast<float>(layer) / 7.0f;
        const float alpha1 = (0.014f + bassSmoothed * 0.016f) * (1.25f - frac * 0.7f);
        const float alpha2 = (0.012f + midSmoothed * 0.014f) * (1.25f - frac * 0.7f);
        draw->AddCircleFilled(orb1, baseR1 * frac, theme.lcdAccent.ToImU32(alpha1), 40);
        draw->AddCircleFilled(orb2, baseR2 * frac, theme.lcdFg.ToImU32(alpha2), 36);
    }

    // 3. Expanding beat shockwave rings
    const ImVec2 center{ min.x + w * 0.5f, min.y + h * 0.54f };
    const float maxRingR = std::hypot(w, h) * 0.52f;
    for (const BeatRing& r : rings)
    {
        if (!r.active)
            continue;
        const float ease = 1.0f - (1.0f - r.progress) * (1.0f - r.progress);
        const float rad = 36.0f * scale + ease * maxRingR;
        const float fade = (1.0f - r.progress) * (1.0f - r.progress) * r.intensity;
        draw->AddCircle(center, rad, theme.lcdAccent.ToImU32(fade * 0.24f), 48, 3.5f * scale);
        draw->AddCircle(center, rad, theme.textHighlight.ToImU32(fade * 0.14f), 48, 1.2f * scale);
    }

    // 4. Subtle drifting dot matrix grid
    if (drawDotGrid)
    {
        const float step = std::max(16.0f, std::round(22.0f * scale));
        const ImU32 gridCol = theme.lcdGrid.ToImU32(0.45f);
        for (float y = min.y + step; y < max.y - 4.0f; y += step)
        {
            for (float x = min.x + step; x < max.x - 4.0f; x += step)
                draw->AddRectFilled({ x, y }, { x + 1.5f, y + 1.5f }, gridCol);
        }
    }

    // 5. Floating luminous bokeh particles
    for (const Particle& p : particles)
    {
        const ImVec2 pos{ min.x + p.x * w, min.y + p.y * h };
        const float twinkle = 0.55f + 0.45f * std::sin(timeSec * 2.2f + p.phase);
        const float r = p.radius * scale * (0.85f + bassSmoothed * 0.45f);
        const Rgb& col = p.useAccent ? theme.lcdAccent : theme.lcdFg;
        const float alpha = (0.12f + bassSmoothed * 0.24f) * twinkle;
        draw->AddCircleFilled(pos, r * 2.2f, col.ToImU32(alpha * 0.28f), 12);
        draw->AddCircleFilled(pos, r, col.ToImU32(alpha * 0.78f), 12);
    }
}

void VisualFxState::RenderForegroundFx(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Theme& theme,
    float scale) const
{
    const float w = max.x - min.x;
    const float h = max.y - min.y;

    // Peak sparks
    for (const PeakSpark& s : sparks)
    {
        if (!s.active)
            continue;
        const float t = std::clamp(s.life / std::max(0.01f, s.maxLife), 0.0f, 1.0f);
        const ImVec2 pt{ min.x + s.x * w, min.y + s.y * h };
        draw->AddCircleFilled(pt, 3.8f * scale * t, theme.lcdAccent.ToImU32(t * 0.35f), 8);
        draw->AddCircleFilled(pt, 1.8f * scale * t, theme.textHighlight.ToImU32(t * 0.95f), 8);
    }

    // Ultra-subtle CRT scanline polish across full-bleed stage
    const float scanStep = std::max(3.0f, std::round(4.0f * scale));
    const ImU32 scanCol = IM_COL32(0, 0, 0, 22);
    for (float y = min.y; y < max.y; y += scanStep)
        draw->AddLine({ min.x, y }, { max.x, y }, scanCol, 1.0f);

    // Soft top & bottom cinematic vignette
    const float vigH = 54.0f * scale;
    draw->AddRectFilledMultiColor(
        min, { max.x, min.y + vigH },
        IM_COL32(0, 0, 0, 95), IM_COL32(0, 0, 0, 95),
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    draw->AddRectFilledMultiColor(
        { min.x, max.y - vigH }, max,
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, 105), IM_COL32(0, 0, 0, 105));
}
}
