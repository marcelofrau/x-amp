// Made from LightTrailsVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class LightTrailsVisualizer final : public IAudioVisualizer
{
public:
static constexpr int RibbonCount = 4;
static constexpr int Segments = 56;
static constexpr int ThreadCount = 5;
static constexpr int DustCount = 46;
static constexpr int DustSpriteSize = 64;
static constexpr float AudioSmooth = 0.22f;

struct Rgb
{
float r{}, g{}, b{};
};

struct DustMote
{
float X{}, Y{}, Radius{}, Phase{}, Speed{}, Alpha{};
int ColorIdx{};
int BandIdx{};
};

struct Mulberry32
{
Mulberry32(uint seed)
 { _a = seed; }

float Next()
{
                
                {
                    _a += 0x6D2B79F5u;
                    uint t = (_a ^ (_a >> 15)) * (1u | _a);
                    t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
                    return (t ^ (t >> 14)) * (1.0f / 4294967296.0f);
                }
            }

uint _a{};
};

static float AvgRange(Arr<float> arr, int start, int end)
{
            int s = Math::Clamp(start, 0, arr.Length);
            int e = Math::Clamp(end, s, arr.Length);
            if (e <= s) return 0.0f;
            float sum = 0.0f;
            for (int i = s; i < e; i++) sum += arr[i];
            return sum / (e - s);
        }

static void BakeBokehDust(Arr<byte> dst, float cr, float cg, float cb)
{
            float half = DustSpriteSize * 0.5f;
            int o = 0;
            for (int y = 0; y < DustSpriteSize; y++)
            {
                float dy = (y + 0.5f - half) / half;
                for (int x = 0; x < DustSpriteSize; x++)
                {
                    float dx = (x + 0.5f - half) / half;
                    float d = MathF::Sqrt(dx * dx + dy * dy);
                    float disc = SmoothStep(1.0f, 0.80f, d) * (0.55f + 0.45f * SmoothStep(0.38f, 0.94f, d));
                    dst[o++] = (byte)(Math::Clamp(cb * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(cg * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(cr * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(disc, 0.0f, 1.0f) * 255.0f);
                }
            }
        }

static void BakeGlintSprite(Arr<byte> dst)
{
            float half = DustSpriteSize * 0.5f;
            int o = 0;
            for (int y = 0; y < DustSpriteSize; y++)
            {
                float dy = (y + 0.5f - half) / half;
                for (int x = 0; x < DustSpriteSize; x++)
                {
                    float dx = (x + 0.5f - half) / half;
                    float d = MathF::Sqrt(dx * dx + dy * dy);
                    float core = MathF::Exp(-d * d * 18.0f);
                    float streak = MathF::Exp(-MathF::Abs(dy) * 14.0f) * MathF::Exp(-dx * dx * 4.5f) * 0.65f;
                    float v = Math::Clamp(core + streak, 0.0f, 1.0f) * SmoothStep(1.0f, 0.72f, d);
                    byte b = (byte)(v * 255.0f);
                    dst[o++] = b; dst[o++] = b; dst[o++] = b; dst[o++] = b;
                }
            }
        }

static float SmoothStep(float e0, float e1, float x)
{
            float t = Math::Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

static float ModF(float a, float n)
{ float r = Mod(a, n); return r < 0.0f ? r + n : r; }

inline static Arr<Rgb> RibbonColors =
        {
            {1.00f, 0.70f, 0.36f}, 
            {1.00f, 0.36f, 0.52f}, 
            {0.62f, 0.44f, 1.00f}, 
            {0.32f, 0.82f, 1.00f}  
        };
inline static Arr<float> ThreadOffsets = { -0.86f, -0.44f, 0.0f, 0.44f, 0.86f };

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitDust();
        }

void InitDust()
{
            auto rng = Mulberry32(0x11647u);
            for (int i = 0; i < DustCount; i++)
            {
                _dust[i] = DustMote{ .X = rng.Next() * 1.2f, .Y = rng.Next() * 1.2f, .Radius = 0.008f + rng.Next() * 0.022f, .Phase = rng.Next() * 40.0f, .Speed = 0.25f + rng.Next() * 0.35f, .Alpha = 0.04f + rng.Next() * 0.09f, .ColorIdx = rng.Next() < 0.5f ? 0 : 1, .BandIdx = 10 + (Mod(i, 16)) };
            }
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = (float)elapsed.TotalSeconds;
            if (dt <= 0.0f || dt > 0.25f) dt = 0.016f;
            _time += dt;

            if (data.BandLevels != nullptr && data.BandLevels.Length > 0)
            {
                int n = data.BandLevels.Length;
                for (int i = 0; i < 26 && i < n; i++)
                {
                    float raw = data.BandLevels[i];
                    _smoothBands[i] += (raw - _smoothBands[i]) * AudioSmooth;

                    float v = Math::Clamp(raw * 1.25f, 0.0f, 1.0f);
                    if (v > _vuLevels[i]) _vuLevels[i] += (v - _vuLevels[i]) * 0.54f;
                    else _vuLevels[i] = Math::Max(0.0f, _vuLevels[i] - dt * 1.40f);

                    if (_vuLevels[i] >= _vuPeaks[i]) _vuPeaks[i] = _vuLevels[i];
                    else _vuPeaks[i] = Math::Max(_vuLevels[i], _vuPeaks[i] - dt * 0.34f);
                }

                float bass = AvgRange(data.BandLevels, 0, 6);
                float lowMid = AvgRange(data.BandLevels, 6, 12);
                float hiMid = AvgRange(data.BandLevels, 12, 19);
                float treble = AvgRange(data.BandLevels, 19, 26);

                _smoothBass += (bass - _smoothBass) * AudioSmooth;
                _smoothMid += ((lowMid + hiMid) * 0.5f - _smoothMid) * AudioSmooth;
                _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
                _smoothBeat += (data.Beat - _smoothBeat) * 0.38f;

                _ribbonEnergy[0] += (bass - _ribbonEnergy[0]) * 0.26f;
                _ribbonEnergy[1] += (lowMid - _ribbonEnergy[1]) * 0.26f;
                _ribbonEnergy[2] += (hiMid - _ribbonEnergy[2]) * 0.26f;
                _ribbonEnergy[3] += (treble - _ribbonEnergy[3]) * 0.26f;
            }

            float avgE = (_smoothBass + _smoothMid + _smoothTreble) * (1.0f / 3.0f);
            _flowTime += dt * (1.0f + avgE * 0.85f + _smoothBeat * 0.45f);
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0.0f || _height <= 0.0f) return;

            if (ds.Dpi > 0.0f && MathF::Abs(ds.Dpi - _dpi) > 0.1f)
                _dpi = ds.Dpi;

            {
                if (_device == nullptr) return;
                EnsureResources();

                float decay = Math::Clamp(0.84f + _smoothBass * 0.06f, 0.78f, 0.91f);
                if (_fadeEffect == nullptr)
                {
                    _fadeEffect = [&] { auto _o = ArithmeticCompositeEffect{}; _o.Source2Amount = 0.0f; _o.MultiplyAmount = 0.0f; _o.Offset = -0.004f; return _o; }();
                }
                _fadeEffect.Source1 = _trailA;
                _fadeEffect.Source2 = _trailA;
                _fadeEffect.Source1Amount = decay;
                { auto tds = _trailB.CreateDrawingSession();
                    tds.Clear(Colors::Transparent);
                    tds.DrawImage(_fadeEffect);
                    DrawRibbons(tds);
                }

                auto tmp = _trailA;
                _trailA = _trailB;
                _trailB = tmp;

                DrawBackdrop(ds);
                DrawDisguisedRibbonVu(ds);
                ds.DrawImage(_trailA, Vector2::Zero, _trailA.Bounds, 1.0f, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                DrawDustMotes(ds);
            }
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
        }

void Dispose() override
{
            
            {
                _bgBrush.Dispose(); _bgBrush = nullptr;
                _nebulaBrush.Dispose(); _nebulaBrush = nullptr;
                _trailA.Dispose(); _trailA = nullptr;
                _trailB.Dispose(); _trailB = nullptr;
                _dustWarm.Dispose(); _dustWarm = nullptr;
                _dustCool.Dispose(); _dustCool = nullptr;
                _glintSprite.Dispose(); _glintSprite = nullptr;
                _fadeEffect.Dispose(); _fadeEffect = nullptr;
                _device = nullptr;
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.0f; 
            pipeline.FeedbackZoom = 1.0f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.56f;
            pipeline.BloomBlur = 6.0f;
            pipeline.BloomThreshold = 0.14f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.36f;
            pipeline.NoiseGrainEnabled = true;
            pipeline.NoiseGrainAmount = 0.028f;
            pipeline.NightTintEnabled = false;
            pipeline.WaterRippleEnabled = false;
        }

void EnsureResources()
{
            if (_bgBrush == nullptr || MathF::Abs(_bgBrushH - _height) > 0.5f)
            {
                _bgBrush.Dispose();
                auto stops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(255, 3, 4, 11) },
                    CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 10, 5, 18) }
                };
                _bgBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, stops); _o.StartPoint = Vector2(0, 0); _o.EndPoint = Vector2(0, _height); return _o; }();
                _bgBrushH = _height;
            }

            if (_nebulaBrush == nullptr)
            {
                auto nStops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(60, 48, 24, 72) },
                    CanvasGradientStop{ .Position = 0.6f, .Color = Color::FromArgb(24, 24, 18, 46) },
                    CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(0, 12, 10, 26) }
                };
                _nebulaBrush = CanvasRadialGradientBrush(_device, nStops, CanvasEdgeBehavior::Clamp, CanvasAlphaMode::Premultiplied);
            }

            if (_dustWarm == nullptr)
            {
                Arr<byte> buf = Arr<byte>(DustSpriteSize * DustSpriteSize * 4);
                BakeBokehDust(buf, 1.00f, 0.72f, 0.55f);
                _dustWarm = CanvasBitmap::CreateFromBytes(_device, buf, DustSpriteSize, DustSpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);

                BakeBokehDust(buf, 0.60f, 0.70f, 1.00f);
                _dustCool = CanvasBitmap::CreateFromBytes(_device, buf, DustSpriteSize, DustSpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);

                BakeGlintSprite(buf);
                _glintSprite = CanvasBitmap::CreateFromBytes(_device, buf, DustSpriteSize, DustSpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);
            }

            bool needTrail = _trailA == nullptr
                || MathF::Abs((float)_trailA.Size.Width - _width) > 0.5f
                || MathF::Abs((float)_trailA.Size.Height - _height) > 0.5f
                || MathF::Abs(_trailA.Dpi - _dpi) > 0.1f;

            if (needTrail)
            {
                _trailA.Dispose();
                _trailB.Dispose();
                _trailA = CanvasRenderTarget(_device, _width, _height, _dpi);
                _trailB = CanvasRenderTarget(_device, _width, _height, _dpi);
                { auto ds = _trailA.CreateDrawingSession(); ds.Clear(Colors::Transparent); }
                { auto ds = _trailB.CreateDrawingSession(); ds.Clear(Colors::Transparent); }
            }
        }

