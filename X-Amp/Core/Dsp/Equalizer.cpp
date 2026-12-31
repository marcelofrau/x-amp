#include "Equalizer.h"

#include <algorithm>
#include <cmath>

namespace XAmp::Core::Dsp
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;

constexpr auto kPresets = std::to_array<EqPreset>({
    { "Flat",              0.0f,  {  0,  0,  0,  0,  0,  0,  0,  0,  0,  0 } },
    { "Winamp Rock",      -1.0f,  {  5,  3, -3, -5, -2,  2,  5,  7,  7,  7 } },
    { "Bass Boost",       -2.0f,  {  8,  7,  5,  2,  0,  0,  0,  0,  0,  0 } },
    { "Techno / FM",      -1.5f,  {  6,  4,  1, -3, -2,  1,  5,  6,  6,  5 } },
    { "Chiptune",         -1.0f,  {  3,  2,  0, -2,  2,  4,  6,  5,  3,  2 } },
    { "Club",             -1.0f,  {  0,  0,  4,  5,  5,  5,  3,  0,  0,  0 } },
    { "Classical",         0.0f,  {  0,  0,  0,  0,  0,  0, -4, -4, -4, -6 } },
    { "Jazz",              0.0f,  {  3,  2,  1,  2, -2, -2,  0,  2,  3,  4 } },
    { "Vocal",             0.0f,  { -3, -2, -1,  3,  5,  5,  3,  1,  0, -1 } },
    { "Full Bass & Treble",-2.0f, {  6,  5,  1, -4, -3,  1,  5,  7,  8,  8 } },
});
}

std::span<const EqPreset> EqPresets() noexcept
{
    return kPresets;
}

void Biquad::SetPeaking(float freqHz, float q, float gainDb, float sampleRate) noexcept
{
    if (std::abs(gainDb) < 0.05f || sampleRate <= 0.0f)
    {
        b0 = 1.0f;
        b1 = 0.0f;
        b2 = 0.0f;
        a1 = 0.0f;
        a2 = 0.0f;
        return;
    }

    const float clampedFreq = std::clamp(freqHz, 10.0f, sampleRate * 0.45f);
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = 2.0f * kPi * (clampedFreq / sampleRate);
    const float cosW0 = std::cos(w0);
    const float sinW0 = std::sin(w0);
    const float alpha = sinW0 / (2.0f * q);

    const float nb0 = 1.0f + alpha * a;
    const float nb1 = -2.0f * cosW0;
    const float nb2 = 1.0f - alpha * a;
    const float a0 = 1.0f + alpha / a;
    const float na1 = -2.0f * cosW0;
    const float na2 = 1.0f - alpha / a;

    const float invA0 = 1.0f / a0;
    b0 = nb0 * invA0;
    b1 = nb1 * invA0;
    b2 = nb2 * invA0;
    a1 = na1 * invA0;
    a2 = na2 * invA0;
}

void Biquad::Process(float& l, float& r) noexcept
{
    const float outL = b0 * l + z1L;
    z1L = b1 * l - a1 * outL + z2L;
    z2L = b2 * l - a2 * outL;
    l = outL;

    const float outR = b0 * r + z1R;
    z1R = b1 * r - a1 * outR + z2R;
    z2R = b2 * r - a2 * outR;
    r = outR;
}

void Biquad::ResetState() noexcept
{
    z1L = z2L = z1R = z2R = 0.0f;
}

float Biquad::MagDbAt(float freqHz, float sampleRate) const noexcept
{
    const float w = 2.0f * kPi * (freqHz / sampleRate);
    const float cw = std::cos(w);
    const float sw = std::sin(w);
    const float c2w = std::cos(2.0f * w);
    const float s2w = std::sin(2.0f * w);

    const float nr = b0 + b1 * cw + b2 * c2w;
    const float ni = -(b1 * sw + b2 * s2w);
    const float dr = 1.0f + a1 * cw + a2 * c2w;
    const float di = -(a1 * sw + a2 * s2w);
    const float magSq = (nr * nr + ni * ni) / std::max(1e-12f, dr * dr + di * di);
    return 10.0f * std::log10(std::max(1e-12f, magSq));
}

GraphicEq::GraphicEq(float sampleRate) noexcept
    : m_sampleRate(sampleRate)
{
    Recompute();
}

void GraphicEq::SetEnabled(bool enabled) noexcept
{
    m_enabled = enabled;
}

void GraphicEq::ApplyPreset(std::size_t idx) noexcept
{
    m_presetIdx = idx % kPresets.size();
    const EqPreset& preset = kPresets[m_presetIdx];
    m_preampDb = preset.preamp;
    m_gainsDb = preset.gains;
    m_dirty = true;
}

