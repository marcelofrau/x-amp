#pragma once

#include "AudioVisualizer.h"

namespace XAmp::Visuals
{
// X-Files' own analysis (AudioLevelService.cs): its bands, peaks and beat, at its own pace of
// one analysis every 4800 samples, which the visualizers' easing was tuned against.
class XFilesAudio
{
public:
    explicit XFilesAudio(int sampleRate = 48000);

    void Push(const float* left, const float* right, std::size_t count);
    void Clear();
    [[nodiscard]] AudioData Data(float time) const;

private:
    static constexpr int kFft = 2048;
    static constexpr int kQuantum = 4800;

    void Analyze();

    int m_sampleRate;
    int m_held = 0;
    Arr<float> m_bands;
    Arr<float> m_peaks;
    Arr<float> m_hold;
    Arr<float> m_magnitudes;
    Arr<float> m_wave;
    std::array<float, kFft> m_quantum{};
    std::array<float, kFft> m_re{};
    std::array<float, kFft> m_im{};
    std::array<int, AudioData::BandCount> m_binStart{};
    std::array<int, AudioData::BandCount> m_binEnd{};
    float m_energy = 0.0f;
    float m_beat = 0.0f;
};
}
