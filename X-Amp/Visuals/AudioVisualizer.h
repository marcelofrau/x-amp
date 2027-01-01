#pragma once

#include "Canvas.h"

namespace XAmp::Visuals
{
// What an X-Files visualizer hears each frame, in X-Files' own layout.
struct AudioData
{
    static constexpr int BandCount = 26;
    static constexpr int FftBinCount = 1024;

    Arr<float> BandLevels;
    Arr<float> BandPeaks;
    Arr<float> Magnitudes;
    Arr<float> Waveform;
    int WaveformCount = 0;
    float Beat = 0.0f;
    float Time = 0.0f;
};

class PostProcessPipeline;

class IAudioVisualizer
{
public:
    virtual ~IAudioVisualizer() = default;
    virtual void Initialize(CanvasDevice device) = 0;
    virtual void Resize(float width, float height) = 0;
    virtual void Update(AudioData data, TimeSpan elapsed) = 0;
    virtual void Draw(CanvasDrawingSession ds) = 0;
    virtual void ConfigurePipeline(PostProcessPipeline& pipeline) = 0;
    virtual void Dispose() = 0;
};
}
