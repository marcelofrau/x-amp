#pragma once

#include "Visual.h"
#include "XFilesAudio.h"

#include <string_view>

namespace XAmp::Visuals
{
// One X-Files visualizer on its canvas: audio in, a finished picture out.
class XFilesStage final : public Visual
{
public:
    explicit XFilesStage(std::unique_ptr<IAudioVisualizer> visual);
    ~XFilesStage() override;

    void Push(const float* left, const float* right, std::size_t count) override { m_audio.Push(left, right, count); }
    void Render(const VisualFrame& frame) override;

private:
    std::unique_ptr<IAudioVisualizer> m_visual;
    std::unique_ptr<PostProcessPipeline> m_pipeline;
    XFilesAudio m_audio;
    float m_width = 0.0f;
    float m_height = 0.0f;
    float m_behind = 0.0f;
    float m_elapsed = 0.0f;
    float m_bass = 0.0f;
    float m_beat = 0.0f;
};
}
