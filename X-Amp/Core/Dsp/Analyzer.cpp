#include "Analyzer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace XAmp::Core::Dsp
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;

constexpr std::array<const char*, kNumTrackerChannels> kBandNames = {
    "SUB", "BAS", "LMD", "MID", "HMD", "PRS", "BRI", "AIR"
};

constexpr std::array<const char*, 12> kNoteNames = {
    "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"
};
}

std::array<char, 4> FreqToNoteStr(float freqHz) noexcept
{
    if (!std::isfinite(freqHz) || freqHz < 25.0f || freqHz > 14000.0f)
        return { '-', '-', '-', '\0' };

    const float midiF = 69.0f + 12.0f * std::log2(freqHz / 440.0f);
    const int midi = static_cast<int>(std::lround(midiF));
    if (midi < 12 || midi > 119)
        return { '-', '-', '-', '\0' };

    const int noteIdx = ((midi % 12) + 12) % 12;
    const int octave = std::clamp((midi / 12) - 1, 0, 9);
    return { kNoteNames[static_cast<std::size_t>(noteIdx)][0],
             kNoteNames[static_cast<std::size_t>(noteIdx)][1],
             static_cast<char>('0' + octave),
             '\0' };
}

void FftRadix2(std::span<float> re, std::span<float> im) noexcept
{
    const std::size_t n = re.size();
    if (n <= 1 || im.size() != n)
        return;

    std::size_t j = 0;
    for (std::size_t i = 1; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        while ((j & bit) != 0)
        {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j)
        {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }

    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const float ang = -2.0f * kPi / static_cast<float>(len);
        const float wlenRe = std::cos(ang);
        const float wlenIm = std::sin(ang);
        const std::size_t half = len >> 1;

        for (std::size_t i = 0; i < n; i += len)
        {
            float wRe = 1.0f;
            float wIm = 0.0f;
            for (std::size_t k = 0; k < half; ++k)
            {
                const float uRe = re[i + k];
                const float uIm = im[i + k];
                const float vRe = re[i + k + half] * wRe - im[i + k + half] * wIm;
                const float vIm = re[i + k + half] * wIm + im[i + k + half] * wRe;
                re[i + k] = uRe + vRe;
                im[i + k] = uIm + vIm;
                re[i + k + half] = uRe - vRe;
                im[i + k + half] = uIm - vIm;

                const float nextWRe = wRe * wlenRe - wIm * wlenIm;
                wIm = wRe * wlenIm + wIm * wlenRe;
                wRe = nextWRe;
            }
        }
    }
}

Analyzer::Analyzer(float sampleRate) noexcept
    : m_sampleRate(sampleRate)
{
    for (std::size_t i = 0; i < kFftSize; ++i)
    {
        const float x = static_cast<float>(i) / static_cast<float>(kFftSize - 1);
        m_hann[i] = 0.5f * (1.0f - std::cos(2.0f * kPi * x));
    }
    for (std::size_t c = 0; c < kNumTrackerChannels; ++c)
        trackerCh[c].name = kBandNames[c];
}

void Analyzer::PushSamples(const float* left, const float* right, std::size_t count) noexcept
{
    if (!left || !right || count == 0)
        return;

    std::size_t pos = m_writePos.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; ++i)
    {
        m_ringL[pos] = left[i];
        m_ringR[pos] = right[i];
        pos = (pos + 1) & (kAnalyzerRingSize - 1);
    }
    m_writePos.store(pos, std::memory_order_release);
    m_written.fetch_add(count, std::memory_order_release);
}

std::size_t Analyzer::ReadSince(std::uint64_t& cursor, std::span<float> left, std::span<float> right) const noexcept
{
    const std::uint64_t written = m_written.load(std::memory_order_acquire);
    // Half the ring is left alone: the audio thread may be writing over the oldest part.
    const std::uint64_t most = std::min({ left.size(), right.size(), kAnalyzerRingSize / 2 });
    const std::uint64_t count = std::min(cursor > written ? 0 : written - cursor, most);
    for (std::uint64_t i = 0; i < count; ++i)
    {
        const auto at = static_cast<std::size_t>((written - count + i) & (kAnalyzerRingSize - 1));
        left[static_cast<std::size_t>(i)] = m_ringL[at];
        right[static_cast<std::size_t>(i)] = m_ringR[at];
    }
    cursor = written;
    return static_cast<std::size_t>(count);
}