void GraphicEq::SetBand(std::size_t band, float db) noexcept
{
    if (band >= kNumEqBands)
        return;
    m_gainsDb[band] = std::clamp(db, -12.0f, 12.0f);
    m_dirty = true;
}

void GraphicEq::SetPreamp(float db) noexcept
{
    m_preampDb = std::clamp(db, -12.0f, 12.0f);
    m_dirty = true;
}

void GraphicEq::SetAll(
    bool enabled,
    std::size_t presetIdx,
    float preampDb,
    const std::array<float, kNumEqBands>& bands) noexcept
{
    m_enabled = enabled;
    m_presetIdx = presetIdx % kPresets.size();
    m_preampDb = std::clamp(preampDb, -12.0f, 12.0f);
    for (std::size_t i = 0; i < kNumEqBands; ++i)
        m_gainsDb[i] = std::clamp(bands[i], -12.0f, 12.0f);
    m_dirty = true;
}

void GraphicEq::Recompute() noexcept
{
    m_preampLin = std::pow(10.0f, m_preampDb / 20.0f);
    for (std::size_t i = 0; i < kNumEqBands; ++i)
        m_filters[i].SetPeaking(kEqFreqs[i], 1.4f, m_gainsDb[i], m_sampleRate);
    m_dirty = false;
}

void GraphicEq::ResetFilterStates() noexcept
{
    for (Biquad& f : m_filters)
        f.ResetState();
}

void GraphicEq::ProcessBlock(float* left, float* right, std::size_t count) noexcept
{
    if (m_dirty)
        Recompute();
    if (!m_enabled)
        return;

    for (std::size_t n = 0; n < count; ++n)
    {
        float l = left[n] * m_preampLin;
        float r = right[n] * m_preampLin;
        for (std::size_t i = 0; i < kNumEqBands; ++i)
            m_filters[i].Process(l, r);
        left[n] = l;
        right[n] = r;
    }
}

float GraphicEq::EvaluateCurveDb(float freqHz) const noexcept
{
    if (!m_enabled)
        return 0.0f;
    float total = m_preampDb;
    for (std::size_t i = 0; i < kNumEqBands; ++i)
        total += m_filters[i].MagDbAt(freqHz, m_sampleRate);
    return std::clamp(total, -14.0f, 14.0f);
}

bool GraphicEq::IsCustomPreset() const noexcept
{
    const EqPreset& p = kPresets[m_presetIdx % kPresets.size()];
    if (std::abs(m_preampDb - p.preamp) > 0.05f)
        return true;
    for (std::size_t i = 0; i < kNumEqBands; ++i)
    {
        if (std::abs(m_gainsDb[i] - p.gains[i]) > 0.05f)
            return true;
    }
    return false;
}

OutputGainRamp::OutputGainRamp(float sampleRate) noexcept
{
    // ~6 ms exponential smoothing time constant to avoid clicks.
    const float tauSamples = std::max(1.0f, sampleRate * 0.006f);
    m_alpha = 1.0f - std::exp(-1.0f / tauSamples);
}

void OutputGainRamp::SetTarget(std::uint32_t volume0To100, std::int32_t balanceMinus100To100, bool muted) noexcept
{
    if (muted || volume0To100 == 0)
    {
        m_targetL = 0.0f;
        m_targetR = 0.0f;
        return;
    }

    const float v = std::clamp(static_cast<float>(volume0To100) / 100.0f, 0.0f, 1.0f);
    // Slight perceptual taper while keeping 100% = unity.
    const float gain = v * v * 0.35f + v * 0.65f;
    const float bal = std::clamp(static_cast<float>(balanceMinus100To100) / 100.0f, -1.0f, 1.0f);
    const float panL = bal > 0.0f ? (1.0f - bal) : 1.0f;
    const float panR = bal < 0.0f ? (1.0f + bal) : 1.0f;
    m_targetL = gain * panL;
    m_targetR = gain * panR;
}

void OutputGainRamp::SnapToTarget() noexcept
{
    m_curL = m_targetL;
    m_curR = m_targetR;
}

void OutputGainRamp::ProcessBlock(float* left, float* right, std::size_t count) noexcept
{
    for (std::size_t i = 0; i < count; ++i)
    {
        m_curL += (m_targetL - m_curL) * m_alpha;
        m_curR += (m_targetR - m_curR) * m_alpha;
        left[i] = std::clamp(left[i] * m_curL, -1.0f, 1.0f);
        right[i] = std::clamp(right[i] * m_curR, -1.0f, 1.0f);
    }
}
}
