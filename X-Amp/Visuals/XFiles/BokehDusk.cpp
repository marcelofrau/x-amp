// Made from BokehDuskVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class BokehDuskVisualizer final : public IAudioVisualizer
{
public:
static constexpr float Span = 1.4f;
static constexpr float Tau = MathF::PI * 2.0f;
static constexpr int FarCount = 340;
static constexpr int MidCount = 68;
static constexpr int NearCount = 22;
static constexpr int TotalDiscs = FarCount + MidCount + NearCount;
static constexpr int PaletteCount = 5;
static constexpr int SpriteSize = 96;
static constexpr float AudioSmooth = 0.22f;

struct Disc
{
float X{}, Y{}, Z{};
float Intensity{};
int ColorIdx{};
float TwinkleSpeed{};
float Phase{};
int SpriteVariant{};
float Angle{};
int BandIdx{};
};

struct Rgb
{
float r{}, g{}, b{};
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

static int PickPalette(float k)
{
            if (k < 0.45f) return 0;
            if (k < 0.65f) return 1;
            if (k < 0.80f) return 2;
            if (k < 0.92f) return 3;
            return 4;
        }

static float Ridge(float x, float k)
{
            float a = Tau * x / Span;
            return 0.30f + k * (0.035f * MathF::Sin(a * 2.0f + 1.0f) + 0.02f * MathF::Sin(a * 5.0f + 2.0f) + 0.01f * MathF::Sin(a * 11.0f));
        }

static void BakeBokehSprite(Arr<byte> dst, float cr, float cg, float cb, float hexAmt)
{
            float half = SpriteSize * 0.5f;
            float invHalf = 1.0f / half;
            constexpr float soft = 0.14f;

            int o = 0;
            for (int y = 0; y < SpriteSize; y++)
            {
                float py = ((y + 0.5f) * invHalf - 1.0f) * 1.12f;
                for (int x = 0; x < SpriteSize; x++)
                {
                    float px = ((x + 0.5f) * invHalf - 1.0f) * 1.12f;
                    float qx = MathF::Abs(px), qy = MathF::Abs(py);
                    float hex = Math::Max(qx * 0.8660254f + qy * 0.5f, qy) * 1.05f;
                    float rad = MathF::Sqrt(px * px + py * py);
                    float s = rad + (hex - rad) * hexAmt;

                    float mr = SmoothStep(1.0f, 1.0f - soft, s * 0.972f);
                    float mg = SmoothStep(1.0f, 1.0f - soft, s);
                    float mb = SmoothStep(1.0f, 1.0f - soft, s * 1.032f);

                    float body = 0.72f + 0.38f * SmoothStep(0.55f, 0.97f, s) + 0.025f * MathF::Sin(s * 26.0f);

                    float r = Math::Clamp(cr * mr * body, 0.0f, 1.0f);
                    float g = Math::Clamp(cg * mg * body, 0.0f, 1.0f);
                    float b = Math::Clamp(cb * mb * body, 0.0f, 1.0f);
                    float a = Math::Max(mr, Math::Max(mg, mb));

                    dst[o++] = (byte)(b * 255.0f);
                    dst[o++] = (byte)(g * 255.0f);
                    dst[o++] = (byte)(r * 255.0f);
                    dst[o++] = (byte)(a * 255.0f);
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

inline static Arr<Rgb> PaletteRgb =
        {
            {1.00f, 0.62f, 0.26f}, 
            {1.00f, 0.85f, 0.62f}, 
            {1.00f, 0.42f, 0.40f}, 
            {0.45f, 0.75f, 1.00f}, 
            {0.75f, 0.55f, 1.00f}  
        };

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitDiscs();
        }

void InitDiscs()
{
            auto rng = Mulberry32(0xD05Cu);
            int idx = 0;

            for (int i = 0; i < FarCount; i++, idx++)
            {
                float x = rng.Next() * Span;
                float z = rng.Next() * 0.12f;
                float yUp = Ridge(x, 1.0f) - 0.018f - MathF::Pow(rng.Next(), 2.2f) * 0.25f;
                _discs[idx] = Disc{ .X = x, .Y = 1.0f - yUp, .Z = z, .Intensity = 0.70f + rng.Next() * 0.70f, .ColorIdx = PickPalette(rng.Next() * 0.8f), .TwinkleSpeed = 0.4f + rng.Next() * 1.6f, .Phase = rng.Next(), .SpriteVariant = rng.Next() < 0.5f ? 0 : 1, .Angle = rng.Next() * 1.047f, .BandIdx = 12 + (Mod(i, 14)) };
            }

            for (int i = 0; i < MidCount; i++, idx++)
            {
                float x = rng.Next() * Span;
                float z = 0.30f + rng.Next() * 0.30f;
                float yUp = 0.02f + rng.Next() * 0.44f;
                _discs[idx] = Disc{ .X = x, .Y = 1.0f - yUp, .Z = z, .Intensity = 0.18f + rng.Next() * 0.16f, .ColorIdx = PickPalette(rng.Next()), .TwinkleSpeed = 0.30f, .Phase = rng.Next(), .SpriteVariant = rng.Next() < 0.45f ? 0 : 1, .Angle = rng.Next() * 1.047f, .BandIdx = 4 + (Mod(i, 12)) };
            }

            for (int i = 0; i < NearCount; i++, idx++)
            {
                float x = rng.Next() * Span;
                float z = 0.65f + rng.Next() * 0.35f;
                float yUp = rng.Next() * 0.95f;
                _discs[idx] = Disc{ .X = x, .Y = 1.0f - yUp, .Z = z, .Intensity = 0.06f + rng.Next() * 0.07f, .ColorIdx = PickPalette(rng.Next()), .TwinkleSpeed = 0.20f, .Phase = rng.Next(), .SpriteVariant = 1, .Angle = rng.Next() * 1.047f, .BandIdx = Mod(i, 6) };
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
                    _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;

                for (int i = 0; i < 24 && i < n; i++)
                {
                    float v = Math::Clamp(data.BandLevels[i] * 1.25f, 0.0f, 1.0f);
                    if (v > _vuLevels[i]) _vuLevels[i] += (v - _vuLevels[i]) * 0.52f;
                    else _vuLevels[i] = Math::Max(0.0f, _vuLevels[i] - dt * 1.35f);

                    if (_vuLevels[i] >= _vuPeaks[i]) _vuPeaks[i] = _vuLevels[i];
                    else _vuPeaks[i] = Math::Max(_vuLevels[i], _vuPeaks[i] - dt * 0.34f);
                }

                float bass = 0.0f, mid = 0.0f, treble = 0.0f;
                int b6 = Math::Clamp(n, 0, 6);
                int m6 = Math::Clamp(n - 10, 0, 6);
                int t6 = Math::Clamp(n - 20, 0, 6);
                for (int i = 0; i < b6; i++) bass += data.BandLevels[i];
                for (int i = 10; i < 10 + m6; i++) mid += data.BandLevels[i];
                for (int i = 20; i < 20 + t6; i++) treble += data.BandLevels[i];
                bass /= Math::Max(1, b6);
                mid /= Math::Max(1, m6);
                treble /= Math::Max(1, t6);

                _smoothBass += (bass - _smoothBass) * AudioSmooth;
                _smoothMid += (mid - _smoothMid) * AudioSmooth;
                _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
                _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;
            }

            float panSpeed = 0.0038f * (1.0f + _smoothBass * 1.1f);
            _pan += panSpeed * dt;
            if (_pan > Span * 100.0f) _pan -= Span * 100.0f;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0.0f || _height <= 0.0f) return;

            if (ds.Dpi > 0.0f && MathF::Abs(ds.Dpi - _dpi) > 0.1f)
                _dpi = ds.Dpi;

            {
                if (_device == nullptr) return;
                EnsureResources();

                DrawSkyAndSun(ds);
                DrawDefocusedHills(ds);
                DrawDisguisedBokehVu(ds);
                DrawBokehDiscs(ds);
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
                _skyBrush.Dispose(); _skyBrush = nullptr;
                _sunBrush.Dispose(); _sunBrush = nullptr;
                _hazeBrush.Dispose(); _hazeBrush = nullptr;
                _hillFarStrip.Dispose(); _hillFarStrip = nullptr;
                _hillNearStrip.Dispose(); _hillNearStrip = nullptr;
                for (int i = 0; i < _bokehSprites.Length; i++)
                {
                    _bokehSprites[i].Dispose();
                    _bokehSprites[i] = nullptr;
                }
                _device = nullptr;
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.06f;
            pipeline.FeedbackZoom = 1.0002f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.28f;
            pipeline.BloomBlur = 5.5f;
            pipeline.BloomThreshold = 0.22f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.38f;
            pipeline.NoiseGrainEnabled = true;
            pipeline.NoiseGrainAmount = 0.03f;
            pipeline.NightTintEnabled = false;
            pipeline.WaterRippleEnabled = false;
        }

void EnsureResources()
{
            if (_skyBrush == nullptr || MathF::Abs(_skyBrushH - _height) > 0.5f)
            {
                _skyBrush.Dispose();
                auto stops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.00f, .Color = Color::FromArgb(255, 3, 6, 22) },
                    CanvasGradientStop{ .Position = 0.36f, .Color = Color::FromArgb(255, 31, 18, 54) },
                    CanvasGradientStop{ .Position = 0.60f, .Color = Color::FromArgb(255, 128, 56, 56) },
                    CanvasGradientStop{ .Position = 0.72f, .Color = Color::FromArgb(255, 235, 128, 77) },
                    CanvasGradientStop{ .Position = 1.00f, .Color = Color::FromArgb(255, 18, 12, 28) }
                };
                _skyBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, stops); _o.StartPoint = Vector2(0, 0); _o.EndPoint = Vector2(0, _height); return _o; }();
                _skyBrushH = _height;
            }

            if (_sunBrush == nullptr)
            {
                auto stops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.00f, .Color = Color::FromArgb(145, 255, 130, 62) },
                    CanvasGradientStop{ .Position = 0.45f, .Color = Color::FromArgb(60, 255, 105, 48) },
                    CanvasGradientStop{ .Position = 1.00f, .Color = Color::FromArgb(0, 255, 90, 40) }
                };
                _sunBrush = CanvasRadialGradientBrush(_device, stops, CanvasEdgeBehavior::Clamp, CanvasAlphaMode::Premultiplied);
            }

            if (_hazeBrush == nullptr)
            {
                auto stops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.00f, .Color = Color::FromArgb(55, 255, 130, 66) },
                    CanvasGradientStop{ .Position = 1.00f, .Color = Color::FromArgb(0, 255, 128, 64) }
                };
                _hazeBrush = CanvasRadialGradientBrush(_device, stops, CanvasEdgeBehavior::Clamp, CanvasAlphaMode::Premultiplied);
            }

            EnsureBokehSprites();
            EnsureHillStrips();
        }

