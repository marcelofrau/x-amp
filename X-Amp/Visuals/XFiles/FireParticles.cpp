// Made from FireParticlesVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class FireParticlesVisualizer final : public IAudioVisualizer
{
public:
static constexpr int MaxFlames = 320;
static constexpr int MaxEmbers = 160;
static constexpr float AudioSmooth = 0.24f;

static Color FireColor(float t)
{
            t = Math::Clamp(t, 0.0f, 1.0f);
            if (t > 0.78f)
            {
                float f = (t - 0.78f) / 0.22f;
                return Color::FromArgb(255, 255, (byte)(205 + f * 50), (byte)(70 + f * 155));
            }
            if (t > 0.48f)
            {
                float f = (t - 0.48f) / 0.30f;
                return Color::FromArgb(255, 255, (byte)(75 + f * 130), (byte)(8 + f * 62));
            }
            if (t > 0.20f)
            {
                float f = (t - 0.20f) / 0.28f;
                return Color::FromArgb(255, (byte)(170 + f * 85), (byte)(14 + f * 61), 2);
            }
            float fEnd = t / 0.20f;
            return Color::FromArgb(255, (byte)(170 * fEnd), (byte)(14 * fEnd), 0);
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitParticles();
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
        }

void Dispose() override
{
            DisposeGpuResources();
            _device = nullptr;
        }

void DisposeGpuResources()
{
            _wideBlur.Dispose(); _wideBlur = nullptr;
            _coreBlur.Dispose(); _coreBlur = nullptr;
            _flameTarget.Dispose(); _flameTarget = nullptr;
            _hearthBrush.Dispose(); _hearthBrush = nullptr;
            _cachedW = 0;
            _cachedH = 0;
        }

void EnsureGpuResources(float dpi)
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;
            if (dpi <= 0.0f) dpi = 96.0f;
            if (_flameTarget != nullptr && MathF::Abs(_cachedW - _width) < 1.0f && MathF::Abs(_cachedH - _height) < 1.0f && MathF::Abs(_cachedDpi - dpi) < 0.5f)
                return;

            DisposeGpuResources();
            _cachedW = _width;
            _cachedH = _height;
            _cachedDpi = dpi;
            _dpi = dpi;

            float fw = MathF::Max(160.0f, _width * 0.5f);
            float fh = MathF::Max(90.0f, _height * 0.5f);
            _flameTarget = CanvasRenderTarget(_device, fw, fh, dpi, DirectXPixelFormat::B8G8R8A8UIntNormalized, CanvasAlphaMode::Premultiplied);

            _wideBlur = [&] { auto _o = GaussianBlurEffect{}; _o.Source = _flameTarget; _o.BlurAmount = 14.0f; _o.Optimization = EffectOptimization::Speed; _o.BorderMode = EffectBorderMode::Soft; return _o; }();

            _coreBlur = [&] { auto _o = GaussianBlurEffect{}; _o.Source = _flameTarget; _o.BlurAmount = 4.5f; _o.Optimization = EffectOptimization::Speed; _o.BorderMode = EffectBorderMode::Soft; return _o; }();

            _hearthBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(0, 60, 8, 0) },
                CanvasGradientStop{ .Position = 0.52f, .Color = Color::FromArgb(45, 130, 22, 0) },
                CanvasGradientStop{ .Position = 0.82f, .Color = Color::FromArgb(145, 220, 62, 6) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(225, 255, 155, 32) }
            })); _o.StartPoint = Vector2(0.0f, fh * 0.35f); _o.EndPoint = Vector2(0.0f, fh); return _o; }();
        }

