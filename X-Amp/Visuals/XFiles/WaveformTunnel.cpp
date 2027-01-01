// Made from WaveformTunnelVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class WaveformTunnelVisualizer final : public IAudioVisualizer
{
public:
static constexpr int RingCount = 24;
static constexpr int PointsPerRing = 56;
static constexpr float TunnelMaxZ = 1200.0f;
static constexpr float TunnelSpeed = 450.0f;
static constexpr int ParticleCount = 180;
static constexpr float AudioSmooth = 0.18f;

struct TunnelParticle
{
float X{}, Y{}, Z{};
float Angle{};
float Radius{};
float Speed{};
float BaseHue{};
float Size{};
};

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
            return Color::FromArgb(255,
                (byte)Math::Clamp((r + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((g + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((b + m) * 255.0f, 0.0f, 255.0f));
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            for (int i = 0; i <= PointsPerRing; i++)
            {
                float a = (float)i / PointsPerRing * MathF::PI * 2.0f;
                _ringCos[i] = MathF::Cos(a);
                _ringSin[i] = MathF::Sin(a);
                _ringBand[i] = Mod((int)((float)(Mod(i, PointsPerRing)) / PointsPerRing * AudioData::BandCount), AudioData::BandCount);
            }
            InitParticles();
        }

void InitParticles()
{
            for (int i = 0; i < ParticleCount; i++)
            {
                float angle = (float)(_rand.NextDouble() * Math::PI * 2);
                float radius = 80.0f + (float)_rand.NextDouble() * 320.0f;

                _particles[i] = [&] { auto _o = TunnelParticle{}; _o.Angle = angle; _o.Radius = radius; _o.X = MathF::Cos(angle) * radius; _o.Y = MathF::Sin(angle) * radius; _o.Z = (float)_rand.NextDouble() * TunnelMaxZ; _o.Speed = 300.0f + (float)_rand.NextDouble() * 500.0f; _o.BaseHue = (float)_rand.NextDouble(); _o.Size = 2.0f + (float)_rand.NextDouble() * 3.5f; return _o; }();
            }
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;

            _time = data.Time;
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.1f);

            float bass = 0, treble = 0;
            int bassBands = Math::Min(4, data.BandLevels.Length);
            for (int i = 0; i < bassBands; i++) bass += data.BandLevels[i];
            bass /= Math::Max(1, bassBands);

            int trebleStart = Math::Max(0, data.BandLevels.Length - 6);
            for (int i = trebleStart; i < data.BandLevels.Length; i++) treble += data.BandLevels[i];
            treble /= Math::Max(1, data.BandLevels.Length - trebleStart);

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;

            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;

            float ringSpacing = TunnelMaxZ / RingCount;
            float currentSpeed = TunnelSpeed + _smoothBass * 580.0f + _smoothBeat * 340.0f;
            _zOffset = Mod((_zOffset + currentSpeed * dt), ringSpacing);

            for (int i = 0; i < ParticleCount; i++)
            {
                _particles[i].Z -= (_particles[i].Speed + currentSpeed * 0.5f) * dt;
                _particles[i].Angle += (0.4f + _smoothBass * 0.8f) * dt;
                _particles[i].X = MathF::Cos(_particles[i].Angle) * _particles[i].Radius;
                _particles[i].Y = MathF::Sin(_particles[i].Angle) * _particles[i].Radius;

                if (_particles[i].Z <= 10.0f)
                {
                    _particles[i].Z += TunnelMaxZ;
                    _particles[i].Angle = (float)(_rand.NextDouble() * Math::PI * 2);
                    _particles[i].Radius = 70.0f + (float)_rand.NextDouble() * 320.0f;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            ds.Clear(Color::FromArgb(255, 2, 1, 8));

            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float fov = Math::Min(_width, _height) * 0.65f;

            DrawTunnelRings(ds, cx, cy, fov);
            DrawTunnelParticles(ds, cx, cy, fov);
        }

void DrawTunnelRings(CanvasDrawingSession ds, float cx, float cy, float fov)
{
            float ringSpacing = TunnelMaxZ / RingCount;
            float baseRadius = 210.0f + _smoothBass * 45.0f;

            for (int r = RingCount - 1; r >= 0; r--)
            {
                float z = (r + 1) * ringSpacing - _zOffset;
                if (z <= 12.0f) continue;

                float invZ = 1.0f / z;
                float fog = Math::Clamp(1.0f - (z / TunnelMaxZ), 0.05f, 1.0f);
                float ringRotation = _time * 0.6f + z * 0.003f;
                float cosRot = MathF::Cos(ringRotation);
                float sinRot = MathF::Sin(ringRotation);

                float ringRadius = baseRadius + MathF::Sin(z * 0.01f - _time * 3.0f) * 20.0f;
                float hue = Mod((0.55f + (z / TunnelMaxZ) * 0.35f + _time * 0.05f), 1.0f);
                Color ringColor = HslToRgb(hue, 0.90f, (0.35f + _smoothBeat * 0.25f) * fog);
                Color glowColor = Color::FromArgb((byte)Math::Clamp(110.0f * fog, 0.0f, 255.0f), ringColor.R, ringColor.G, ringColor.B);
                float lineThickness = Math::Max(1.0f, (3.2f * fov * invZ) * fog);
                float scale = fov * invZ;

                float prevX = 0.0f, prevY = 0.0f;
                for (int i = 0; i <= PointsPerRing; i++)
                {
                    float ca = _ringCos[i] * cosRot - _ringSin[i] * sinRot;
                    float sa = _ringSin[i] * cosRot + _ringCos[i] * sinRot;
                    float angle = (float)i / PointsPerRing * MathF::PI * 2.0f + ringRotation;
                    float waveDeform = MathF::Sin(angle * 8.0f + _time * 4.0f) * 12.0f * _smoothTreble;
                    float rDist = ringRadius + waveDeform + _smoothBands[_ringBand[i]] * 70.0f;

                    float px = cx + ca * rDist * scale;
                    float py = cy + sa * rDist * scale;
                    if (i > 0)
                        ds.DrawLine(prevX, prevY, px, py, ringColor, lineThickness);
                    prevX = px;
                    prevY = py;
                }

                if (r < RingCount - 1)
                {
                    float nextScale = fov / (z + ringSpacing);
                    float connThick = Math::Max(0.8f, lineThickness * 0.5f);
                    for (int step = 0; step < PointsPerRing; step += 7)
                    {
                        float ca = _ringCos[step] * cosRot - _ringSin[step] * sinRot;
                        float sa = _ringSin[step] * cosRot + _ringCos[step] * sinRot;
                        float rDist = ringRadius + _smoothBands[_ringBand[step]] * 70.0f;

                        ds.DrawLine(
                            cx + ca * rDist * scale, cy + sa * rDist * scale,
                            cx + ca * rDist * nextScale, cy + sa * rDist * nextScale,
                            glowColor, connThick);
                    }
                }
            }
        }

void DrawTunnelParticles(CanvasDrawingSession ds, float cx, float cy, float fov)
{
            for (int i = 0; i < ParticleCount; i++)
            {
                auto p = _particles[i];
                if (p.Z <= 10.0f) continue;

                float invZ = 1.0f / p.Z;
                float fog = Math::Clamp(1.0f - (p.Z / TunnelMaxZ), 0.0f, 1.0f);
                float sx = cx + (p.X * fov * invZ);
                float sy = cy + (p.Y * fov * invZ);

                if (sx > 0 && sx < _width && sy > 0 && sy < _height)
                {
                    float pSize = Math::Max(1.0f, (p.Size * fov * invZ) * (1.0f + _smoothBass));
                    float hue = Mod((p.BaseHue + _time * 0.1f + _smoothBeat * 0.2f), 1.0f);
                    Color pColor = HslToRgb(hue, 1.0f, 0.6f * fog);
                    ds.FillCircle(sx, sy, pSize, pColor);
                }
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.58f;
            pipeline.FeedbackZoom = 1.008f;
            pipeline.BloomAmount = 0.65f;
            pipeline.BloomBlur = 6.5f;
            pipeline.BloomThreshold = 0.12f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _zOffset{};
Arr<float> _ringCos = Arr<float>(PointsPerRing + 1);
Arr<float> _ringSin = Arr<float>(PointsPerRing + 1);
Arr<int> _ringBand = Arr<int>(PointsPerRing + 1);
Arr<TunnelParticle> _particles = Arr<TunnelParticle>(ParticleCount);
Random _rand = Random(0x70E1);
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{}, _smoothTreble{};
};
}

std::unique_ptr<IAudioVisualizer> MakeWaveformTunnel()
{
    return std::make_unique<WaveformTunnelVisualizer>();
}
}