void EnsureBokehSprites()
{
            if (_bokehSprites[0] != nullptr) return;

            Arr<byte> buf = Arr<byte>(SpriteSize * SpriteSize * 4);
            for (int c = 0; c < PaletteCount; c++)
            {
                auto col = PaletteRgb[c];
                for (int variant = 0; variant < 2; variant++)
                {
                    float hexAmt = variant == 0 ? 0.18f : 0.62f;
                    BakeBokehSprite(buf, col.r, col.g, col.b, hexAmt);
                    _bokehSprites[c * 2 + variant] = CanvasBitmap::CreateFromBytes(
                        _device, buf, SpriteSize, SpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);
                }
            }
        }

void EnsureHillStrips()
{
            float stripW = MathF::Max(64.0f, _width * Span);
            float stripH = MathF::Max(64.0f, _height * 0.55f);
            if (_hillFarStrip != nullptr &&
                MathF::Abs(_hillStripW - stripW) < 1.0f &&
                MathF::Abs(_hillStripH - stripH) < 1.0f &&
                MathF::Abs(_hillStripDpi - _dpi) < 0.1f)
            {
                return;
            }

            _hillFarStrip.Dispose();
            _hillNearStrip.Dispose();
            _hillStripW = stripW;
            _hillStripH = stripH;
            _hillStripDpi = _dpi;

            _hillFarStrip = BakeHillStrip(stripW, stripH, false);
            _hillNearStrip = BakeHillStrip(stripW, stripH, true);
        }