void InitParticles()
{
            _fx = Arr<float>(MaxFlames); _fy = Arr<float>(MaxFlames);
            _fvx = Arr<float>(MaxFlames); _fvy = Arr<float>(MaxFlames);
            _flife = Arr<float>(MaxFlames); _fmaxLife = Arr<float>(MaxFlames);
            _fsize = Arr<float>(MaxFlames); _fphase = Arr<float>(MaxFlames);
            _factive = Arr<bool>(MaxFlames);

            _ex = Arr<float>(MaxEmbers); _ey = Arr<float>(MaxEmbers);
            _evx = Arr<float>(MaxEmbers); _evy = Arr<float>(MaxEmbers);
            _elife = Arr<float>(MaxEmbers); _emaxLife = Arr<float>(MaxEmbers);
            _esize = Arr<float>(MaxEmbers); _ephase = Arr<float>(MaxEmbers);
            _eactive = Arr<bool>(MaxEmbers);
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.05f);
            _deltaTime = dt;
            _time += dt;

            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;
            int n = data.BandLevels.Length;

            float bass = 0, mid = 0, treble = 0;
            int bEnd = Math::Min(6, n);
            int mStart = Math::Min(8, n), mEnd = Math::Min(16, n);
            int tStart = Math::Min(18, n), tEnd = Math::Min(28, n);
            for (int i = 0; i < bEnd; i++) bass += data.BandLevels[i];
            bass /= Math::Max(1, bEnd);
            for (int i = mStart; i < mEnd; i++) mid += data.BandLevels[i];
            mid /= Math::Max(1, mEnd - mStart);
            for (int i = tStart; i < tEnd; i++) treble += data.BandLevels[i];
            treble /= Math::Max(1, tEnd - tStart);

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.42f;

            for (int i = 0; i < 24; i++)
            {
                float centerDist = MathF::Abs((i - 11.5f) / 11.5f);
                int bandIdx = Math::Clamp((int)(centerDist * Math::Min(22, n - 1)), 0, n - 1);
                float target = data.BandLevels[bandIdx];
                float rate = target > _hearthBands[i] ? 0.42f : 0.14f;
                _hearthBands[i] += (target - _hearthBands[i]) * rate;
            }

            if (_width <= 0 || _height <= 0) return;

            _burstCooldown -= dt;
            if (data.Beat > 0.52f && _burstCooldown <= 0.0f)
            {
                int burstFlames = 18 + (int)(_smoothBass * 28.0f);
                for (int k = 0; k < burstFlames; k++) EmitFlame(true);
                int burstEmbers = 10 + (int)(_smoothBass * 18.0f);
                for (int k = 0; k < burstEmbers; k++) EmitEmber(true);
                _burstCooldown = 0.09f;
            }

            float flameRate = 110.0f + _smoothBass * 170.0f;
            _emitAccum += flameRate * dt;
            while (_emitAccum >= 1.0f)
            {
                EmitFlame(false);
                _emitAccum -= 1.0f;
            }

            float emberRate = 24.0f + _smoothTreble * 55.0f + _smoothBass * 30.0f;
            _emberAccum += emberRate * dt;
            while (_emberAccum >= 1.0f)
            {
                EmitEmber(false);
                _emberAccum -= 1.0f;
            }

            float heightScale = _height / 720.0f;
            for (int i = 0; i < MaxFlames; i++)
            {
                if (!_factive[i]) continue;
                _flife[i] -= dt;
                if (_flife[i] <= 0.0f) { _factive[i] = false; continue; }

                float lifeRatio = _flife[i] / _fmaxLife[i];
                
                float centerPull = (_width * 0.5f - _fx[i]) * (0.45f + (1.0f - lifeRatio) * 0.5f);
                float turb = MathF::Sin(_time * 7.5f + _fy[i] * 0.018f + _fphase[i]) * 115.0f
                           + MathF::Cos(_time * 13.0f + _fx[i] * 0.012f - _fphase[i]) * 55.0f;

                _fvx[i] += (turb + centerPull) * dt * heightScale;
                _fvy[i] -= (180.0f + lifeRatio * 140.0f + _smoothBass * 160.0f) * dt * heightScale;

                _fvx[i] *= MathF::Pow(0.22f, dt);
                _fvy[i] *= MathF::Pow(0.65f, dt);

                _fx[i] += _fvx[i] * dt;
                _fy[i] += _fvy[i] * dt;
            }

            for (int i = 0; i < MaxEmbers; i++)
            {
                if (!_eactive[i]) continue;
                _elife[i] -= dt;
                if (_elife[i] <= 0.0f) { _eactive[i] = false; continue; }

                float sway = MathF::Sin(_time * 4.5f + _ephase[i] + _ey[i] * 0.015f) * 95.0f;
                _evx[i] += sway * dt * heightScale;
                _evy[i] -= (60.0f + _smoothBass * 90.0f) * dt * heightScale;
                _evx[i] *= MathF::Pow(0.35f, dt);

                _ex[i] += _evx[i] * dt;
                _ey[i] += _evy[i] * dt;
            }
        }