void DrawBackdrop(CanvasDrawingSession ds)
{
            ds.FillRectangle(0, 0, _width, _height, _bgBrush);

            float cx = _width * 0.5f + MathF::Sin(_time * 0.08f) * _width * 0.05f;
            float cy = _height * 0.5f;
            float rx = _width * (0.58f + _smoothBass * 0.08f);
            float ry = _height * (0.34f + _smoothMid * 0.06f);
            _nebulaBrush.Center = Vector2(cx, cy);
            _nebulaBrush.RadiusX = rx;
            _nebulaBrush.RadiusY = ry;
            _nebulaBrush.Opacity = Math::Clamp(0.85f + _smoothBass * 0.35f, 0.0f, 1.0f);
            ds.FillEllipse(cx, cy, rx, ry, _nebulaBrush);
        }

void DrawRibbons(CanvasDrawingSession ds)
{
            float aspect = _width / Math::Max(1.0f, _height);
            float t = _flowTime;
            auto glintSrc = Rect(0, 0, DustSpriteSize, DustSpriteSize);

            for (int ri = 0; ri < RibbonCount; ri++)
            {
                float fi = ri;
                float ph = fi * 2.399f;
                float rEnergy = _ribbonEnergy[ri];
                auto col = RibbonColors[ri];
                byte cr = (byte)(col.r * 255.0f);
                byte cg = (byte)(col.g * 255.0f);
                byte cb = (byte)(col.b * 255.0f);

                float ampScale = 1.0f + rEnergy * 0.55f + _smoothBeat * 0.14f;

                for (int s = 0; s <= Segments; s++)
                {
                    float u = s / (float)Segments;
                    float qx = (u - 0.5f) * aspect;

                    int bandIdx = Math::Clamp((int)(u * 25.0f), 0, 25);
                    float fftLift = _smoothBands[bandIdx] * 0.055f * MathF::Sin(qx * 3.1f + ph);

                    float yc = (fi - 1.5f) * 0.11f
                        + (0.18f * MathF::Sin(qx * 0.85f + t * 0.23f + ph)
                         + 0.075f * MathF::Sin(qx * 1.9f - t * 0.17f + ph * 1.7f)
                         + 0.035f * MathF::Sin(qx * 3.6f + t * 0.35f + ph * 0.6f)) * ampScale
                        + fftLift;

                    float tw = qx * 1.15f - t * 0.28f + ph * 1.3f;
                    float face = MathF::Abs(MathF::Sin(tw));
                    float hw = (0.004f + (0.048f + rEnergy * 0.022f) * face) * _height;
                    float pulse = 0.32f + 0.68f * MathF::Pow(0.5f + 0.5f * MathF::Sin(qx * 1.45f - t * 0.78f + ph * 2.0f), 4.0f);

                    _ribbonY[s] = (0.5f + yc) * _height;
                    _ribbonHw[s] = hw;
                    _ribbonFace[s] = face;
                    _ribbonPulse[s] = pulse;
                }

                float dx = _width / Segments;
                for (int s = 0; s < Segments; s++)
                {
                    float u = (s + 0.5f) / Segments;
                    float edgeFade = SmoothStep(0.0f, 0.16f, u) * SmoothStep(1.0f, 0.84f, u);
                    float fade = 0.14f + 0.86f * edgeFade;

                    float x0 = s * dx;
                    float x1 = (s + 1) * dx;
                    float y0 = _ribbonY[s];
                    float y1 = _ribbonY[s + 1];
                    float hw0 = _ribbonHw[s];
                    float hw1 = _ribbonHw[s + 1];
                    float face = (_ribbonFace[s] + _ribbonFace[s + 1]) * 0.5f;
                    float pulse = (_ribbonPulse[s] + _ribbonPulse[s + 1]) * 0.5f;
                    float intensity = fade * (0.45f + 0.55f * pulse) * (0.80f + rEnergy * 0.65f + _smoothBeat * 0.25f);

                    byte haloA = (byte)Math::Clamp(intensity * (16.0f + 22.0f * face), 2.0f, 80.0f);
                    ds.DrawLine(x0, y0, x1, y1, Color::FromArgb(haloA, cr, cg, cb), Math::Max(3.0f, (hw0 + hw1) * 0.95f), AudioVisualizerBase::RoundCapStroke);

                    float facePower = 0.16f + 0.48f * MathF::Pow(face, 0.6f);
                    for (int ti = 0; ti < ThreadCount; ti++)
                    {
                        float off = ThreadOffsets[ti];
                        bool isEdge = ti == 0 || ti == ThreadCount - 1;
                        float strandBoost = isEdge ? 1.45f : 0.78f;
                        byte a = (byte)Math::Clamp(intensity * facePower * strandBoost * 155.0f, 4.0f, 225.0f);
                        float strokeW = isEdge ? 1.8f : 1.15f;
                        ds.DrawLine(x0, y0 + hw0 * off, x1, y1 + hw1 * off,
                            Color::FromArgb(a, cr, cg, cb), strokeW, AudioVisualizerBase::RoundCapStroke);
                    }

                    if (face < 0.16f && _glintSprite != nullptr)
                    {
                        float glint = MathF::Pow(1.0f - face / 0.16f, 2.2f) * intensity;
                        if (glint > 0.08f)
                        {
                            float gx = (x0 + x1) * 0.5f;
                            float gy = (y0 + y1) * 0.5f;
                            float gr = _height * (0.022f + glint * 0.028f + _smoothBeat * 0.012f);
                            ds.DrawImage(_glintSprite,
                                Rect(gx - gr * 1.4f, gy - gr, gr * 2.8f, gr * 2.0f),
                                glintSrc, Math::Clamp(glint * 0.85f, 0.0f, 1.0f),
                                CanvasImageInterpolation::Linear, CanvasComposite::Add);
                        }
                    }
                }
            }
        }