CanvasRenderTarget BakeHillStrip(float stripW, float stripH, bool isNear)
{
            auto raw = CanvasRenderTarget(_device, stripW, stripH, _dpi);
            auto blurred = CanvasRenderTarget(_device, stripW, stripH, _dpi);
            { Finally _last([&] {
                raw.Dispose();
            }); {
                { auto sds = raw.CreateDrawingSession();
                    sds.Clear(Colors::Transparent);
                    { auto pb = CanvasPathBuilder(_device);
                        constexpr int segs = 128;
                        pb.BeginFigure(0.0f, stripH);
                        for (int i = 0; i <= segs; i++)
                        {
                            float u = i / (float)segs;
                            float xWorld = u * Span;
                            float yUp = isNear
                                ? Ridge(xWorld, 1.0f)
                                : Ridge(xWorld * 0.8f + 0.3f, 0.7f) + 0.035f;
                            
                            float screenY = (1.0f - yUp) * _height;
                            float localY = screenY - (_height - stripH);
                            pb.AddLine(u * stripW, localY);
                        }
                        pb.AddLine(stripW, stripH);
                        pb.EndFigure(CanvasFigureLoop::Closed);
                        { auto geom = CanvasGeometry::CreatePath(pb);
                            Color hillCol = isNear
                                ? Color::FromArgb(255, 11, 9, 22)
                                : Color::FromArgb(218, 51, 26, 46);
                            sds.FillGeometry(geom, hillCol);
                        }
                    }
                }

                { auto blur = [&] { auto _o = GaussianBlurEffect{}; _o.Source = raw; _o.BlurAmount = isNear ? Math::Max(8.0f, _height * 0.018f) : Math::Max(5.0f, _height * 0.010f); _o.BorderMode = EffectBorderMode::Hard; _o.Optimization = EffectOptimization::Speed; return _o; }(); { auto bds = blurred.CreateDrawingSession();
                    bds.Clear(Colors::Transparent);
                    bds.DrawImage(blur);
                } }
            } }
            return blurred;
        }

