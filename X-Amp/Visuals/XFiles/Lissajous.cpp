// Made from LissajousVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class LissajousVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int CurvePoints = 512;
static constexpr int CurveLayers = 5;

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
            float bass = 0, mid = 0, treble = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 2, 2, 5));
            DrawLissajous(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawLissajous(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float minDim = Math::Min(_width, _height);
            float baseRadius = minDim * 0.32f;

            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

            for (int layer = 0; layer < CurveLayers; layer++)
            {
                float layerT = (float)layer / CurveLayers;

                float freqX = 2.0f + _smoothBass * 3.0f + layer * 0.5f;
                float freqY = 3.0f + _smoothMid * 2.0f + layer * 0.3f;
                float phaseShift = _time * 0.3f + layer * 0.7f;
                float radius = baseRadius * (0.4f + layerT * 0.6f) * (1.0f + _smoothBeat * 0.2f);

                float hue = Mod((layerT * 0.3f + _time * 0.05f), 1.0f);
                float sat = 0.8f + _smoothBeat * 0.2f;
                float lum = 0.35f + layerT * 0.2f + _smoothBeat * 0.1f;
                Color curveColor = HslToRgb(hue, sat, lum);

                float thickness = 1.5f + (1.0f - layerT) * 3.0f + _smoothBeat * 2.0f;
                byte alpha = (byte)Math::Min(255, (int)(200 * (1.0f - layerT * 0.5f)));

                { auto builder = CanvasPathBuilder(ds);
                    bool first = true;
                    for (int i = 0; i <= CurvePoints; i++)
                    {
                        float t = (float)i / CurvePoints * 2.0f * (float)Math::PI;
                        float x = (float)Math::Sin(freqX * t + phaseShift);
                        float y = (float)Math::Sin(freqY * t);
                        float audioMod = 1.0f + _smoothBass * 0.3f * (float)Math::Sin(t * 3.0f + _time);
                        x *= radius * audioMod;
                        y *= radius * audioMod;
                        float screenX = cx + x, screenY = cy + y;

                        if (first)
                        {
                            builder.BeginFigure(screenX, screenY);
                            first = false;
                        }
                        else
                        {
                            builder.AddLine(screenX, screenY);
                        }
                    }
                    builder.EndFigure(CanvasFigureLoop::Open);

                    { auto path = CanvasGeometry::CreatePath(builder);
                        ds.DrawGeometry(path, Color::FromArgb(alpha, curveColor.R, curveColor.G, curveColor.B), thickness, strokeStyle);
                    }
                }
            }

            float dotRadius = 4.0f + _smoothBeat * 6.0f;
            float dotHue = Mod((_time * 0.15f), 1.0f);
            ds.FillCircle(cx, cy, dotRadius, HslToRgb(dotHue, 1.0f, 0.8f));
            ds.FillCircle(cx, cy, dotRadius * 0.3f, Colors::White);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
};
}

std::unique_ptr<IAudioVisualizer> MakeLissajous()
{
    return std::make_unique<LissajousVisualizer>();
}
}