void Analyzer::Clear() noexcept
{
    m_ringL.fill(0.0f);
    m_ringR.fill(0.0f);
    m_agcEnv = 0.65f;
}

float Analyzer::DbToVuNorm(float dbIn) noexcept
{
    const float db = std::clamp(dbIn, -48.0f, 0.0f);
    if (db <= -24.0f)
        return (db + 48.0f) / 48.0f;
    if (db <= -12.0f)
        return 0.50f + ((db + 24.0f) / 12.0f) * 0.18f;
    if (db <= -6.0f)
        return 0.68f + ((db + 12.0f) / 6.0f) * 0.15f;
    if (db <= -3.0f)
        return 0.83f + ((db + 6.0f) / 3.0f) * 0.09f;
    return 0.92f + ((db + 3.0f) / 3.0f) * 0.08f;
}

void Analyzer::Update(
    float deltaSeconds,
    bool isPlaying,
    const TrackerLiveOverride* liveOverride) noexcept
{
    const float dt = std::clamp(std::isfinite(deltaSeconds) ? deltaSeconds : 0.016f, 0.004f, 0.08f);
    const std::size_t wp = m_writePos.load(std::memory_order_acquire);

    std::array<float, kFftSize> tmpL{};
    std::array<float, kFftSize> tmpR{};
    float sumL2 = 0.0f;
    float sumR2 = 0.0f;
    float sumLR = 0.0f;
    float maxL = 0.0f;
    float maxR = 0.0f;

    for (std::size_t i = 0; i < kFftSize; ++i)
    {
        const std::size_t idx = (wp + kAnalyzerRingSize - kFftSize + i) & (kAnalyzerRingSize - 1);
        const float sl = isPlaying ? m_ringL[idx] : 0.0f;
        const float sr = isPlaying ? m_ringR[idx] : 0.0f;
        tmpL[i] = sl;
        tmpR[i] = sr;
        sumL2 += sl * sl;
        sumR2 += sr * sr;
        sumLR += sl * sr;
        maxL = std::max(maxL, std::abs(sl));
        maxR = std::max(maxR, std::abs(sr));
        const float mono = 0.5f * (sl + sr);
        m_fftRe[i] = mono * m_hann[i];
        m_fftIm[i] = 0.0f;
    }

    // Triggered oscilloscope capture (rising zero-crossing in first 512 samples)
    std::size_t trig = 0;
    for (std::size_t i = 1; i < kScopeSamples; ++i)
    {
        const float m0 = tmpL[i - 1] + tmpR[i - 1];
        const float m1 = tmpL[i] + tmpR[i];
        if (m0 <= 0.0f && m1 > 0.0f)
        {
            trig = i;
            break;
        }
    }
    for (std::size_t i = 0; i < kScopeSamples; ++i)
    {
        scopeL[i] = tmpL[trig + i];
        scopeR[i] = tmpR[trig + i];
    }

    const float framePeak = std::max(maxL, maxR);
    if (isPlaying && framePeak > 0.03f)
    {
        const float agcRate = (framePeak > m_agcEnv)
            ? (1.0f - std::exp(-dt * 5.0f))
            : (1.0f - std::exp(-dt * 0.28f));
        m_agcEnv = std::clamp(m_agcEnv + (framePeak - m_agcEnv) * agcRate, 0.28f, 0.98f);
    }
    const float meterGain = std::clamp(0.98f / std::max(0.30f, m_agcEnv), 1.0f, 2.6f);

    const float rmsL = std::sqrt(sumL2 / static_cast<float>(kFftSize));
    const float rmsR = std::sqrt(sumR2 / static_cast<float>(kFftSize));
    // By loudness, a sine's being its peak: the peaks of a modern record are always near the top.
    const float calL = std::min(1.0f, rmsL * 1.4142f * meterGain);
    const float calR = std::min(1.0f, rmsR * 1.4142f * meterGain);

    const float targetDbL = calL > 1e-5f ? std::clamp(20.0f * std::log10(calL), -48.0f, 0.0f) : -48.0f;
    const float targetDbR = calR > 1e-5f ? std::clamp(20.0f * std::log10(calR), -48.0f, 0.0f) : -48.0f;
    const float normL = DbToVuNorm(targetDbL);
    const float normR = DbToVuNorm(targetDbR);

    const float attack = 1.0f - std::exp(-dt * 42.0f);
    const float release = 1.0f - std::exp(-dt * 10.0f);
    vuL += (normL - vuL) * (normL > vuL ? attack : release);
    vuR += (normR - vuR) * (normR > vuR ? attack : release);
    dbL += (targetDbL - dbL) * (targetDbL > dbL ? attack : release);
    dbR += (targetDbR - dbR) * (targetDbR > dbR ? attack : release);

    if (vuL >= peakL)
    {
        peakL = vuL;
        m_peakHoldL = 0.55f;
    }
    else if (m_peakHoldL > 0.0f)
    {
        m_peakHoldL -= dt;
    }
    else
    {
        peakL = std::max(0.0f, peakL - dt * 0.45f);
    }

    if (vuR >= peakR)
    {
        peakR = vuR;
        m_peakHoldR = 0.55f;
    }
    else if (m_peakHoldR > 0.0f)
    {
        m_peakHoldR -= dt;
    }
    else
    {
        peakR = std::max(0.0f, peakR - dt * 0.45f);
    }

    const float denom = std::sqrt(sumL2 * sumR2);
    const float targetCorr = denom > 1e-6f ? std::clamp(sumLR / denom, -1.0f, 1.0f) : 0.0f;
    phaseCorr += (targetCorr - phaseCorr) * (1.0f - std::exp(-dt * 12.0f));

    FftRadix2(m_fftRe, m_fftIm);

    const float invN = (4.0f / static_cast<float>(kFftSize)) * meterGain;
    for (std::size_t k = 0; k < kFftSize / 2; ++k)
    {
        const float re = m_fftRe[k];
        const float im = m_fftIm[k];
        m_fftMag[k] = std::sqrt(re * re + im * im) * invN;
    }

    constexpr float kMinFreq = 35.0f;
    constexpr float kMaxFreq = 16500.0f;
    const float binHz = m_sampleRate / static_cast<float>(kFftSize);
    const float logRatio = std::log(kMaxFreq / kMinFreq);

    const float barAtk = 1.0f - std::exp(-dt * 44.0f);
    const float barRel = 1.0f - std::exp(-dt * 12.0f);

    for (std::size_t b = 0; b < kNumSpectrumBars; ++b)
    {
        const float t0 = static_cast<float>(b) / static_cast<float>(kNumSpectrumBars);
        const float t1 = static_cast<float>(b + 1) / static_cast<float>(kNumSpectrumBars);
        const float f0 = kMinFreq * std::exp(logRatio * t0);
        const float f1 = kMinFreq * std::exp(logRatio * t1);

        const std::size_t k0 = std::clamp<std::size_t>(
            static_cast<std::size_t>(f0 / binHz), 1, kFftSize / 2 - 1);
        const std::size_t k1 = std::clamp<std::size_t>(
            std::max<std::size_t>(k0 + 1, static_cast<std::size_t>(f1 / binHz) + 1),
            k0 + 1,
            kFftSize / 2);

        float peakBinMag = 0.0f;
        float sumSq = 0.0f;
        for (std::size_t k = k0; k < k1; ++k)
        {
            const float m = m_fftMag[k];
            peakBinMag = std::max(peakBinMag, m);
            sumSq += m * m;
        }
        const float mag = peakBinMag * 0.55f + std::sqrt(sumSq) * 0.45f;
        const float tiltDb = t0 * 10.5f;
        const float db = mag > 1e-6f ? (20.0f * std::log10(mag) + 46.0f + tiltDb) : 0.0f;
        const float target = std::clamp(db / 46.0f, 0.0f, 1.0f);

        bars[b] += (target - bars[b]) * (target > bars[b] ? barAtk : barRel);

        if (bars[b] >= barPeaks[b])
        {
            barPeaks[b] = bars[b];
            m_barPeakVel[b] = 0.0f;
        }
        else
        {
            m_barPeakVel[b] += dt * 1.45f;
            barPeaks[b] = std::max(bars[b], barPeaks[b] - m_barPeakVel[b] * dt);
        }
    }

    m_waterfallAccum += dt;
    if (m_waterfallAccum >= 0.045f)
    {
        m_waterfallAccum = 0.0f;
        waterfallHead = (waterfallHead + 1) % kWaterfallRows;
        waterfall[waterfallHead] = bars;
    }

    if (liveOverride && liveOverride->valid)
    {
        detectedBpm = liveOverride->bpm;
        trackerPattern = liveOverride->pattern;
        for (std::size_t c = 0; c < kNumTrackerChannels; ++c)
        {
            trackerCh[c].name = liveOverride->chNames[c];
            const float target = std::clamp(liveOverride->chLevel[c], 0.0f, 1.0f);
            trackerCh[c].level += (target - trackerCh[c].level) * (target > trackerCh[c].level ? attack : release);
            if (trackerCh[c].level > trackerCh[c].peak)
                trackerCh[c].peak = trackerCh[c].level;
            else
                trackerCh[c].peak = std::max(0.0f, trackerCh[c].peak - dt * 0.55f);
            trackerCh[c].noteStr = liveOverride->chNotes[c];
            trackerCh[c].inst = liveOverride->chInst[c];
            trackerCh[c].volHex = static_cast<std::uint8_t>(std::clamp(trackerCh[c].level * 64.0f, 0.0f, 64.0f));
            trackerCh[c].active = trackerCh[c].level > 0.04f;
        }
        if (isPlaying && liveOverride->row != m_lastOverrideRow)
        {
            m_lastOverrideRow = liveOverride->row;
            patternHead = (patternHead + 1) % kPatternHistoryRows;
            TrackerRow rowData;
            rowData.rowNum = liveOverride->row;
            for (std::size_t c = 0; c < kNumTrackerChannels; ++c)
            {
                rowData.notes[c] = liveOverride->chNotes[c];
                rowData.vols[c] = trackerCh[c].volHex;
            }
            patternHist[patternHead] = rowData;
        }
        return;
    }

    constexpr std::array<float, kNumTrackerChannels + 1> kEdges = {
        30.0f, 95.0f, 220.0f, 480.0f, 1100.0f, 2400.0f, 5000.0f, 9500.0f, 17000.0f
    };
    for (std::size_t c = 0; c < kNumTrackerChannels; ++c)
    {
        trackerCh[c].name = kBandNames[c];
        const std::size_t k0 = std::clamp<std::size_t>(
            static_cast<std::size_t>(kEdges[c] / binHz), 1, kFftSize / 2 - 1);
        const std::size_t k1 = std::clamp<std::size_t>(
            std::max<std::size_t>(k0 + 1, static_cast<std::size_t>(kEdges[c + 1] / binHz)),
            k0 + 1,
            kFftSize / 2);

        std::size_t bestK = k0;
        float bestM = 0.0f;
        for (std::size_t k = k0; k < k1; ++k)
        {
            if (m_fftMag[k] > bestM)
            {
                bestM = m_fftMag[k];
                bestK = k;
            }
        }

        float barSum = 0.0f;
        for (std::size_t j = 0; j < 4; ++j)
            barSum += bars[c * 4 + j];
        const float lvl = std::clamp(barSum * 0.25f * 1.15f, 0.0f, 1.0f);
        trackerCh[c].level = lvl;
        if (lvl > trackerCh[c].peak)
            trackerCh[c].peak = lvl;
        else
            trackerCh[c].peak = std::max(0.0f, trackerCh[c].peak - dt * 0.55f);

        trackerCh[c].active = lvl > 0.14f;
        trackerCh[c].inst = static_cast<std::uint8_t>(c + 1);
        trackerCh[c].volHex = static_cast<std::uint8_t>(std::clamp(lvl * 64.0f, 0.0f, 64.0f));
        if (lvl > 0.18f)
            trackerCh[c].noteStr = FreqToNoteStr(static_cast<float>(bestK) * binHz);
        else
            trackerCh[c].noteStr = { '-', '-', '-', '\0' };
    }

    if (isPlaying)
    {
        m_patternAccum += dt;
        if (m_patternAccum >= 0.115f)
        {
            m_patternAccum = 0.0f;
            m_patternRowCounter = static_cast<std::uint8_t>((m_patternRowCounter + 1) & 0x3F);
            if (m_patternRowCounter == 0)
                trackerPattern = static_cast<std::uint8_t>((trackerPattern + 1) & 0x1F);
            patternHead = (patternHead + 1) % kPatternHistoryRows;
            TrackerRow rowData;
            rowData.rowNum = m_patternRowCounter;
            for (std::size_t c = 0; c < kNumTrackerChannels; ++c)
            {
                rowData.notes[c] = trackerCh[c].noteStr;
                rowData.vols[c] = trackerCh[c].volHex;
            }
            patternHist[patternHead] = rowData;
        }
    }
}
}