void DrawDisguisedRibbonVu(CanvasDrawingSession ds)
{
            constexpr int cols = 26;
            constexpr int segs = 10;
            float marginX = _width * 0.08f;
            float usableW = _width - marginX * 2.0f;
            float step = usableW / cols;
            float barW = Math::Max(3.0f, step * 0.42f);
            float baseY = _height * 0.94f;
            float maxH = _height * 0.22f;
            float segStep = maxH / segs;
            float segH = Math::Max(2.0f, segStep * 0.56f);

            for (int c = 0; c < cols; c++)
            {
                float lvl = _vuLevels[c];
                float peak = _vuPeaks[c];
                if (peak < 0.03f) continue;

                float t = c / (float)(cols - 1) * (RibbonCount - 1);
                int idx = Math::Min((int)t, RibbonCount - 2);
                float f = t - idx;
                auto c0 = RibbonColors[idx];
                auto c1 = RibbonColors[idx + 1];
                byte cr = (byte)((c0.r + (c1.r - c0.r) * f) * 255.0f);
                byte cg = (byte)((c0.g + (c1.g - c0.g) * f) * 255.0f);
                byte cb = (byte)((c0.b + (c1.b - c0.b) * f) * 255.0f);

                float x = marginX + (c + 0.5f) * step - barW * 0.5f;
                int lit = (int)MathF::Floor(lvl * segs);
                for (int s = 0; s < lit; s++)
                {
                    float frac = (s + 1.0f) / segs;
                    float y = baseY - (s + 1) * segStep;
                    byte a = (byte)Math::Clamp((22.0f + 46.0f * frac) * (0.8f + lvl * 0.3f), 10.0f, 88.0f);
                    ds.FillRoundedRectangle(x, y, barW, segH, 1.5f, 1.5f, Color::FromArgb(a, cr, cg, cb));
                }

                if (peak > 0.09f)
                {
                    float py = baseY - peak * maxH;
                    ds.FillRoundedRectangle(x, py, barW, segH, 1.5f, 1.5f, Color::FromArgb(95, cr, cg, cb));
                }
            }
        }

