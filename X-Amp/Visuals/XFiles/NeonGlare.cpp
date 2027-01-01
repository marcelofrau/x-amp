// Made from NeonGlareVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class NeonGlareVisualizer final : public IAudioVisualizer
{
public:
static constexpr float SmoothFactor = 0.35f;
static constexpr int BarCount = 32;
static constexpr float BarGapRatio = 0.15f;
static constexpr float GlowWidthMul = 1.5f;
static constexpr float GlowAlphaMul = 0.06f;
static constexpr float BeatFlareDecay = 0.88f;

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
            return Color::FromArgb(255, (byte)((r + m) * 255), (byte)((g + m) * 255), (byte)((b + m) * 255));
        }

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            _beatFlash *= BeatFlareDecay;

            float subBass = 0;
            for (int i = 0; i < 3; i++) subBass += data.BandLevels[i];
            _smoothSubBass += (subBass / 3.0f - _smoothSubBass) * 0.25f;

            if (data.Beat > 0.7f) _beatFlash = Math::Min(1.0f, _beatFlash + data.Beat * 0.6f);

            for (int i = 0; i < AudioData::BandCount; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * SmoothFactor;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            float bgPulse = 0.5f + _smoothSubBass * 0.5f;
            byte bgB = (byte)(12 + bgPulse * 15);
            byte bgR = (byte)(5 + bgPulse * 8);
            ds.Clear(Color::FromArgb(255, bgR, 5, bgB));

            float barAreaWidth = _width * 0.88f;
            float startX = (_width - barAreaWidth) * 0.5f;
            float maxBarHeight = _height * 0.65f;
            float barWidth = barAreaWidth / BarCount * (1.0f - BarGapRatio);
            float gap = barAreaWidth / BarCount * BarGapRatio;
            float bottomY = _height * 0.82f;

            for (int i = 0; i < BarCount; i++)
            {
                int bandIdx = (int)((float)i / BarCount * AudioData::BandCount);
                bandIdx = Math::Min(bandIdx, AudioData::BandCount - 1);
                float level = _smoothBands[bandIdx];
                float barH = Math::Max(2.0f, level * maxBarHeight);
                float x = startX + i * (barWidth + gap);
                float barT = (float)i / (BarCount - 1);

                Color barColor = HslToRgb(300.0f - barT * 180.0f, 0.85f + _smoothBeat * 0.1f, 0.4f + level * 0.15f);

                Color glowColor = Color::FromArgb(
                    (byte)(barColor.A * GlowAlphaMul),
                    barColor.R, barColor.G, barColor.B);
                float glowW = barWidth * GlowWidthMul;
                float glowX = x - (glowW - barWidth) * 0.5f;
                ds.FillRectangle(glowX, bottomY - barH - 4.0f, glowW, barH + 8.0f, glowColor);

                ds.FillRectangle(x, bottomY - barH, barWidth, barH, barColor);

                Color topColor = Color::FromArgb(200,
                    (byte)Math::Min(255, (int)(barColor.R * 1.2f)),
                    (byte)Math::Min(255, (int)(barColor.G * 1.2f)),
                    (byte)Math::Min(255, (int)(barColor.B * 1.2f)));
                ds.FillRectangle(x, bottomY - barH, barWidth, 3.0f, topColor);
            }

            if (_beatFlash > 0.05f)
            {
                DrawLensFlare(ds, _width * 0.5f, bottomY - maxBarHeight * 0.5f, _beatFlash);
            }

            ds.DrawLine(startX - 10.0f, bottomY, startX + barAreaWidth + 10.0f, bottomY, Color::FromArgb(60, 0, 255, 255), 1.5f);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawLensFlare(CanvasDrawingSession ds, float cx, float cy, float intensity)
{
            float radius = 60.0f * intensity;
            Color flareColor = Color::FromArgb((byte)(intensity * 25), 255, 200, 255);
            ds.FillEllipse(cx, cy, radius, radius, flareColor);

            float lineLen = radius * 1.5f;
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;
            int lineCount = 8;
            for (int i = 0; i < lineCount; i++)
            {
                float angle = (float)i / lineCount * 2.0f * (float)Math::PI;
                float ex = cx + (float)Math::Cos(angle) * lineLen;
                float ey = cy + (float)Math::Sin(angle) * lineLen;
                byte a = (byte)(intensity * 30);
                ds.DrawLine(cx, cy, ex, ey, Color::FromArgb(a, 255, 200, 255), 1.0f, strokeStyle);
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.BloomAmount = 0.003f;
            pipeline.BloomBlur = 0.5f;
            pipeline.BloomThreshold = 0.8f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBeat{};
float _smoothSubBass{};
float _beatFlash{};
};
}

std::unique_ptr<IAudioVisualizer> MakeNeonGlare()
{
    return std::make_unique<NeonGlareVisualizer>();
}
}