void DrawSkyAndSun(CanvasDrawingSession ds)
{
            ds.FillRectangle(0, 0, _width, _height, _skyBrush);

            float sunX = _width * 0.68f;
            float sunY = _height * 0.70f;
            float sunR = _height * (0.42f + _smoothBass * 0.08f + _smoothBeat * 0.04f);
            _sunBrush.Center = Vector2(sunX, sunY);
            _sunBrush.RadiusX = sunR * 1.35f;
            _sunBrush.RadiusY = sunR;
            _sunBrush.Opacity = Math::Clamp(0.82f + _smoothBass * 0.25f + _smoothBeat * 0.15f, 0.0f, 1.0f);
            ds.FillEllipse(sunX, sunY, sunR * 1.35f, sunR, _sunBrush);
        }

void DrawDefocusedHills(CanvasDrawingSession ds)
{
            float topY = _height - _hillStripH;

            if (_hillFarStrip != nullptr)
            {
                float offF = ModF(_pan * 0.35f, Span) * _width;
                ds.DrawImage(_hillFarStrip, Vector2(-offF, topY));
                ds.DrawImage(_hillFarStrip, Vector2(-offF + _hillStripW, topY));
            }

            float hazeY = _height * 0.70f;
            _hazeBrush.Center = Vector2(_width * 0.5f, hazeY);
            _hazeBrush.RadiusX = _width * 0.70f;
            _hazeBrush.RadiusY = _height * 0.09f;
            _hazeBrush.Opacity = Math::Clamp(0.55f + _smoothBass * 0.35f + _smoothMid * 0.2f, 0.0f, 1.0f);
            ds.FillEllipse(_width * 0.5f, hazeY, _width * 0.70f, _height * 0.09f, _hazeBrush);

            if (_hillNearStrip != nullptr)
            {
                float offN = ModF(_pan + 0.2f, Span) * _width;
                ds.DrawImage(_hillNearStrip, Vector2(-offN, topY));
                ds.DrawImage(_hillNearStrip, Vector2(-offN + _hillStripW, topY));
            }
        }