void EmitFlame(bool isBurst)
{
            int i = _nextFlame;
            _nextFlame = Mod((_nextFlame + 1), MaxFlames);
            _factive[i] = true;

            float u = (float)(_rng.NextDouble() + _rng.NextDouble() - 1.0); 
            int bandIdx = Math::Clamp((int)((u * 0.5f + 0.5f) * 23.0f), 0, 23);
            float localBand = _hearthBands[bandIdx];

            float spread = _width * 0.44f;
            _fx[i] = _width * 0.5f + u * spread;
            _fy[i] = _height * (0.95f + (float)_rng.NextDouble() * 0.07f);

            float heightScale = _height / 720.0f;
            float upSpeed = (isBurst ? 260.0f : 125.0f) + localBand * 220.0f + _smoothBass * 140.0f + (float)_rng.NextDouble() * 90.0f;
            _fvx[i] = ((float)_rng.NextDouble() * 2.0f - 1.0f) * (isBurst ? 130.0f : 45.0f) * heightScale;
            _fvy[i] = -upSpeed * heightScale;

            float life = (isBurst ? 0.55f : 0.72f) + (float)_rng.NextDouble() * 0.75f + localBand * 0.35f;
            _flife[i] = life;
            _fmaxLife[i] = life;
            _fsize[i] = (18.0f + (float)_rng.NextDouble() * 26.0f + localBand * 22.0f + _smoothBass * 14.0f) * heightScale;
            _fphase[i] = (float)(_rng.NextDouble() * Math::PI * 2.0);
        }

void EmitEmber(bool isBurst)
{
            int i = _nextEmber;
            _nextEmber = Mod((_nextEmber + 1), MaxEmbers);
            _eactive[i] = true;

            float u = (float)(_rng.NextDouble() * 2.0 - 1.0);
            _ex[i] = _width * 0.5f + u * _width * 0.42f;
            _ey[i] = _height * (0.82f + (float)_rng.NextDouble() * 0.16f);

            float heightScale = _height / 720.0f;
            _evx[i] = ((float)_rng.NextDouble() * 2.0f - 1.0f) * (isBurst ? 190.0f : 70.0f) * heightScale;
            _evy[i] = -(140.0f + (float)_rng.NextDouble() * 210.0f + _smoothBass * 160.0f) * heightScale;

            float life = 1.0f + (float)_rng.NextDouble() * 1.8f;
            _elife[i] = life;
            _emaxLife[i] = life;
            _esize[i] = (1.3f + (float)_rng.NextDouble() * 2.4f) * heightScale;
            _ephase[i] = (float)(_rng.NextDouble() * Math::PI * 2.0);
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            EnsureGpuResources(ds.Dpi);

            ds.Clear(Color::FromArgb(255, 6, 2, 1));

            if (_flameTarget != nullptr)
            {
                
                { auto fds = _flameTarget.CreateDrawingSession();
                    fds.Clear(Color::FromArgb(0, 0, 0, 0));
                    float fw = (float)_flameTarget.Size.Width;
                    float fh = (float)_flameTarget.Size.Height;

                    if (_hearthBrush != nullptr)
                    {
                        _hearthBrush.Opacity = 0.72f + _smoothBass * 0.28f;
                        fds.FillRectangle(0, fh * 0.35f, fw, fh * 0.65f, _hearthBrush);
                    }

                    fds.Blend = CanvasBlend::Add;

                    float bandW = fw / 24.0f;
                    for (int b = 0; b < 24; b++)
                    {
                        float lvl = _hearthBands[b];
                        float centerWeight = 1.0f - MathF::Abs((b - 11.5f) / 13.0f) * 0.55f;
                        float tongueH = fh * (0.14f + lvl * 0.42f * centerWeight);
                        float tx = (b + 0.5f) * bandW + MathF::Sin(_time * 8.0f + b * 0.9f) * bandW * 0.22f;
                        float ty = fh - tongueH * 0.42f;
                        byte a1 = (byte)Math::Clamp(50.0f + lvl * 95.0f, 35.0f, 155.0f);
                        byte a2 = (byte)Math::Clamp(65.0f + lvl * 120.0f, 45.0f, 195.0f);

                        fds.FillEllipse(tx, ty, bandW * 1.15f, tongueH * 0.68f, Color::FromArgb(a1, 240, 58, 4));
                        fds.FillEllipse(tx, fh - tongueH * 0.22f, bandW * 0.72f, tongueH * 0.42f, Color::FromArgb(a2, 255, 170, 35));
                    }

                    for (int i = 0; i < MaxFlames; i++)
                    {
                        if (!_factive[i]) continue;
                        float lifeRatio = Math::Clamp(_flife[i] / _fmaxLife[i], 0.0f, 1.0f);
                        
                        float env = lifeRatio > 0.85f
                            ? (1.0f - lifeRatio) / 0.15f
                            : MathF::Pow(lifeRatio / 0.85f, 0.85f);

                        float x = _fx[i] * 0.5f;
                        float y = _fy[i] * 0.5f;
                        float rx = _fsize[i] * 0.5f * (0.45f + lifeRatio * 0.85f);
                        float ry = rx * (1.45f + (1.0f - lifeRatio) * 0.6f); 

                        Color col = FireColor(lifeRatio);
                        byte a = (byte)Math::Clamp(env * 125.0f, 0.0f, 185.0f);
                        fds.FillEllipse(x, y, rx, ry, Color::FromArgb(a, col.R, col.G, col.B));

                        if (lifeRatio > 0.52f)
                        {
                            float coreT = (lifeRatio - 0.52f) / 0.48f;
                            byte ca = (byte)Math::Clamp(coreT * env * 150.0f, 0.0f, 210.0f);
                            fds.FillEllipse(x, y + ry * 0.15f, rx * 0.48f, ry * 0.55f, Color::FromArgb(ca, 255, 240, 175));
                        }
                    }

                    fds.Blend = CanvasBlend::SourceOver;
                }

                auto dest = Rect(0, 0, _width, _height);
                auto src = Rect(0, 0, _flameTarget.Size.Width, _flameTarget.Size.Height);

                ds.Blend = CanvasBlend::Add;
                if (_wideBlur != nullptr)
                {
                    _wideBlur.BlurAmount = 14.0f + _smoothBass * 6.0f;
                    ds.DrawImage(_wideBlur, dest, src, 0.92f, CanvasImageInterpolation::Linear);
                }
                if (_coreBlur != nullptr)
                {
                    _coreBlur.BlurAmount = 3.8f + _smoothMid * 2.2f;
                    ds.DrawImage(_coreBlur, dest, src, 0.88f, CanvasImageInterpolation::Linear);
                }
                ds.Blend = CanvasBlend::SourceOver;
            }

            DrawEmbers(ds);
        }

