#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace XAmp::Core::Dsp
{
inline constexpr float kOutputSampleRate = 48000.0f;
inline constexpr std::size_t kNumEqBands = 10;

inline constexpr std::array<float, kNumEqBands> kEqFreqs = {
    60.0f, 170.0f, 310.0f, 600.0f, 1000.0f, 3000.0f, 6000.0f, 12000.0f, 14000.0f, 16000.0f
};

inline constexpr std::array<const char*, kNumEqBands> kEqLabels = {
    "60", "170", "310", "600", "1K", "3K", "6K", "12K", "14K", "16K"
};

struct EqPreset
{
    const char* name;
    float preamp;
    std::array<float, kNumEqBands> gains;
};

[[nodiscard]] std::span<const EqPreset> EqPresets() noexcept;

struct Biquad
{
    float b0 = 1.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;

    float z1L = 0.0f;
    float z2L = 0.0f;
    float z1R = 0.0f;
    float z2R = 0.0f;

    void SetPeaking(float freqHz, float q, float gainDb, float sampleRate = kOutputSampleRate) noexcept;
    void Process(float& l, float& r) noexcept;
    void ResetState() noexcept;
    [[nodiscard]] float MagDbAt(float freqHz, float sampleRate = kOutputSampleRate) const noexcept;
};

class GraphicEq
{
public:
    explicit GraphicEq(float sampleRate = kOutputSampleRate) noexcept;

    void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] bool IsEnabled() const noexcept { return m_enabled; }

    void ApplyPreset(std::size_t idx) noexcept;
    void SetBand(std::size_t band, float db) noexcept;
    void SetPreamp(float db) noexcept;
    void SetAll(bool enabled, std::size_t presetIdx, float preampDb, const std::array<float, kNumEqBands>& bands) noexcept;

    void Recompute() noexcept;
    void ResetFilterStates() noexcept;
    void ProcessBlock(float* left, float* right, std::size_t count) noexcept;
    [[nodiscard]] float EvaluateCurveDb(float freqHz) const noexcept;

    [[nodiscard]] float PreampDb() const noexcept { return m_preampDb; }
    [[nodiscard]] const std::array<float, kNumEqBands>& GainsDb() const noexcept { return m_gainsDb; }
    [[nodiscard]] std::size_t PresetIdx() const noexcept { return m_presetIdx; }
    [[nodiscard]] bool IsCustomPreset() const noexcept;

private:
    float m_sampleRate = kOutputSampleRate;
    bool m_enabled = true;
    float m_preampDb = 0.0f;
    float m_preampLin = 1.0f;
    std::size_t m_presetIdx = 0;
    std::array<float, kNumEqBands> m_gainsDb{};
    std::array<Biquad, kNumEqBands> m_filters{};
    bool m_dirty = true;
};

class OutputGainRamp
{
public:
    explicit OutputGainRamp(float sampleRate = kOutputSampleRate) noexcept;

    void SetTarget(std::uint32_t volume0To100, std::int32_t balanceMinus100To100, bool muted) noexcept;
    void SnapToTarget() noexcept;
    void ProcessBlock(float* left, float* right, std::size_t count) noexcept;

private:
    float m_alpha = 0.01f;
    float m_curL = 0.82f;
    float m_curR = 0.82f;
    float m_targetL = 0.82f;
    float m_targetR = 0.82f;
};
}
