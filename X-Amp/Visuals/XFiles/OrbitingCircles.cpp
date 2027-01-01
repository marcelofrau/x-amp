// Made from OrbitingCirclesVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class OrbitingCirclesVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int OrbitRings = 4;
static constexpr int CirclesPerRing = 8;

static Color HslToRgb(float h, float s, float l)
{
            h -= (float)Math::Floor(h); float hue = h * 360.0f;
            float c = (1.0f - Math::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - Math::Abs(Mod((hue / 60.0f), 2.0f) - 1.0f));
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
            _time = data.Time;

            float bass = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;

            for (int i = 0; i < AudioData::BandCount; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 2, 2, 5));
            DrawOrbits(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawOrbits(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float minDim = Math::Min(_width, _height);

            for (int ring = 0; ring < OrbitRings; ring++)
            {
                float ringRadius = minDim * (0.12f + ring * 0.08f);
                float ringAlpha = 20 + ring * 5;
                ds.DrawEllipse(cx, cy, ringRadius, ringRadius, Color::FromArgb((byte)ringAlpha, 80, 80, 120), 0.5f);
            }

            for (int ring = 0; ring < OrbitRings; ring++)
            {
                float ringRadius = minDim * (0.12f + ring * 0.08f);
                float speed = (0.3f + ring * 0.15f) * (1.0f + _smoothBeat * 0.5f);
                int bandOffset = ring * (AudioData::BandCount / OrbitRings);

                for (int c = 0; c < CirclesPerRing; c++)
                {
                    int bandIdx = Mod((bandOffset + c), AudioData::BandCount);
                    float bandLevel = _smoothBands[bandIdx];

                    float angle = _time * speed + (float)c / CirclesPerRing * 2.0f * (float)Math::PI;

                    float orbX = cx + (float)Math::Cos(angle) * ringRadius;
                    float orbY = cy + (float)Math::Sin(angle) * ringRadius;

                    float circleRadius = 3.0f + bandLevel * minDim * 0.06f;

                    float hue = Mod(((float)ring / OrbitRings + (float)c / CirclesPerRing * 0.2f + _time * 0.04f), 1.0f);
                    float sat = 0.75f + _smoothBeat * 0.25f;
                    float lum = 0.4f + bandLevel * 0.4f;

                    Color circleColor = HslToRgb(hue, sat, lum);

                    float glowRadius = circleRadius * 2.2f;
                    byte glowAlpha = (byte)Math::Min(255, (int)(12 + bandLevel * 18));
                    ds.FillEllipse(orbX, orbY, glowRadius, glowRadius, Color::FromArgb(glowAlpha, circleColor.R, circleColor.G, circleColor.B));

                    float hazeRadius = circleRadius * 3.5f;
                    byte hazeAlpha = (byte)Math::Min(255, (int)(4 + bandLevel * 6));
                    ds.FillEllipse(orbX, orbY, hazeRadius, hazeRadius, Color::FromArgb(hazeAlpha, circleColor.R, circleColor.G, circleColor.B));

                    byte mainAlpha = (byte)Math::Min(255, (int)(180 + bandLevel * 75));
                    ds.FillEllipse(orbX, orbY, circleRadius, circleRadius, Color::FromArgb(mainAlpha, circleColor.R, circleColor.G, circleColor.B));

                    if (bandLevel > 0.4f)
                    {
                        float coreRadius = circleRadius * 0.35f;
                        byte coreAlpha = (byte)Math::Min(255, (int)(200 * bandLevel));
                        ds.FillEllipse(orbX, orbY, coreRadius, coreRadius, Color::FromArgb(coreAlpha, 255, 255, 220));
                    }

                    if (bandLevel > 0.5f)
                    {
                        float flareSz = circleRadius * 2.5f * bandLevel;
                        byte flareA = (byte)Math::Min(255, (int)(20 * bandLevel));
                        auto fStyle = AudioVisualizerBase::RoundCapStroke;
                        Color fColor = Color::FromArgb(flareA, circleColor.R, circleColor.G, circleColor.B);
                        ds.DrawLine(orbX - flareSz, orbY, orbX + flareSz, orbY, fColor, 0.8f, fStyle);
                        ds.DrawLine(orbX, orbY - flareSz, orbX, orbY + flareSz, fColor, 0.8f, fStyle);
                    }

                    if (bandLevel > 0.2f)
                    {
                        byte lineAlpha = (byte)Math::Min(255, (int)(40 * bandLevel));
                        ds.DrawLine(cx, cy, orbX, orbY, Color::FromArgb(lineAlpha, circleColor.R, circleColor.G, circleColor.B), 0.5f);
                    }
                }
            }

            float centerRadius = 6.0f + _smoothBeat * 10.0f;
            float centerHue = Mod((_time * 0.1f), 1.0f);
            Color centerColor = HslToRgb(centerHue, 1.0f, 0.7f + _smoothBeat * 0.3f);

            ds.FillEllipse(cx, cy, centerRadius * 4.0f, centerRadius * 4.0f, Color::FromArgb(4, centerColor.R, centerColor.G, centerColor.B));

            ds.FillEllipse(cx, cy, centerRadius * 2.0f, centerRadius * 2.0f, Color::FromArgb(8, centerColor.R, centerColor.G, centerColor.B));

            ds.FillEllipse(cx, cy, centerRadius, centerRadius, centerColor);

            ds.FillEllipse(cx, cy, centerRadius * 0.3f, centerRadius * 0.3f, Colors::White);

            float flareLen = centerRadius * 3.0f * (1.0f + _smoothBeat * 0.4f);
            byte flareAlpha = (byte)Math::Min(255, (int)(30 + _smoothBeat * 40));
            auto flareStyle = AudioVisualizerBase::RoundCapStroke;
            Color flareColor = Color::FromArgb(flareAlpha, centerColor.R, centerColor.G, centerColor.B);
            ds.DrawLine(cx - flareLen, cy, cx + flareLen, cy, flareColor, 1.0f, flareStyle);
            ds.DrawLine(cx, cy - flareLen, cx, cy + flareLen, flareColor, 1.0f, flareStyle);
            float flareLen2 = flareLen * 0.7f;
            ds.DrawLine(cx - flareLen2, cy - flareLen2, cx + flareLen2, cy + flareLen2, Color::FromArgb((byte)(flareAlpha / 3), centerColor.R, centerColor.G, centerColor.B), 0.7f, flareStyle);
            ds.DrawLine(cx + flareLen2, cy - flareLen2, cx - flareLen2, cy + flareLen2, Color::FromArgb((byte)(flareAlpha / 3), centerColor.R, centerColor.G, centerColor.B), 0.7f, flareStyle);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.BloomAmount = 0.01f;
            pipeline.BloomBlur = 1.5f;
            pipeline.BloomThreshold = 0.7f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{};
};
}

std::unique_ptr<IAudioVisualizer> MakeOrbitingCircles()
{
    return std::make_unique<OrbitingCirclesVisualizer>();
}
}
