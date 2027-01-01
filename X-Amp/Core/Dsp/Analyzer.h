#pragma once

#include "Equalizer.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace XAmp::Core::Dsp
{
inline constexpr std::size_t kFftSize = 1024;
inline constexpr std::size_t kNumSpectrumBars = 32;
inline constexpr std::size_t kNumTrackerChannels = 8;
inline constexpr std::size_t kAnalyzerRingSize = 4096;
inline constexpr std::size_t kScopeSamples = 512;
inline constexpr std::size_t kWaterfallRows = 24;
inline constexpr std::size_t kPatternHistoryRows = 16;

struct TrackerChannelInfo
{
    const char* name = "CH";
    float level = 0.0f;
    float peak = 0.0f;
    std::array<char, 4> noteStr{ '-', '-', '-', '\0' };
    std::uint8_t inst = 0;
    std::uint8_t volHex = 0;
    bool active = false;
};

struct TrackerRow
{
    std::uint8_t rowNum = 0;
    std::array<std::array<char, 4>, kNumTrackerChannels> notes{};
    std::array<std::uint8_t, kNumTrackerChannels> vols{};

    TrackerRow()
    {
        for (auto& n : notes)
            n = { '-', '-', '-', '\0' };
    }
};

struct TrackerLiveOverride
{
    bool valid = false;
    std::uint16_t bpm = 128;
    std::uint8_t pattern = 0;
    std::uint8_t row = 0;
    std::array<const char*, kNumTrackerChannels> chNames{
        "KCK", "SNR", "HAT", "BAS", "CHD", "LED", "ARP", "FX "
    };
    std::array<std::array<char, 4>, kNumTrackerChannels> chNotes{};
    std::array<std::uint8_t, kNumTrackerChannels> chInst{};
    std::array<float, kNumTrackerChannels> chLevel{};

    TrackerLiveOverride()
    {
        for (auto& n : chNotes)
            n = { '-', '-', '-', '\0' };
    }
};

[[nodiscard]] std::array<char, 4> FreqToNoteStr(float freqHz) noexcept;
void FftRadix2(std::span<float> re, std::span<float> im) noexcept;

class Analyzer
{
public:
    explicit Analyzer(float sampleRate = kOutputSampleRate) noexcept;

    void PushSamples(const float* left, const float* right, std::size_t count) noexcept;
    void Clear() noexcept;
    // Copies what was played since `cursor` (at most what the ring holds) and moves it on.
    std::size_t ReadSince(std::uint64_t& cursor, std::span<float> left, std::span<float> right) const noexcept;
    void Update(
        float deltaSeconds,
        bool isPlaying,
        const TrackerLiveOverride* liveOverride = nullptr) noexcept;

    float vuL = 0.0f;
    float vuR = 0.0f;
    float dbL = -48.0f;
    float dbR = -48.0f;
    float peakL = 0.0f;
    float peakR = 0.0f;
    float phaseCorr = 0.0f;

    std::array<float, kNumSpectrumBars> bars{};
    std::array<float, kNumSpectrumBars> barPeaks{};
    std::array<float, kScopeSamples> scopeL{};
    std::array<float, kScopeSamples> scopeR{};

    std::array<std::array<float, kNumSpectrumBars>, kWaterfallRows> waterfall{};
    std::size_t waterfallHead = 0;

    std::array<TrackerChannelInfo, kNumTrackerChannels> trackerCh{};
    std::array<TrackerRow, kPatternHistoryRows> patternHist{};
    std::size_t patternHead = 0;
    std::uint16_t detectedBpm = 128;
    std::uint8_t trackerPattern = 0;

private:
    static float DbToVuNorm(float db) noexcept;

    float m_sampleRate = kOutputSampleRate;
    std::array<float, kAnalyzerRingSize> m_ringL{};
    std::array<float, kAnalyzerRingSize> m_ringR{};
    std::atomic<std::size_t> m_writePos{ 0 };
    std::atomic<std::uint64_t> m_written{ 0 };

    float m_peakHoldL = 0.0f;
    float m_peakHoldR = 0.0f;
    float m_agcEnv = 0.65f;
    std::array<float, kNumSpectrumBars> m_barPeakVel{};

    float m_waterfallAccum = 0.0f;
    float m_patternAccum = 0.0f;
    std::uint8_t m_patternRowCounter = 0;
    std::uint8_t m_lastOverrideRow = 255;

    std::array<float, kFftSize> m_fftRe{};
    std::array<float, kFftSize> m_fftIm{};
    std::array<float, kFftSize> m_hann{};
    std::array<float, kFftSize / 2> m_fftMag{};
};
}