void DrawDustMotes(CanvasDrawingSession ds)
{
            auto srcRect = Rect(0, 0, DustSpriteSize, DustSpriteSize);
            for (int i = 0; i < DustCount; i++)
            {
                DustMote& m = _dust[i];
                auto sprite = m.ColorIdx == 0 ? _dustWarm : _dustCool;
                if (sprite == nullptr) continue;

                float band = _smoothBands[m.BandIdx];
                float xNorm = ModF(m.X - _time * 0.006f + 0.03f * MathF::Sin(_time * 0.09f + m.Phase), 1.2f) - 0.1f;
                float yNorm = ModF(m.Y - _time * 0.002f + 0.025f * MathF::Cos(_time * 0.07f + m.Phase * 0.7f), 1.2f) - 0.1f;
                float tw = 0.60f + 0.40f * MathF::Sin(_time * m.Speed + m.Phase);
                float a = Math::Clamp(m.Alpha * tw * (0.85f + band * 1.1f + _smoothTreble * 0.4f), 0.0f, 0.35f);
                if (a < 0.01f) continue;

                float r = m.Radius * _height * (1.0f + band * 0.25f);
                float cx = xNorm * _width;
                float cy = yNorm * _height;
                ds.DrawImage(sprite,
                    Rect(cx - r, cy - r, r * 2.0f, r * 2.0f),
                    srcRect, a, CanvasImageInterpolation::Linear, CanvasComposite::Add);
            }
        }