void DrawEmbers(CanvasDrawingSession ds)
{
            auto stroke = AudioVisualizerBase::RoundCapStroke;
            for (int i = 0; i < MaxEmbers; i++)
            {
                if (!_eactive[i]) continue;
                float t = Math::Clamp(_elife[i] / _emaxLife[i], 0.0f, 1.0f);
                float flicker = 0.55f + 0.45f * MathF::Sin(_time * 18.0f + _ephase[i]);
                float alpha = t * flicker;
                if (alpha < 0.04f) continue;

                float x = _ex[i];
                float y = _ey[i];
                float sz = _esize[i] * (0.5f + 0.5f * t);

                float tx = x - _evx[i] * 0.032f;
                float ty = y - _evy[i] * 0.032f;

                byte glowA = (byte)Math::Clamp(alpha * 75.0f, 0.0f, 120.0f);
                byte trailA = (byte)Math::Clamp(alpha * 165.0f, 0.0f, 220.0f);
                byte coreA = (byte)Math::Clamp(alpha * 255.0f, 0.0f, 255.0f);

                ds.FillCircle(x, y, sz * 3.2f, Color::FromArgb(glowA, 255, 110, 20));
                ds.DrawLine(tx, ty, x, y, Color::FromArgb(trailA, 255, 165, 45), MathF::Max(1.0f, sz * 0.85f), stroke);
                ds.FillCircle(x, y, sz, Color::FromArgb(coreA, 255, 235, 155));
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.Rotation = 0.0f;
            pipeline.SlideX = 0.0f;
            pipeline.SlideY = -0.005f;
            pipeline.FeedbackOpacity = 0.52f;
            pipeline.FeedbackZoom = 1.003f;
            pipeline.FeedbackDecay = 0.025f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.42f;
            pipeline.BloomBlur = 10.0f;
            pipeline.BloomThreshold = 0.22f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.25f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{}, _deltaTime{};
float _dpi = 96.0f;
CanvasRenderTarget _flameTarget{};
GaussianBlurEffect _wideBlur{nullptr};
GaussianBlurEffect _coreBlur{nullptr};
CanvasLinearGradientBrush _hearthBrush{};
float _cachedW{}, _cachedH{}, _cachedDpi{};
Arr<float> _fx{}, _fy{}, _fvx{}, _fvy{}, _flife{}, _fmaxLife{}, _fsize{}, _fphase{};
Arr<bool> _factive{};
int _nextFlame{};
Arr<float> _ex{}, _ey{}, _evx{}, _evy{}, _elife{}, _emaxLife{}, _esize{}, _ephase{};
Arr<bool> _eactive{};
int _nextEmber{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
Arr<float> _hearthBands = Arr<float>(24);
float _emitAccum{}, _emberAccum{}, _burstCooldown{};
Random _rng = Random(77);
};
}

std::unique_ptr<IAudioVisualizer> MakeFireParticles()
{
    return std::make_unique<FireParticlesVisualizer>();
}
}
