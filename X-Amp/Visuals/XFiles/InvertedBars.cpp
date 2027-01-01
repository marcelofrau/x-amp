// Made from InvertedBarsVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class InvertedBarsVisualizer final : public IAudioVisualizer
{
public:
static constexpr int Cols = 16;
static constexpr int Rows = 12;
static constexpr float AudioSmooth = 0.18f;

static Color HslToRgb(float h, float s, float l)
{
            h -= MathF::Floor(h); float hue = h * 360.0f;
            float c = (1.0f - MathF::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - MathF::Abs(Mod((hue / 60.0f), 2.0f) - 1.0f));
            float m = l - c / 2.0f;
            float r, g, b;
            if (hue < 60) { r = c; g = x; b = 0; }
            else if (hue < 120) { r = x; g = c; b = 0; }
            else if (hue < 180) { r = 0; g = c; b = x; }
            else if (hue < 240) { r = 0; g = x; b = c; }
            else if (hue < 300) { r = x; g = 0; b = c; }
            else { r = c; g = 0; b = x; }
            return Color::FromArgb(255, (byte)((r + m) * 255), (byte)((g + m) * 255), (byte)((b + m) * 255));
        }

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;
            _time = data.Time;
            float dt = (float)elapsed.TotalSeconds;

            float bass = 0.0f, avg = 0.0f;
            int halfBands = Math::Min(6, data.BandLevels.Length);
            for (int i = 0; i < halfBands; i++) bass += data.BandLevels[i];
            bass /= halfBands;
            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
                avg += data.BandLevels[i];
            avg /= AudioData::BandCount;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;
            _smoothAvg += (avg - _smoothAvg) * AudioSmooth;

            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            float margin = _width * 0.04f;
            float areaW = _width - margin * 2.0f;
            float areaH = _height - margin * 2.0f;
            float tileW = areaW / Cols;
            float tileH = areaH / Rows;
            float gap = Math::Min(tileW, tileH) * 0.1f;
            float beatPulse = 1.0f + _smoothBeat * 0.2f;
            float hueOffset = Mod((_time * 0.025f), 1.0f);

            for (int c = 0; c < Cols; c++)
            {
                float bandCenter = (float)c / Cols * AudioData::BandCount;
                int b0 = (int)bandCenter;
                int b1 = Math::Min(b0 + 1, AudioData::BandCount - 1);
                float bf = bandCenter - b0;
                float bandVal = _smoothBands[b0] * (1.0f - bf) + _smoothBands[b1] * bf;

                for (int r = 0; r < Rows; r++)
                {
                    float threshold = (float)r / Rows;
                    float intensity = (bandVal - threshold) * 2.5f;
                    intensity = Math::Max(0.0f, Math::Min(1.0f, intensity * beatPulse));

                    float x = margin + c * tileW;
                    float y = margin + r * tileH;
                    float pw = tileW - gap;
                    float ph = tileH - gap;
                    float scale = 0.25f + intensity * 0.75f;
                    float sw = pw * scale;
                    float sh = ph * scale;
                    float sx = x + (pw - sw) * 0.5f;
                    float sy = y + (ph - sh) * 0.5f;

                    float hue = Mod((hueOffset + (float)c / Cols * 0.55f), 1.0f);
                    float sat = 0.65f + intensity * 0.35f;
                    float light = 0.08f + intensity * 0.75f;
                    auto color = HslToRgb(hue, sat, light);

                    byte a = (byte)(160 + (int)(intensity * 95));
                    ds.FillRectangle(sx, sy, sw, sh, Color::FromArgb(a, color.R, color.G, color.B));
                }
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.06f;
            pipeline.FeedbackZoom = 1.0002f;
            pipeline.BloomAmount = 0.3f;
            pipeline.BloomBlur = 2.0f;
            pipeline.BloomThreshold = 0.25f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{}, _smoothAvg{};
};
}

std::unique_ptr<IAudioVisualizer> MakeInvertedBars()
{
    return std::make_unique<InvertedBarsVisualizer>();
}
}