void DrawDisguisedBokehVu(CanvasDrawingSession ds)
{
            auto srcRect = Rect(0, 0, SpriteSize, SpriteSize);
            constexpr int cols = 24;
            constexpr int maxDots = 9;
            float marginX = _width * 0.06f;
            float usableW = _width - marginX * 2.0f;
            float colStep = usableW / cols;
            float baseY = _height * 0.965f;
            float maxBarH = _height * 0.25f;
            float orbR = Math::Clamp(colStep * 0.34f, 5.0f, 18.0f);

            for (int c = 0; c < cols; c++)
            {
                float lvl = _vuLevels[c];
                float peak = _vuPeaks[c];
                if (peak < 0.03f) continue;

                float cx = marginX + (c + 0.5f) * colStep;
                
                int palIdx = c < 8 ? 0 : c < 14 ? 1 : c < 19 ? 2 : c < 22 ? 3 : 4;
                auto sprite = _bokehSprites[palIdx * 2];
                if (sprite == nullptr) continue;

                int litDots = (int)MathF::Floor(lvl * maxDots);
                for (int s = 0; s < litDots; s++)
                {
                    float frac = (s + 0.5f) / maxDots;
                    float cy = baseY - frac * maxBarH;
                    float a = (0.11f + 0.16f * frac) * (0.85f + lvl * 0.35f);
                    float r = orbR * (0.85f + 0.25f * frac);
                    ds.DrawImage(sprite,
                        Rect(cx - r, cy - r, r * 2.0f, r * 2.0f),
                        srcRect, a, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                }

                if (peak > 0.10f)
                {
                    float py = baseY - peak * maxBarH;
                    float pr = orbR * 0.95f;
                    auto peakSprite = _bokehSprites[1 * 2]; 
                    if (peakSprite != nullptr)
                    {
                        ds.DrawImage(peakSprite,
                            Rect(cx - pr, py - pr, pr * 2.0f, pr * 2.0f),
                            srcRect, 0.26f, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                    }
                }
            }
        }

void DrawBokehDiscs(CanvasDrawingSession ds)
{
            auto prevTransform = ds.Transform;
            auto srcRect = Rect(0, 0, SpriteSize, SpriteSize);

            for (int i = 0; i < TotalDiscs; i++)
            {
                Disc& d = _discs[i];
                float z = d.Z;
                float band = _smoothBands[d.BandIdx];

                float xNorm = ModF(d.X - _pan * (1.0f + Math::Max(z - 0.15f, 0.0f) * 1.6f), Span) - 0.2f;
                float cx = xNorm * _width;
                float baseR = (0.0065f + (0.11f - 0.0065f) * z * z) * _height;
                float r = baseR * (1.0f + band * (0.18f + z * 0.22f) + _smoothBeat * z * 0.08f);

                if (cx + r < -8.0f || cx - r > _width + 8.0f) continue;

                float yFloat = (d.Y - 0.012f * z * MathF::Sin(_time * 0.18f + d.X * 31.0f)) * _height;
                float twinkle = (0.55f + 0.45f * MathF::Sin(_time * d.TwinkleSpeed + d.Phase * Tau));
                float tw = twinkle + (1.0f - twinkle) * z;
                float audioBoost = 0.85f + band * (0.55f + (1.0f - z) * 0.45f) + _smoothBeat * 0.18f;
                float opacity = Math::Clamp(d.Intensity * tw * audioBoost, 0.01f, 1.0f);

                auto sprite = _bokehSprites[d.ColorIdx * 2 + d.SpriteVariant];
                if (sprite == nullptr) continue;

                float drawR = r * 1.12f;
                if (d.SpriteVariant == 1 && r > 10.0f)
                {
                    ds.Transform = Matrix3x2::CreateRotation(d.Angle, Vector2(cx, yFloat)) * prevTransform;
                    ds.DrawImage(sprite,
                        Rect(cx - drawR, yFloat - drawR, drawR * 2.0f, drawR * 2.0f),
                        srcRect, opacity, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                    ds.Transform = prevTransform;
                }
                else
                {
                    ds.DrawImage(sprite,
                        Rect(cx - drawR, yFloat - drawR, drawR * 2.0f, drawR * 2.0f),
                        srcRect, opacity, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                }
            }
            ds.Transform = prevTransform;
        }

Arr<Disc> _discs = Arr<Disc>(TotalDiscs);
Arr<float> _smoothBands = Arr<float>(26);
Arr<float> _vuLevels = Arr<float>(24);
Arr<float> _vuPeaks = Arr<float>(24);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
float _time{};
float _pan{};
float _width{}, _height{};
float _dpi = 96.0f;
CanvasDevice _device{};
CanvasLinearGradientBrush _skyBrush{};
float _skyBrushH{};
CanvasRadialGradientBrush _sunBrush{};
CanvasRadialGradientBrush _hazeBrush{};
Arr<CanvasBitmap> _bokehSprites = Arr<CanvasBitmap>(PaletteCount * 2);
CanvasRenderTarget _hillFarStrip{};
CanvasRenderTarget _hillNearStrip{};
float _hillStripW{}, _hillStripH{}, _hillStripDpi{};
};
}

std::unique_ptr<IAudioVisualizer> MakeBokehDusk()
{
    return std::make_unique<BokehDuskVisualizer>();
}
}
