// Made from Xbox360BootVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class Xbox360BootVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.18f;
static constexpr int RayCount = 36;
static constexpr int WaveformPoints = 120;
static constexpr int RingCount = 4;
static constexpr int VuBarCount = 10;

struct RingPulse
{
float Phase{}, Speed{}, MaxRadius{}, Width{};
};

void Initialize(CanvasDevice device) override
{
            _device = device;
            for (int i = 0; i < RingCount; i++)
            {
                _rings[i] = RingPulse{ .Phase = (float)i / RingCount, .Speed = 0.3f + i * 0.08f, .MaxRadius = 0.4f + i * 0.2f, .Width = 1.5f + i * 1.0f };
            }
        }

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

            _waveform = data.Waveform;
            _waveformCount = data.WaveformCount;

            for (int i = 0; i < RingCount; i++)
            {
                _rings[i].Phase += _rings[i].Speed * dt * (1.0f + _smoothBeat * 0.5f);
                if (_rings[i].Phase > 1.0f) _rings[i].Phase -= 1.0f;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            _cx = _width * 0.5f;
            _cy = _height * 0.5f;
            _radius = Math::Min(_width, _height) * 0.15f;

            DrawBackground(ds);
            DrawGlowRings(ds);
            DrawRays(ds);
            DrawSphereGlow(ds);
            DrawSphere(ds);
            DrawVuMeter(ds);
            DrawWaveformRing(ds);
        }

void DrawBackground(CanvasDrawingSession ds)
{
            float beatFlash = _smoothBeat > 0.3f ? _smoothBeat * 0.15f : 0.0f;
            float energy = 0.6f + _smoothAvg * 0.4f;
            if (_bgBrush == nullptr && _device != nullptr)
            {
                _bgBrush = CanvasLinearGradientBrush(_device,
                    Color::FromArgb(255, 25, 70, 18),
                    Color::FromArgb(255, 5, 20, 3));
            }
            if (_bgBrush != nullptr)
            {
                _bgBrush.StartPoint = Vector2(0, 0);
                _bgBrush.EndPoint = Vector2(0, _height);
                _bgBrush.Opacity = Math::Clamp(energy + beatFlash * 0.4f, 0.35f, 1.0f);
                ds.Clear(Color::FromArgb(255, 2, 8, 2));
                ds.FillRectangle(0, 0, _width, _height, _bgBrush);
            }
            else
            {
                ds.Clear(Color::FromArgb(255, 5, 20, 3));
            }

            float glowR = _radius * 3.0f * (1.0f + _smoothBass * 0.4f + _smoothBeat * 0.3f);
            byte glowA = (byte)Math::Clamp((int)(30 + _smoothBeat * 60 + _smoothBass * 30), 0, 200);
            ds.FillCircle(_cx, _cy, glowR, Color::FromArgb(glowA, 30, 180, 30));
        }

void DrawGlowRings(CanvasDrawingSession ds)
{
            for (int i = 0; i < RingCount; i++)
            {
                auto r = _rings[i];
                float progress = r.Phase;
                float ringR = _radius * r.MaxRadius * (0.6f + progress * 0.4f) * (1.0f + _smoothBass * 0.2f);
                float alpha = (1.0f - progress) * (0.4f + _smoothBeat * 0.3f);
                if (alpha < 0.01f) continue;

                float thickness = r.Width * (1.0f + _smoothBeat * 1.5f);
                byte a = (byte)(alpha * 180);
                ds.DrawCircle(_cx, _cy, ringR, Color::FromArgb(a, 100, 255, 100), thickness);
            }
        }

void DrawRays(CanvasDrawingSession ds)
{
            float rayLength = _radius * 3.5f * (1.0f + _smoothBass * 0.3f);
            float rotation = _time * 0.3f;
            float beatFlash = _smoothBeat > 0.3f ? _smoothBeat : 0.0f;

            for (int i = 0; i < RayCount; i++)
            {
                float angle = (float)i / RayCount * MathF::PI * 2.0f + rotation;
                float bandIdx = (float)i / RayCount * AudioData::BandCount;
                int b0 = (int)bandIdx;
                int b1 = Math::Min(b0 + 1, AudioData::BandCount - 1);
                float bandT = bandIdx - b0;
                float bandVal = _smoothBands[b0] * (1.0f - bandT) + _smoothBands[b1] * bandT;

                float varLen = rayLength * (0.4f + bandVal * 1.2f + beatFlash * 0.5f);
                float baseAlpha = 0.15f + bandVal * 0.5f + beatFlash * 0.3f;
                byte a = (byte)Math::Clamp(baseAlpha * 200.0f, 0.0f, 255.0f);

                float sin = MathF::Sin(angle);
                float cos = MathF::Cos(angle);
                float thickness = 1.0f + bandVal * 2.0f + beatFlash * 1.0f;

                ds.DrawLine(
                    _cx, _cy,
                    _cx + cos * varLen, _cy + sin * varLen,
                    Color::FromArgb(a, 120, 255, 120), thickness);
            }
        }

