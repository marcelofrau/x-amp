// Made from FeedbackTrailVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class FeedbackTrailVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int PointsPerSegment = 80;
static constexpr int TrailDepth = 16;
static constexpr int MaxParticles = 60;

struct Particle
{
float X{}, Y{}, VX{}, VY{}, Life{}, MaxLife{}, Size{};
float Hue{};
};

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
            return Color::FromArgb(255,
                (byte)Math::Clamp((r + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((g + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((b + m) * 255.0f, 0.0f, 255.0f));
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            _rng = Random();
            _trailX = Grid<float>(TrailDepth, PointsPerSegment);
            _trailY = Grid<float>(TrailDepth, PointsPerSegment);
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;
            _time = data.Time;
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.1f);

            int n = data.BandLevels.Length;
            float bass = 0, mid = 0, treble = 0, avg = 0;
            int b6 = Math::Clamp(n, 0, 6);
            int m6 = Math::Clamp(n - 10, 0, 6);
            int t6 = Math::Clamp(n - 20, 0, 6);
            for (int i = 0; i < b6; i++) bass += data.BandLevels[i]; bass /= Math::Max(1, b6);
            for (int i = 10; i < 10 + m6; i++) mid += data.BandLevels[i]; mid /= Math::Max(1, m6);
            for (int i = 20; i < 20 + t6; i++) treble += data.BandLevels[i]; treble /= Math::Max(1, t6);
            int bc = Math::Min(AudioData::BandCount, n);
            for (int i = 0; i < bc; i++) avg += data.BandLevels[i]; avg /= Math::Max(1, bc);
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            _smoothAvg += (avg - _smoothAvg) * AudioSmooth;
            for (int i = 0; i < bc; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;

            _rotation += (0.5f + _smoothBass * 2.0f + _smoothBeat * 1.5f) * dt;

            float driftSpeed = 0.8f + _smoothBass * 1.5f;
            _driftX += (float)Math::Sin(_time * driftSpeed * 0.5f) * 300.0f * dt;
            _driftY += (float)Math::Cos(_time * driftSpeed * 0.4f) * 250.0f * dt;
            _driftX += (float)Math::Sin(_time * 0.1f) * 120.0f * dt;
            _driftY += (float)Math::Cos(_time * 0.13f) * 100.0f * dt;
            _driftX += (float)Math::Sin(_time * 2.5f + _smoothBass * 4.0f) * 180.0f * dt * _smoothBass;
            _driftY += (float)Math::Cos(_time * 1.9f + _smoothBeat * 5.0f) * 150.0f * dt * _smoothBeat;
            float maxDrift = Math::Min(_width, _height) * 0.50f;
            _driftX = Math::Clamp(_driftX, -maxDrift, maxDrift);
            _driftY = Math::Clamp(_driftY, -maxDrift, maxDrift);

            ComputeCurrentFrame(_frameX, _frameY, _frameA);

            _trailHead = Mod((_trailHead + 1), TrailDepth);
            for (int p = 0; p < PointsPerSegment; p++)
            {
                _trailX(_trailHead, p) = _frameX[p];
                _trailY(_trailHead, p) = _frameY[p];
            }

            UpdateParticles(dt);
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 2, 2, 5));

            float cx = _width * 0.5f + _driftX, cy = _height * 0.5f + _driftY;

            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;
            for (int ageIdx = TrailDepth - 1; ageIdx >= 0; ageIdx--)
            {
                int slot = Mod((_trailHead - ageIdx + TrailDepth), TrailDepth);
                float age = (float)ageIdx / TrailDepth;
                float alpha = (1.0f - age) * 0.6f;
                float hue = Mod((_time * 0.05f + age * 0.25f + _smoothBeat * 0.1f), 1.0f);
                float lum = 0.25f + (1.0f - age) * 0.5f + _smoothBeat * 0.15f;
                Color c = HslToRgb(hue, 0.9f, lum);
                byte a = (byte)Math::Clamp(alpha * 255.0f, 0.0f, 255.0f);
                float thickness = (1.5f + (1.0f - age) * 5.0f) * (1.0f + _smoothBeat * 0.8f + _smoothBass * 0.5f);

                for (int p = 0; p < PointsPerSegment - 1; p++)
                {
                    float fade = 0.5f + 0.5f * _frameA[p];
                    byte pa = (byte)Math::Clamp(a * fade, 0.0f, 255.0f);
                    ds.DrawLine(_trailX(slot, p), _trailY(slot, p),
                        _trailX(slot, p + 1), _trailY(slot, p + 1),
                        Color::FromArgb(pa, c.R, c.G, c.B), thickness, strokeStyle);
                }
            }

            DrawCenterFlash(ds, cx, cy);
            DrawParticles(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ComputeCurrentFrame(Arr<float> frameX, Arr<float> frameY, Arr<float> frameA)
{
            float cx = _width * 0.5f + _driftX, cy = _height * 0.5f + _driftY;
            float minDim = Math::Min(_width, _height);
            float baseRadius = minDim * 0.45f;
            float beatPulse = 1.0f + _smoothBeat * 0.6f;

            for (int p = 0; p < PointsPerSegment; p++)
            {
                float t = (float)p / PointsPerSegment;
                float angle = _rotation + t * 2.0f * (float)Math::PI;

                int bandIdx = Math::Min((int)(t * AudioData::BandCount), AudioData::BandCount - 1);
                float level = _smoothBands[bandIdx];

                float wobble1 = (float)Math::Sin(t * 5.0f + _time * 2.5f) * 30.0f * (1.0f + level * 2.0f);
                float wobble2 = (float)Math::Cos(t * 7.0f - _time * 1.8f + _smoothBass * 3.0f) * 20.0f * _smoothBass;
                float wobble3 = (float)Math::Sin(angle * 3.0f + _time * 1.2f) * 25.0f * (1.0f + _smoothMid);
                float bassPulse = (float)Math::Sin(t * 4.0f + _time * 3.0f) * 30.0f * _smoothBass;

                float radius = baseRadius * beatPulse * (0.4f + level * 0.8f) + wobble1 + wobble2 + wobble3 + bassPulse;
                radius = Math::Max(radius, 5.0f);

                frameX[p] = cx + (float)Math::Cos(angle) * radius;
                frameY[p] = cy + (float)Math::Sin(angle) * radius;
                frameA[p] = level;
            }
        }

void DrawCenterFlash(CanvasDrawingSession ds, float cx, float cy)
{
            float r = 8.0f + _smoothBeat * 18.0f + _smoothBass * 10.0f;
            float hue = Mod((_time * 0.1f + _smoothBeat * 0.2f), 1.0f);
            Color c = HslToRgb(hue, 1.0f, 0.9f);
            ds.FillEllipse(cx, cy, r * 3.0f, r * 3.0f,
                Color::FromArgb(30, c.R, c.G, c.B));
            ds.FillEllipse(cx, cy, r, r, c);
            ds.FillEllipse(cx, cy, r * 0.25f, r * 0.25f, Colors::White);

            float ringR = r * 4.0f * (1.0f + _smoothBeat * 0.5f);
            ds.DrawCircle(cx, cy, ringR,
                Color::FromArgb((byte)(40 * _smoothBeat), 255, 255, 255), 2.0f);
        }

void UpdateParticles(float dt)
{
            float cx = _width * 0.5f + _driftX, cy = _height * 0.5f + _driftY;

            _explodeTimer -= dt;
            if ((_smoothBeat > 0.5f && _explodeTimer <= 0) || _smoothBeat > 0.8f)
            {
                _explodeTimer = 0.15f + (float)_rng.NextDouble() * 0.2f;
                SpawnExplosion(cx, cy);
            }

            if (_rng.NextDouble() < 0.02f)
                SpawnExplosion(
                    cx + (float)(_rng.NextDouble() - 0.5) * _width * 0.8f,
                    cy + (float)(_rng.NextDouble() - 0.5) * _height * 0.8f);

            for (int i = 0; i < MaxParticles; i++)
            {
                if (_particles[i].Life <= 0) continue;
                _particles[i].X += _particles[i].VX * dt;
                _particles[i].Y += _particles[i].VY * dt;
                _particles[i].VY += 60.0f * dt;
                _particles[i].VX *= (1.0f - dt * 2.0f);
                _particles[i].VY *= (1.0f - dt * 2.0f);
                _particles[i].Life -= dt;
            }
        }

void SpawnExplosion(float cx, float cy)
{
            int count = 8 + (int)(_smoothBeat * 20) + _rng.Next(6);
            float hueBase = (float)_rng.NextDouble();

            for (int i = 0; i < MaxParticles; i++)
            {
                if (_particles[i].Life > 0) continue;
                if (count <= 0) break;
                count--;

                float angle = (float)(_rng.NextDouble() * Math::PI * 2);
                float speed = 80.0f + (float)_rng.NextDouble() * 300.0f + _smoothBass * 200.0f;
                _particles[i].X = cx + (float)(_rng.NextDouble() - 0.5) * 20.0f;
                _particles[i].Y = cy + (float)(_rng.NextDouble() - 0.5) * 20.0f;
                _particles[i].VX = MathF::Cos(angle) * speed;
                _particles[i].VY = MathF::Sin(angle) * speed;
                _particles[i].Life = 0.5f + (float)_rng.NextDouble() * 1.0f;
                _particles[i].MaxLife = _particles[i].Life;
                _particles[i].Size = 1.5f + (float)_rng.NextDouble() * 4.0f;
                _particles[i].Hue = Mod((hueBase + (float)_rng.NextDouble() * 0.3f), 1.0f);
            }
        }

void DrawParticles(CanvasDrawingSession ds)
{
            for (int i = 0; i < MaxParticles; i++)
            {
                if (_particles[i].Life <= 0) continue;
                float age = 1.0f - _particles[i].Life / _particles[i].MaxLife;
                float alpha = (1.0f - age) * 0.8f;
                float size = _particles[i].Size * (1.0f - age * 0.5f);

                float hue = Mod((_particles[i].Hue + age * 0.2f + _time * 0.05f), 1.0f);
                Color c = HslToRgb(hue, 1.0f, 0.7f - age * 0.2f);
                ds.FillCircle(_particles[i].X, _particles[i].Y, size,
                    Color::FromArgb((byte)(alpha * 255), c.R, c.G, c.B));

                if (size > 2.0f)
                    ds.FillCircle(_particles[i].X, _particles[i].Y, size * 2.0f,
                        Color::FromArgb((byte)(alpha * 60), c.R, c.G, c.B));
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.75f;
            pipeline.FeedbackZoom = 1.02f;
            pipeline.FeedbackDecay = 0.025f;
            pipeline.BloomAmount = 0.45f;
            pipeline.BloomBlur = 6.0f;
            pipeline.BloomThreshold = 0.08f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Random _rng{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{}, _smoothAvg{};
float _rotation{};
float _driftX{}, _driftY{};
Grid<float> _trailX{}, _trailY{};
int _trailHead{};
Arr<float> _frameX = Arr<float>(PointsPerSegment);
Arr<float> _frameY = Arr<float>(PointsPerSegment);
Arr<float> _frameA = Arr<float>(PointsPerSegment);
Arr<Particle> _particles = Arr<Particle>(MaxParticles);
float _explodeTimer{};
};
}

std::unique_ptr<IAudioVisualizer> MakeFeedbackTrail()
{
    return std::make_unique<FeedbackTrailVisualizer>();
}
}
