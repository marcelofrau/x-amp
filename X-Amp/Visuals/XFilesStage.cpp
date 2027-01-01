#include "XFilesStage.h"

#include "XFiles/PostProcessPipeline.h"

namespace XAmp::Visuals
{
XFilesStage::XFilesStage(std::unique_ptr<IAudioVisualizer> visual)
    : m_visual(std::move(visual)), m_pipeline(std::make_unique<PostProcessPipeline>())
{
    m_visual->Initialize(CanvasDevice(true));
}

XFilesStage::~XFilesStage()
{
    m_visual->Dispose();
    m_pipeline->Dispose();
}

void XFilesStage::Render(const VisualFrame& frame)
{
    const CanvasRenderTarget& target = frame.target;
    const auto size = target.Size;
    const float dpi = target.Dpi;
    const auto width = static_cast<float>(size.Width);
    const auto height = static_cast<float>(size.Height);
    if (width != m_width || height != m_height)
    {
        m_width = width;
        m_height = height;
        m_pipeline->Initialize(CanvasDevice(true), dpi);
        m_visual->Resize(width, height);
        m_pipeline->Resize(width, height, dpi);
    }

    // Win2D's animated canvas moves on in steps of a sixtieth, whatever the display does.
    constexpr float step = 1.0f / 60.0f;
    m_behind = std::min(m_behind + frame.deltaSeconds, step * 4.0f);
    while (m_behind >= step * 0.9f)
    {
        m_behind -= step;
        m_elapsed += step;
        const AudioData data = m_audio.Data(m_elapsed);
        m_visual->Update(data, TimeSpan{ step });
        float bass = 0.0f;
        for (int i = 0; i < 6; ++i)
            bass += data.BandLevels[i];
        m_bass = std::min(1.0f, bass / 6.0f);
        m_beat = data.Beat;
    }

    const auto ds = target.CreateDrawingSession();
    ds.Clear(Colors::Black);
    m_visual->ConfigurePipeline(*m_pipeline);
    m_pipeline->Draw(ds, [this](CanvasDrawingSession scene) { m_visual->Draw(scene); }, m_bass, m_beat);
}
}