void DrawSphereGlow(CanvasDrawingSession ds)
{
            float pulseR = _radius * (1.4f + _smoothBass * 0.5f + _smoothBeat * 0.4f);
            byte alpha = (byte)Math::Clamp(40 + _smoothBeat * 60 + _smoothBass * 30, 0, 255);
            ds.FillCircle(_cx, _cy, pulseR, Color::FromArgb(alpha, 180, 255, 180));

            float innerR = _radius * 1.1f;
            byte innerA = (byte)Math::Clamp(60 + _smoothBeat * 50, 0, 255);
            ds.FillCircle(_cx, _cy, innerR, Color::FromArgb(innerA, 220, 255, 220));
        }

void DrawSphere(CanvasDrawingSession ds)
{
            float r = _radius * (1.0f + _smoothBass * 0.15f + _smoothBeat * 0.10f);
            float pr = r / _radius;
            float cx = _cx, cy = _cy;

            float shadowOff = r * 0.08f;
            ds.FillCircle(cx + shadowOff, cy + shadowOff * 0.5f, r, Color::FromArgb((byte)(50 * pr), 0, 0, 0));

            ds.FillCircle(cx, cy, r, Color::FromArgb(255, 190, 210, 200));

            byte hiA = (byte)(180 * pr);
            ds.FillEllipse(cx - r * 0.3f, cy - r * 0.35f,
                r * 0.5f, r * 0.3f, Color::FromArgb(hiA, 255, 255, 255));

            ds.FillEllipse(cx - r * 0.25f, cy - r * 0.30f,
                r * 0.7f, r * 0.45f, Color::FromArgb((byte)(35 * pr), 255, 255, 255));

            byte edgeA = (byte)(90 * pr);
            ds.DrawCircle(cx, cy, r, Color::FromArgb(edgeA, 160, 190, 180), 1.5f);
        }

void DrawVuMeter(CanvasDrawingSession ds)
{
            float r = _radius * 0.55f;
            float cx = _cx, cy = _cy;
            float totalW = r * 1.6f;
            float barW = totalW / VuBarCount;
            float startX = cx - totalW * 0.5f;
            float baseY = cy;

            for (int i = 0; i < VuBarCount; i++)
            {
                int bandIdx = (i * AudioData::BandCount) / VuBarCount;
                bandIdx = Math::Min(bandIdx, AudioData::BandCount - 1);
                float level = _smoothBands[bandIdx];
                float height = 2.0f + level * r * 1.2f;
                float x = startX + i * barW;
                byte green = (byte)Math::Clamp(80 + level * 175 + _smoothBeat * 40, 0, 255);
                byte alpha = (byte)Math::Clamp(160 + level * 80 + _smoothBeat * 15, 0, 255);
                ds.FillRectangle(x, baseY - height * 0.5f, barW - 1, height,
                    Color::FromArgb(alpha, 20, green, 30));
                ds.DrawRectangle(x, baseY - height * 0.5f, barW - 1, height,
                    Color::FromArgb((byte)(alpha * 0.6f), 200, 255, 200), 0.5f);
            }
        }

void DrawWaveformRing(CanvasDrawingSession ds)
{
            if (_waveform == nullptr || _waveformCount <= 1) return;

            float r = _radius * 2.2f * (1.0f + _smoothBass * 0.15f);
            float waveScale = r * 0.25f;
            int step = Math::Max(1, _waveformCount / WaveformPoints);
            byte alpha = (byte)(80 + _smoothBeat * 60);
            float rotation = _time * 0.2f;
            float beatThick = 1.5f + _smoothBeat * 2.0f;

            float prevX = 0.0f, prevY = 0.0f;
            bool first = true;

            for (int i = 0; i <= _waveformCount; i += step)
            {
                int idx = Math::Min(i, _waveformCount - 1);
                float t = (float)idx / _waveformCount;
                float angle = t * MathF::PI * 2.0f + rotation;
                float waveVal = _waveform[idx] * waveScale;
                float x = _cx + (r + waveVal) * MathF::Cos(angle);
                float y = _cy + (r + waveVal) * MathF::Sin(angle);

                if (!first)
                {
                    float bandT = t * AudioData::BandCount;
                    int b0 = (int)bandT;
                    int b1 = Math::Min(b0 + 1, AudioData::BandCount - 1);
                    float bf = bandT - b0;
                    float bandVal = _smoothBands[b0] * (1.0f - bf) + _smoothBands[b1] * bf;

                    byte ca = (byte)Math::Clamp(alpha * (0.5f + bandVal * 0.8f), 0, 255);
                    byte cg = (byte)Math::Clamp(150 + (int)(bandVal * 105), 0, 255);
                    ds.DrawLine(prevX, prevY, x, y,
                        Color::FromArgb(ca, 80, cg, 80), beatThick);
                }
                else first = false;
                prevX = x; prevY = y;
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{
            _bgBrush.Dispose();
            _bgBrush = nullptr;
            _device = nullptr;
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.08f;
            pipeline.FeedbackZoom = 1.0004f;
            pipeline.BloomAmount = 0.15f;
            pipeline.BloomBlur = 3.0f;
            pipeline.BloomThreshold = 0.35f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
CanvasLinearGradientBrush _bgBrush{};
float _width{}, _height{}, _time{};
float _cx{}, _cy{}, _radius{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{}, _smoothAvg{};
Arr<float> _waveform{};
int _waveformCount{};
Arr<RingPulse> _rings = Arr<RingPulse>(RingCount);
};
}

std::unique_ptr<IAudioVisualizer> MakeXbox360Boot()
{
    return std::make_unique<Xbox360BootVisualizer>();
}
}