Arr<DustMote> _dust = Arr<DustMote>(DustCount);
Arr<float> _smoothBands = Arr<float>(26);
Arr<float> _vuLevels = Arr<float>(26);
Arr<float> _vuPeaks = Arr<float>(26);
Arr<float> _ribbonEnergy = Arr<float>(RibbonCount);
Arr<float> _ribbonY = Arr<float>(Segments + 1);
Arr<float> _ribbonHw = Arr<float>(Segments + 1);
Arr<float> _ribbonFace = Arr<float>(Segments + 1);
Arr<float> _ribbonPulse = Arr<float>(Segments + 1);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
float _time{};
float _flowTime{};
float _width{}, _height{};
float _dpi = 96.0f;
CanvasDevice _device{};
CanvasLinearGradientBrush _bgBrush{};
CanvasRadialGradientBrush _nebulaBrush{};
float _bgBrushH{};
CanvasRenderTarget _trailA{};
CanvasRenderTarget _trailB{};
CanvasBitmap _dustWarm{};
CanvasBitmap _dustCool{};
CanvasBitmap _glintSprite{};
ArithmeticCompositeEffect _fadeEffect{nullptr};
};
}

std::unique_ptr<IAudioVisualizer> MakeLightTrails()
{
    return std::make_unique<LightTrailsVisualizer>();
}
}
