#pragma once

#include "Core/Dsp/Analyzer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace XAmp::Core::Synth
{
enum class SynthStyle : std::uint8_t
{
    RadFm,
    AdlibOpl2,
    Ft2Chip,
};

struct DemoSong
{
    const char* title;
    const char* artist;
    const char* formatTag;
    SynthStyle style;
    std::uint16_t bpm;
    double durationSec;
    std::array<std::int16_t, 4> roots;
    std::array<std::array<std::int16_t, 3>, 4> chords;
    std::array<std::int16_t, 16> leadA;
    std::array<std::int16_t, 16> leadB;
    std::array<std::int16_t, 16> leadC;
    std::uint8_t bassMode;
    std::uint8_t drumMode;
    float leadFmIdx;
    float leadPulseMix;
    std::uint8_t arpSpeed;
    float chordFmRatio;
    std::array<const char*, Dsp::kNumTrackerChannels> channelNames;
};

[[nodiscard]] std::span<const DemoSong> DemoSongs() noexcept;

class FmSynth
{
public:
    explicit FmSynth(std::size_t songIdx = 0, float sampleRate = Dsp::kOutputSampleRate) noexcept;

    void Reset(std::size_t songIdx) noexcept;
    void SeekSeconds(double sec) noexcept;
    bool RenderStereo(float* outL, float* outR, std::size_t frames) noexcept;

    [[nodiscard]] double CurrentSeconds() const noexcept;
    [[nodiscard]] std::size_t SongIndex() const noexcept { return m_songIdx; }
    [[nodiscard]] const Dsp::TrackerLiveOverride& Snapshot() const noexcept { return m_snapshot; }

private:
    float NextNoise() noexcept;
    void TriggerStep(std::uint64_t stepU64) noexcept;

    float m_sampleRate = Dsp::kOutputSampleRate;
    std::size_t m_songIdx = 0;
    std::uint64_t m_sampleCursor = 0;
    std::uint64_t m_stepIndex = 0;
    double m_stepPhase = 0.0;
    std::uint32_t m_rngState = 0x1337BEEFu;

    float m_kickPhase = 0.0f;
    float m_kickEnv = 0.0f;
    float m_snareEnv = 0.0f;
    float m_hatEnv = 0.0f;

    float m_bassCPh = 0.0f;
    float m_bassMPh = 0.0f;
    float m_bassFreq = 55.0f;
    float m_bassEnv = 0.0f;

    std::array<float, 3> m_chordPh{ 0.0f, 0.0f, 0.0f };
    std::array<float, 3> m_chordMPh{ 0.0f, 0.0f, 0.0f };
    std::array<float, 3> m_chordFreq{ 220.0f, 261.63f, 329.63f };
    float m_chordEnv = 0.0f;

    float m_leadCPh = 0.0f;
    float m_leadMPh = 0.0f;
    float m_leadFreq = 440.0f;
    float m_leadEnv = 0.0f;

    float m_arpPh = 0.0f;
    float m_arpFreq = 523.25f;
    float m_arpEnv = 0.0f;

    std::array<float, 2> m_padPh{ 0.0f, 0.0f };
    std::array<float, 2> m_padFreq{ 220.0f, 330.0f };
    float m_padEnv = 0.0f;

    Dsp::TrackerLiveOverride m_snapshot{};
};
}
