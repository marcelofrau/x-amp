// Made from RadialSpectrumVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class RadialSpectrumVisualizer final : public IAudioVisualizer
{
public:
static constexpr float SmoothFactor = 0.3f;

static Arr<Color> GenerateBandColors()
{
            auto colors = Arr<Color>(AudioData::BandCount);
            for (int i = 0; i < AudioData::BandCount; i++)
                colors[i] = HslToRgb(240.0f - (float)i / (AudioData::BandCount - 1) * 240.0f, 0.85f, 0.55f);
            return colors;
        }

static Color HslToRgb(float h, float s, float l)
{
            h = Mod(h, 360.0f); if (h < 0.0f) h += 360.0f;
            float c = (1.0f - Math::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - Math::Abs(Mod((h / 60.0f), 2.0f) - 1.0f));
            float m = l - c / 2.0f;
            float r, g, b;
            if (h < 60) { r = c; g = x; b = 0; }
            else if (h < 120) { r = x; g = c; b = 0; }
            else if (h < 180) { r = 0; g = c; b = x; }
            else if (h < 240) { r = 0; g = x; b = c; }
            else if (h < 300) { r = x; g = 0; b = c; }
            else { r = c; g = 0; b = x; }
            return Color::FromArgb(255,
                (byte)Math::Clamp((r + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((g + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((b + m) * 255.0f, 0.0f, 255.0f));
        }

inline static Arr<Color> BandColors = GenerateBandColors();

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float bass = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            _smoothBass += (bass - _smoothBass) * 0.3f;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            for (int i = 0; i < AudioData::BandCount; i++)
            {
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * SmoothFactor;
                _smoothPeaks[i] += (data.BandPeaks[i] - _smoothPeaks[i]) * SmoothFactor;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 5, 5, 8));
            DrawPsychedelicBackground(ds);
            DrawRadialBars(ds);
            DrawPeaks(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawRadialBars(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float minDim = Math::Min(_width, _height);
            float innerRadius = minDim * 0.15f;
            float maxBarHeight = minDim * 0.30f;
            float barWidth = (2.0f * (float)Math::PI * innerRadius) / AudioData::BandCount * 0.6f;
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

            for (int i = 0; i < AudioData::BandCount; i++)
            {
                float angle = (float)i / AudioData::BandCount * 2.0f * (float)Math::PI - (float)Math::PI / 2.0f;
                float barHeight = Math::Max(1.0f, _smoothBands[i] * maxBarHeight);
                float cosA = (float)Math::Cos(angle), sinA = (float)Math::Sin(angle);
                float x1 = cx + cosA * innerRadius, y1 = cy + sinA * innerRadius;
                float x2 = cx + cosA * (innerRadius + barHeight), y2 = cy + sinA * (innerRadius + barHeight);
                ds.DrawLine(x1, y1, x2, y2, BandColors[i], barWidth, strokeStyle);
            }

            ds.DrawCircle(cx, cy, innerRadius - 2.0f, Color::FromArgb(80, 255, 255, 255), 1.5f);
        }

void DrawPeaks(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float minDim = Math::Min(_width, _height);
            float innerRadius = minDim * 0.15f;
            float maxBarHeight = minDim * 0.30f;

            for (int i = 0; i < AudioData::BandCount; i++)
            {
                float peak = _smoothPeaks[i];
                if (peak < 0.05f) continue;
                float angle = (float)i / AudioData::BandCount * 2.0f * (float)Math::PI - (float)Math::PI / 2.0f;
                float r = innerRadius + peak * maxBarHeight;
                float px = cx + (float)Math::Cos(angle) * r, py = cy + (float)Math::Sin(angle) * r;
                ds.FillCircle(px, py, 2.5f, Color::FromArgb(200, 255, 255, 255));
            }
        }

void DrawPsychedelicBackground(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float minDim = Math::Min(_width, _height);
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

            for (int ring = 1; ring <= 5; ring++)
            {
                float ringR = minDim * 0.08f * ring * (1.0f + _smoothBass * 0.3f);
                float hue = (Mod((ring * 0.12f + _time * 0.06f), 1.0f)) * 360.0f;
                Color c = HslToRgb(hue, 0.8f, 0.3f + _smoothBeat * 0.2f);
                byte a = (byte)Math::Clamp(30 + _smoothBeat * 40, 0, 255);
                ds.DrawCircle(cx, cy, ringR, Color::FromArgb(a, c.R, c.G, c.B), 1.5f);
            }

            int spokeCount = 16;
            float rotAngle = _time * 0.3f;
            for (int i = 0; i < spokeCount; i++)
            {
                float angle = (float)i / spokeCount * 2.0f * (float)Math::PI + rotAngle;
                float hue = (Mod(((float)i / spokeCount + _time * 0.05f), 1.0f)) * 360.0f;
                Color c = HslToRgb(hue, 0.7f, 0.35f);
                byte a = (byte)Math::Clamp(20 + _smoothBeat * 25, 0, 255);

                float len = minDim * 0.45f * (1.0f + _smoothBass * 0.2f);
                float x1 = cx + (float)Math::Cos(angle) * minDim * 0.06f;
                float y1 = cy + (float)Math::Sin(angle) * minDim * 0.06f;
                float x2 = cx + (float)Math::Cos(angle) * len;
                float y2 = cy + (float)Math::Sin(angle) * len;
                ds.DrawLine(x1, y1, x2, y2, Color::FromArgb(a, c.R, c.G, c.B), 1.2f, strokeStyle);
            }

            float glowR = minDim * 0.12f * (1.0f + _smoothBeat * 0.5f);
            float glowHue = (Mod((_time * 0.08f), 1.0f)) * 360.0f;
            Color glowC = HslToRgb(glowHue, 0.9f, 0.4f);
            byte glowA = (byte)Math::Clamp(15 + _smoothBeat * 30, 0, 255);
            ds.FillCircle(cx, cy, glowR, Color::FromArgb(glowA, glowC.R, glowC.G, glowC.B));
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.Rotation = 0.3f;
            pipeline.FeedbackOpacity = 0.48f;
            pipeline.FeedbackZoom = 1.002f;
            pipeline.FeedbackDecay = 0.0f;
            pipeline.SlideX = 0.0f;
            pipeline.SlideY = 0.0f;
            pipeline.BloomAmount = 0.07f;
            pipeline.BloomBlur = 3.0f;
            pipeline.BloomThreshold = 0.45f;
            pipeline.ScanlinesEnabled = true;
            pipeline.ScanlineIntensity = 0.06f;
            pipeline.ScanlineCount = 500.0f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
Arr<float> _smoothPeaks = Arr<float>(AudioData::BandCount);
float _smoothBeat{}, _smoothBass{};
};
}

std::unique_ptr<IAudioVisualizer> MakeRadialSpectrum()
{
    return std::make_unique<RadialSpectrumVisualizer>();
}
}
