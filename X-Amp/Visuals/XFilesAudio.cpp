#include "XFilesAudio.h"

#include "Core/Dsp/Analyzer.h"

namespace XAmp::Visuals
{
XFilesAudio::XFilesAudio(int sampleRate)
    : m_sampleRate(sampleRate),
      m_bands(static_cast<int>(AudioData::BandCount)),
      m_peaks(static_cast<int>(AudioData::BandCount)),
      m_hold(static_cast<int>(AudioData::BandCount)),
      m_magnitudes(static_cast<int>(AudioData::FftBinCount)),
      m_wave(static_cast<int>(kFft))
{
    constexpr double lowest = 40.0;
    constexpr double highest = 20000.0;
    const double binWidth = static_cast<double>(sampleRate) / kFft;
    for (int i = 0; i < AudioData::BandCount; ++i)
    {
        const auto edge = [&](int k) { return lowest * std::pow(highest / lowest, static_cast<double>(k) / (AudioData::BandCount - 1)); };
        const double high = i < AudioData::BandCount - 1 ? edge(i + 1) : highest;
        const auto at = static_cast<std::size_t>(i);
        m_binStart[at] = std::max(1, static_cast<int>(edge(i) / binWidth));
        m_binEnd[at] = std::max(m_binStart[at], std::min(kFft / 2 - 1, static_cast<int>(high / binWidth)));
    }
}

void XFilesAudio::Clear()
{
    m_held = 0;
    m_energy = m_beat = 0.0f;
    for (const Arr<float>& a : { m_bands, m_peaks, m_hold, m_magnitudes, m_wave })
        std::fill(a.begin(), a.end(), 0.0f);
}

void XFilesAudio::Push(const float* left, const float* right, std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i)
    {
        // Only the start of each quantum is analysed, as in X-Files.
        if (m_held < kFft)
            m_quantum[static_cast<std::size_t>(m_held)] = (left[i] + right[i]) * 0.5f;
        if (++m_held == kFft)
            Analyze();
        if (m_held >= kQuantum * (m_sampleRate / 100) / 480)
            m_held = 0;
    }
}

void XFilesAudio::Analyze()
{
    for (std::size_t i = 0; i < kFft; ++i)
    {
        m_wave[static_cast<int>(i)] = m_quantum[i];
        m_re[i] = m_quantum[i] * (0.54f - 0.46f * std::cos(6.28318530718f * static_cast<float>(i) / (kFft - 1)));
        m_im[i] = 0.0f;
    }
    Core::Dsp::FftRadix2(m_re, m_im);
    for (int i = 0; i < AudioData::FftBinCount; ++i)
        m_magnitudes[i] = std::hypot(m_re[static_cast<std::size_t>(i)], m_im[static_cast<std::size_t>(i)]) / (kFft / 2.0f);

    const float dt = static_cast<float>(kFft) / static_cast<float>(m_sampleRate);
    float energy = 0.0f;
    for (int b = 0; b < AudioData::BandCount; ++b)
    {
        float loudest = 0.00001f;
        for (int k = m_binStart[static_cast<std::size_t>(b)]; k <= m_binEnd[static_cast<std::size_t>(b)]; ++k)
            loudest = std::max(loudest, m_magnitudes[k]);
        const float db = 20.0f * std::log10(loudest) + static_cast<float>(b) / (AudioData::BandCount - 1) * 32.0f;
        // X-Files went from -60 to -30 dB here, where a third of a modern record's bands stand at the top.
        constexpr float lowest = -48.0f;
        constexpr float highest = -6.0f;
        const float target = std::clamp((db - lowest) / (highest - lowest), 0.0f, 1.0f);

        m_bands[b] = target > m_bands[b] ? target : m_bands[b] * 0.85f;
        if (m_bands[b] > m_peaks[b])
        {
            m_peaks[b] = m_bands[b];
            m_hold[b] = 1.5f;
        }
        else if ((m_hold[b] -= dt) <= 0.0f)
        {
            m_peaks[b] *= 0.92f;
            if (m_peaks[b] < 0.01f)
                m_peaks[b] = 0.0f;
        }
        energy += m_bands[b];
    }
    energy /= AudioData::BandCount;
    m_energy = m_energy * 0.95f + energy * 0.05f;
    m_beat = energy > m_energy * 1.5f ? 1.0f : m_beat * 0.92f;
    if (m_beat < 0.01f)
        m_beat = 0.0f;
}

AudioData XFilesAudio::Data(float time) const
{
    return { m_bands, m_peaks, m_magnitudes, m_wave, kFft, m_beat, time };
}
}
