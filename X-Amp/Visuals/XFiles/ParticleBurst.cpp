// Made from ParticleBurstVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ParticleBurstVisualizer final : public IAudioVisualizer
{
public:
static constexpr int MaxParticles = 700;
static constexpr float AudioSmooth = 0.3f;
static constexpr float Gravity = 60.0f;
static constexpr float TrailAlpha = 0.30f;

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
{ _device = device; InitParticles(); }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = (float)elapsed.TotalSeconds;
            _deltaTime = Math::Clamp(dt, 0.001f, 0.05f);
            _time = data.Time;

            float bass = 0, mid = 0;
            if (data.BandLevels != nullptr && data.BandLevels.Length > 0)
            {
                int n = data.BandLevels.Length;
                int b6 = Math::Clamp(n, 0, 6);
                int m6 = Math::Clamp(n - 10, 0, 6);
                for (int i = 0; i < b6; i++) bass += data.BandLevels[i]; bass /= Math::Max(1, b6);
                for (int i = 10; i < 10 + m6; i++) mid += data.BandLevels[i]; mid /= Math::Max(1, m6);
            }

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;

            _burstCooldown -= _deltaTime;
            if (data.Beat > 0.45f && _burstCooldown <= 0)
            {
                EmitBurst(60 + (int)(_smoothBass * 60));
                _burstCooldown = 0.09f;

                if (_smoothBass > 0.5f)
                {
                    EmitBurstAt(35 + (int)(_smoothBass * 35), _width * 0.25f, _height * 0.4f);
                    EmitBurstAt(35 + (int)(_smoothBass * 35), _width * 0.75f, _height * 0.4f);
                }
                if (_smoothBeat > 0.6f)
                {
                    EmitBurstAt(30 + (int)(_smoothBeat * 30), _width * 0.5f, _height * 0.3f);
                }
            }

            float emitRate = 45.0f + _smoothBass * 80.0f;
            _ambientAccum += emitRate * _deltaTime;
            int countToEmit = (int)_ambientAccum;
            _ambientAccum -= countToEmit;
            for (int e = 0; e < countToEmit; e++)
                EmitAmbient();

            for (int i = 0; i < MaxParticles; i++)
            {
                if (!_active[i]) continue;
                _life[i] -= _deltaTime;
                if (_life[i] <= 0) { _active[i] = false; continue; }
                _vy[i] += Gravity * _deltaTime;
                _vx[i] *= 0.995f;
                _vy[i] *= 0.995f;
                _px[i] += _vx[i] * _deltaTime;
                _py[i] += _vy[i] * _deltaTime;
                float lifeRatio = _life[i] / _maxLife[i];
                _size[i] = Math::Max(0.3f, lifeRatio * (2.5f + _smoothBass * 3.0f));
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            ds.Clear(Color::FromArgb(255, 3, 2, 6));
            DrawParticlesMerged(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void InitParticles()
{
            _px = Arr<float>(MaxParticles); _py = Arr<float>(MaxParticles);
            _vx = Arr<float>(MaxParticles); _vy = Arr<float>(MaxParticles);
            _life = Arr<float>(MaxParticles); _maxLife = Arr<float>(MaxParticles);
            _size = Arr<float>(MaxParticles); _hue = Arr<float>(MaxParticles);
            _active = Arr<bool>(MaxParticles);
        }

void EmitBurst(int count)
{
            EmitBurstAt(count, _width * 0.5f, _height * 0.5f);
        }

void EmitBurstAt(int count, float cx, float cy)
{
            float baseHue = Mod((_time * 0.15f + (float)_rng.NextDouble() * 0.2f), 1.0f);
            for (int n = 0; n < count; n++)
            {
                int i = _nextParticle;
                _nextParticle = Mod((_nextParticle + 1), MaxParticles);
                _active[i] = true;
                float angle = (float)(_rng.NextDouble() * 2.0 * Math::PI);
                float speed = 120.0f + (float)_rng.NextDouble() * 350.0f + _smoothBass * 140.0f;
                _px[i] = cx + MathF::Cos(angle) * 5.0f;
                _py[i] = cy + MathF::Sin(angle) * 5.0f;
                _vx[i] = MathF::Cos(angle) * speed;
                _vy[i] = MathF::Sin(angle) * speed;
                float life = 0.5f + (float)_rng.NextDouble() * 1.3f;
                _life[i] = life; _maxLife[i] = life;
                _size[i] = 2.0f + _smoothBass * 4.0f;
                _hue[i] = Mod((baseHue + (float)_rng.NextDouble() * 0.15f), 1.0f);
            }
        }

void EmitAmbient()
{
            int i = _nextParticle;
            _nextParticle = Mod((_nextParticle + 1), MaxParticles);
            _active[i] = true;
            _px[i] = (float)_rng.NextDouble() * _width;
            _py[i] = _height * 0.7f + (float)_rng.NextDouble() * _height * 0.3f;
            _vx[i] = (float)(_rng.NextDouble() * 2.0 - 1.0) * 20.0f;
            _vy[i] = -(20.0f + (float)_rng.NextDouble() * 60.0f);
            float life = 0.4f + (float)_rng.NextDouble() * 0.6f;
            _life[i] = life; _maxLife[i] = life;
            _size[i] = 1.0f + (float)_rng.NextDouble() * 2.0f;
            _hue[i] = Mod((0.05f + (float)_rng.NextDouble() * 0.1f), 1.0f);
        }

void DrawParticlesMerged(CanvasDrawingSession ds)
{
            for (int i = 0; i < MaxParticles; i++)
            {
                if (!_active[i]) continue;
                float lifeRatio = _life[i] / _maxLife[i];
                if (lifeRatio <= 0.0f) continue;

                Color c = HslToRgb(_hue[i], 0.88f, Math::Clamp(0.52f + lifeRatio * 0.32f, 0.0f, 1.0f));
                float px = _px[i], py = _py[i], sz = _size[i];

                float dx = -_vx[i] * 0.015f;
                float dy = -_vy[i] * 0.015f;
                float len = MathF::Sqrt(dx * dx + dy * dy);
                if (len > 0.01f)
                {
                    float trailLen = 8.0f + lifeRatio * 15.0f;
                    byte ta = (byte)Math::Clamp((int)(TrailAlpha * 255.0f * lifeRatio), 0, 255);
                    ds.DrawLine(px, py, px + (dx / len) * trailLen, py + (dy / len) * trailLen,
                        Color::FromArgb(ta, c.R, c.G, c.B), sz * 0.8f);
                }

                byte ga = (byte)Math::Clamp((int)(lifeRatio * 80.0f), 0, 255);
                ds.FillCircle(px, py, sz * 4.5f, Color::FromArgb(ga, c.R, c.G, c.B));

                byte sa = (byte)Math::Clamp((int)(255.0f * lifeRatio), 0, 255);
                ds.FillCircle(px, py, sz, Color::FromArgb(sa, c.R, c.G, c.B));

                if (lifeRatio > 0.7f && sz > 1.5f)
                {
                    byte coreAlpha = (byte)Math::Clamp(sa + 30, 0, 255);
                    ds.FillCircle(px, py, sz * 0.35f, Color::FromArgb(coreAlpha, 255, 255, 220));
                }
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.62f;
            pipeline.FeedbackZoom = 1.006f;
            pipeline.FeedbackDecay = 0.015f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.55f;
            pipeline.BloomBlur = 8.0f;
            pipeline.BloomThreshold = 0.20f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{}, _deltaTime{};
Arr<float> _px{}, _py{}, _vx{}, _vy{}, _life{}, _maxLife{}, _size{};
Arr<float> _hue{};
Arr<bool> _active{};
float _smoothBass{}, _smoothBeat{}, _smoothMid{};
int _nextParticle{};
float _burstCooldown{};
float _ambientAccum{};
Random _rng = Random();
};
}

std::unique_ptr<IAudioVisualizer> MakeParticleBurst()
{
    return std::make_unique<ParticleBurstVisualizer>();
}
}
