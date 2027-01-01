// Made from FireflyBokehVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class FireflyBokehVisualizer final : public IAudioVisualizer
{
public:
static constexpr int StarCount = 72;
static constexpr int FireflyCount = 68;
static constexpr int TrailLen = 11;
static constexpr int BokehCount = 26;
static constexpr int SpriteSize = 96;
static constexpr float AudioSmooth = 0.22f;

struct Star
{
float X{}, Y{}, Size{}, Phase{}, Speed{};
};

struct Firefly
{
float BaseX{}, BaseY{};
float FreqX1{}, FreqX2{}, FreqY1{}, FreqY2{};
float PhaseA{}, PhaseB{}, BlinkSpeed{}, BlinkPhase{};
float Depth{};
int ColorVariant{};
int BandIdx{};
float CurX{}, CurY{}, CurAlpha{};
};

struct BokehOrb
{
float X{}, Y{}, Radius{}, Phase{}, BlinkSpeed{}, Alpha{};
int ColorVariant{};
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

static void BakeFireflyGlow(Arr<byte> dst, float cr, float cg, float cb)
{
            float half = SpriteSize * 0.5f;
            int o = 0;
            for (int y = 0; y < SpriteSize; y++)
            {
                float dy = (y + 0.5f - half) / half;
                for (int x = 0; x < SpriteSize; x++)
                {
                    float dx = (x + 0.5f - half) / half;
                    float d = MathF::Sqrt(dx * dx + dy * dy);
                    float core = MathF::Exp(-d * d * 28.0f);
                    float halo = MathF::Exp(-d * 4.5f) * 0.42f * SmoothStep(1.0f, 0.70f, d);
                    float v = Math::Clamp(core + halo, 0.0f, 1.0f);
                    
                    float r = Math::Clamp((cr + (1.0f - cr) * core * 0.65f) * v, 0.0f, 1.0f);
                    float g = Math::Clamp((cg + (1.0f - cg) * core * 0.65f) * v, 0.0f, 1.0f);
                    float b = Math::Clamp((cb + (1.0f - cb) * core * 0.65f) * v, 0.0f, 1.0f);
                    dst[o++] = (byte)(b * 255.0f);
                    dst[o++] = (byte)(g * 255.0f);
                    dst[o++] = (byte)(r * 255.0f);
                    dst[o++] = (byte)(v * 255.0f);
                }
            }
        }

static void BakeBokehDisc(Arr<byte> dst, float cr, float cg, float cb)
{
            float half = SpriteSize * 0.5f;
            int o = 0;
            for (int y = 0; y < SpriteSize; y++)
            {
                float dy = (y + 0.5f - half) / half;
                for (int x = 0; x < SpriteSize; x++)
                {
                    float dx = (x + 0.5f - half) / half;
                    float d = MathF::Sqrt(dx * dx + dy * dy);
                    float disc = SmoothStep(1.0f, 0.84f, d) * (0.60f + 0.40f * SmoothStep(0.30f, 0.96f, d));
                    dst[o++] = (byte)(Math::Clamp(cb * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(cg * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(cr * disc, 0.0f, 1.0f) * 255.0f);
                    dst[o++] = (byte)(Math::Clamp(disc, 0.0f, 1.0f) * 255.0f);
                }
            }
        }

static float HashNoise1D(float x)
{
            int i = (int)MathF::Floor(x);
            float f = x - i;
            float u = f * f * (3.0f - 2.0f * f);
            float a = Hash1(i), b = Hash1(i + 1);
            return a + (b - a) * u;
        }

static float Fbm1D(float x)
{
            float v = 0.0f, amp = 0.5f, freq = 1.0f;
            for (int i = 0; i < 4; i++)
            {
                v += amp * HashNoise1D(x * freq + i * 19.7f);
                freq *= 2.02f;
                amp *= 0.5f;
            }
            return v;
        }

static float Hash1(int p)
{
            
            {
                uint h = (uint)(p * 747796405 + 2891336453);
                h = ((h >> ((int)(h >> 28) + 4)) ^ h) * 277803737u;
                return ((h >> 22) ^ h) * (1.0f / 4294967296.0f);
            }
        }

static float SmoothStep(float e0, float e1, float x)
{
            float t = Math::Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

static float ModF(float a, float n)
{ float r = Mod(a, n); return r < 0.0f ? r + n : r; }

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitEntities();
        }

void InitEntities()
{
            auto rng = Mulberry32(0xF1F1E5u);

            for (int i = 0; i < StarCount; i++)
            {
                _stars[i] = Star{ .X = rng.Next(), .Y = 0.03f + rng.Next() * 0.40f, .Size = 1.2f + rng.Next() * 2.0f, .Phase = rng.Next() * MathF::PI * 2.0f, .Speed = 0.5f + rng.Next() * 1.1f };
            }

            for (int i = 0; i < FireflyCount; i++)
            {
                
                float y = 0.48f + rng.Next() * 0.46f;
                float depth = Math::Clamp((y - 0.46f) / 0.48f, 0.0f, 1.0f);
                _flies[i] = Firefly{ .BaseX = 0.04f + rng.Next() * 0.92f, .BaseY = y, .FreqX1 = 0.14f + rng.Next() * 0.12f, .FreqX2 = 0.90f + rng.Next() * 0.55f, .FreqY1 = 0.11f + rng.Next() * 0.10f, .FreqY2 = 1.05f + rng.Next() * 0.45f, .PhaseA = rng.Next() * 40.0f, .PhaseB = rng.Next() * 25.0f, .BlinkSpeed = 0.45f + rng.Next() * 0.45f, .BlinkPhase = rng.Next() * 60.0f, .Depth = depth, .ColorVariant = rng.Next() < 0.55f ? 0 : 1, .BandIdx = 6 + (Mod(i, 18)) };
            }

            for (int i = 0; i < BokehCount; i++)
            {
                _bokeh[i] = BokehOrb{ .X = rng.Next() * 1.3f, .Y = 0.20f + rng.Next() * 0.78f, .Radius = 0.045f + rng.Next() * 0.065f, .Phase = rng.Next() * 50.0f, .BlinkSpeed = 0.20f + rng.Next() * 0.18f, .Alpha = 0.055f + rng.Next() * 0.075f, .ColorVariant = rng.Next() < 0.5f ? 0 : 1, .BandIdx = Mod(i, 10) };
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
                    if (v > _vuLevels[i]) _vuLevels[i] += (v - _vuLevels[i]) * 0.50f;
                    else _vuLevels[i] = Math::Max(0.0f, _vuLevels[i] - dt * 1.30f);

                    if (_vuLevels[i] >= _vuPeaks[i]) _vuPeaks[i] = _vuLevels[i];
                    else _vuPeaks[i] = Math::Max(_vuLevels[i], _vuPeaks[i] - dt * 0.32f);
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
                _smoothBeat += (data.Beat - _smoothBeat) * 0.36f;
            }

            _flyClock += dt * (1.0f + _smoothMid * 0.55f + _smoothBeat * 0.35f);
            float t = _flyClock;

            _trailHead = Mod((_trailHead + 1), TrailLen);
            for (int i = 0; i < FireflyCount; i++)
            {
                Firefly& f = _flies[i];
                float band = _smoothBands[f.BandIdx];
                float wanderX = 0.048f * MathF::Sin(t * f.FreqX1 + f.PhaseA) + 0.012f * MathF::Sin(t * f.FreqX2 + f.PhaseB);
                float wanderY = 0.042f * MathF::Cos(t * f.FreqY1 + f.PhaseB) + 0.010f * MathF::Cos(t * f.FreqY2 + f.PhaseA);

                float x = f.BaseX + wanderX * (0.85f + f.Depth * 0.45f);
                float y = f.BaseY + wanderY * (0.85f + f.Depth * 0.45f);

                float blink = 0.12f + 0.88f * SmoothStep(-0.30f, 0.88f, MathF::Sin(_time * f.BlinkSpeed + f.BlinkPhase));
                float alpha = Math::Clamp(blink * (0.72f + band * 0.70f + _smoothBeat * 0.25f), 0.05f, 1.0f);

                f.CurX = x;
                f.CurY = y;
                f.CurAlpha = alpha;

                if (!_trailsSeeded)
                {
                    int row = i * TrailLen;
                    for (int k = 0; k < TrailLen; k++)
                    {
                        _trailX[row + k] = x;
                        _trailY[row + k] = y;
                        _trailA[row + k] = alpha;
                    }
                }
                else
                {
                    int slot = i * TrailLen + _trailHead;
                    _trailX[slot] = x;
                    _trailY[slot] = y;
                    _trailA[slot] = alpha;
                }
            }
            _trailsSeeded = true;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0.0f || _height <= 0.0f) return;

            if (ds.Dpi > 0.0f && MathF::Abs(ds.Dpi - _dpi) > 0.1f)
                _dpi = ds.Dpi;

            {
                if (_device == nullptr) return;
                EnsureResources();

                DrawSkyAndAurora(ds);
                DrawStars(ds);
                if (_treeBackdrop != nullptr) ds.DrawImage(_treeBackdrop);
                DrawDisguisedMeadowVu(ds);
                DrawFireflies(ds);
                DrawForegroundGrass(ds);
                DrawNearLensBokeh(ds);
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
                _horizonGlowBrush.Dispose(); _horizonGlowBrush = nullptr;
                _meadowBrush.Dispose(); _meadowBrush = nullptr;
                _auroraBrush.Dispose(); _auroraBrush = nullptr;
                _glowLime.Dispose(); _glowLime = nullptr;
                _glowGold.Dispose(); _glowGold = nullptr;
                _bokehLime.Dispose(); _bokehLime = nullptr;
                _bokehGold.Dispose(); _bokehGold = nullptr;
                _treeBackdrop.Dispose(); _treeBackdrop = nullptr;
                _fgGrassSprite.Dispose(); _fgGrassSprite = nullptr;
                _device = nullptr;
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.0f; 
            pipeline.FeedbackZoom = 1.0f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.45f;
            pipeline.BloomBlur = 5.0f;
            pipeline.BloomThreshold = 0.18f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.36f;
            pipeline.NoiseGrainEnabled = true;
            pipeline.NoiseGrainAmount = 0.028f;
            pipeline.NightTintEnabled = false;
            pipeline.WaterRippleEnabled = false;
        }

void EnsureResources()
{
            if (_skyBrush == nullptr || MathF::Abs(_cachedBgH - _height) > 0.5f)
            {
                _skyBrush.Dispose();
                auto skyStops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.00f, .Color = Color::FromArgb(255, 5, 8, 23) },
                    CanvasGradientStop{ .Position = 0.38f, .Color = Color::FromArgb(255, 16, 22, 46) },
                    CanvasGradientStop{ .Position = 0.58f, .Color = Color::FromArgb(255, 76, 51, 61) },
                    CanvasGradientStop{ .Position = 1.00f, .Color = Color::FromArgb(255, 8, 13, 18) }
                };
                _skyBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, skyStops); _o.StartPoint = Vector2(0, 0); _o.EndPoint = Vector2(0, _height); return _o; }();

                _meadowBrush.Dispose();
                auto mStops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(255, 12, 19, 22) },
                    CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 4, 7, 9) }
                };
                _meadowBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, mStops); _o.StartPoint = Vector2(0, _height * 0.60f); _o.EndPoint = Vector2(0, _height); return _o; }();

                _auroraBrush.Dispose();
                auto aStops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.00f, .Color = Color::FromArgb(0, 82, 51, 140) },
                    CanvasGradientStop{ .Position = 0.30f, .Color = Color::FromArgb(105, 82, 51, 140) },
                    CanvasGradientStop{ .Position = 0.62f, .Color = Color::FromArgb(150, 26, 140, 102) },
                    CanvasGradientStop{ .Position = 1.00f, .Color = Color::FromArgb(0, 26, 140, 102) }
                };
                _auroraBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, aStops); _o.StartPoint = Vector2(0, _height * 0.14f); _o.EndPoint = Vector2(0, _height * 0.44f); return _o; }();

                _cachedBgH = _height;
            }

            if (_horizonGlowBrush == nullptr)
            {
                auto hStops = Arr<CanvasGradientStop>{
                    CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(115, 138, 72, 34) },
                    CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(0, 128, 66, 30) }
                };
                _horizonGlowBrush = CanvasRadialGradientBrush(_device, hStops, CanvasEdgeBehavior::Clamp, CanvasAlphaMode::Premultiplied);
            }

            EnsureSprites();
            EnsureSceneLayers();
        }

void EnsureSprites()
{
            if (_glowLime != nullptr) return;
            Arr<byte> buf = Arr<byte>(SpriteSize * SpriteSize * 4);

            BakeFireflyGlow(buf, 0.80f, 1.00f, 0.40f);
            _glowLime = CanvasBitmap::CreateFromBytes(_device, buf, SpriteSize, SpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);

            BakeFireflyGlow(buf, 1.00f, 0.85f, 0.40f);
            _glowGold = CanvasBitmap::CreateFromBytes(_device, buf, SpriteSize, SpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);

            BakeBokehDisc(buf, 0.75f, 1.00f, 0.45f);
            _bokehLime = CanvasBitmap::CreateFromBytes(_device, buf, SpriteSize, SpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);

            BakeBokehDisc(buf, 1.00f, 0.78f, 0.42f);
            _bokehGold = CanvasBitmap::CreateFromBytes(_device, buf, SpriteSize, SpriteSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, 96.0f);
        }

void EnsureSceneLayers()
{
            if (_treeBackdrop != nullptr &&
                MathF::Abs(_bgW - _width) < 1.0f &&
                MathF::Abs(_bgH - _height) < 1.0f &&
                MathF::Abs(_bgDpi - _dpi) < 0.1f)
            {
                return;
            }

            _treeBackdrop.Dispose();
            _fgGrassSprite.Dispose();
            _bgW = _width;
            _bgH = _height;
            _bgDpi = _dpi;

            auto rawTrees = CanvasRenderTarget(_device, _width, _height, _dpi);
            _treeBackdrop = CanvasRenderTarget(_device, _width, _height, _dpi);
            { Finally _last([&] {
                rawTrees.Dispose();
            }); {
                { auto sds = rawTrees.CreateDrawingSession();
                    sds.Clear(Colors::Transparent);
                    { auto pb = CanvasPathBuilder(_device);
                        constexpr int segs = 160;
                        pb.BeginFigure(0.0f, _height);
                        for (int i = 0; i <= segs; i++)
                        {
                            float u = i / (float)segs;
                            float px = (u - 0.5f) * (_width / Math::Max(1.0f, _height));
                            float canopy = 0.53f
                                - 0.068f * Fbm1D(px * 2.6f + 3.0f)
                                - 0.036f * MathF::Pow(Fbm1D(px * 11.0f + 7.0f), 2.0f);
                            pb.AddLine(u * _width, canopy * _height);
                        }
                        pb.AddLine(_width, _height);
                        pb.EndFigure(CanvasFigureLoop::Closed);
                        { auto geom = CanvasGeometry::CreatePath(pb); sds.FillGeometry(geom, Color::FromArgb(255, 8, 10, 19)); }
                    }
                }

                { auto blur = [&] { auto _o = GaussianBlurEffect{}; _o.Source = rawTrees; _o.BlurAmount = Math::Max(4.0f, _height * 0.008f); _o.BorderMode = EffectBorderMode::Hard; _o.Optimization = EffectOptimization::Speed; return _o; }(); { auto bds = _treeBackdrop.CreateDrawingSession();
                    bds.Clear(Colors::Transparent);
                    bds.DrawImage(blur);

                    { auto pb = CanvasPathBuilder(_device);
                        constexpr int segs = 180;
                        pb.BeginFigure(0.0f, _height);
                        for (int i = 0; i <= segs; i++)
                        {
                            float u = i / (float)segs;
                            float px = (u - 0.5f) * (_width / Math::Max(1.0f, _height));
                            float n = HashNoise1D(px * 70.0f);
                            float y = (0.63f - 0.035f * MathF::Sin(px * 1.3f + 0.5f) - 0.011f * n * n) * _height;
                            pb.AddLine(u * _width, y);
                        }
                        pb.AddLine(_width, _height);
                        pb.EndFigure(CanvasFigureLoop::Closed);
                        { auto geom = CanvasGeometry::CreatePath(pb);
                            bds.FillGeometry(geom, _meadowBrush);
                            bds.DrawGeometry(geom, Color::FromArgb(40, 120, 96, 70), 1.5f);
                        }
                    }
                } }
            } }

            float fgW = _width * 1.12f;
            float fgH = _height * 0.42f;
            auto rawGrass = CanvasRenderTarget(_device, fgW, fgH, _dpi);
            _fgGrassSprite = CanvasRenderTarget(_device, fgW, fgH, _dpi);
            { Finally _last([&] {
                rawGrass.Dispose();
            }); {
                { auto gds = rawGrass.CreateDrawingSession();
                    gds.Clear(Colors::Transparent);
                    { auto pb = CanvasPathBuilder(_device);
                        constexpr int segs = 220;
                        pb.BeginFigure(0.0f, fgH);
                        for (int i = 0; i <= segs; i++)
                        {
                            float u = i / (float)segs;
                            float x = (u - 0.5f) * (fgW / Math::Max(1.0f, _height));
                            float b1 = MathF::Pow(Math::Max(0.0f, MathF::Sin(x * 6.3f + 1.0f)), 14.0f);
                            float b2 = MathF::Pow(Math::Max(0.0f, MathF::Sin(x * 11.7f + 2.0f)), 18.0f);
                            float b3 = MathF::Pow(Math::Max(0.0f, MathF::Sin(x * 17.9f + 4.0f)), 22.0f);
                            float bladeH = (0.04f + 0.04f * MathF::Sin(x * 2.1f) + 0.26f * b1 + 0.18f * b2 + 0.12f * b3) * _height;
                            pb.AddLine(u * fgW, fgH - bladeH);
                        }
                        pb.AddLine(fgW, fgH);
                        pb.EndFigure(CanvasFigureLoop::Closed);
                        { auto geom = CanvasGeometry::CreatePath(pb); gds.FillGeometry(geom, Color::FromArgb(245, 2, 3, 4)); }
                    }
                }
                { auto blur = [&] { auto _o = GaussianBlurEffect{}; _o.Source = rawGrass; _o.BlurAmount = Math::Max(10.0f, _height * 0.018f); _o.BorderMode = EffectBorderMode::Hard; _o.Optimization = EffectOptimization::Speed; return _o; }(); { auto bds = _fgGrassSprite.CreateDrawingSession();
                    bds.Clear(Colors::Transparent);
                    bds.DrawImage(blur);
                } }
            } }
        }

void DrawSkyAndAurora(CanvasDrawingSession ds)
{
            ds.FillRectangle(0, 0, _width, _height, _skyBrush);

            float hy = _height * 0.56f;
            _horizonGlowBrush.Center = Vector2(_width * 0.5f, hy);
            _horizonGlowBrush.RadiusX = _width * 0.72f;
            _horizonGlowBrush.RadiusY = _height * (0.14f + _smoothBass * 0.03f);
            _horizonGlowBrush.Opacity = Math::Clamp(0.68f + _smoothBass * 0.25f, 0.0f, 1.0f);
            ds.FillEllipse(_width * 0.5f, hy, _width * 0.72f, _height * 0.16f, _horizonGlowBrush);

            constexpr int strips = 48;
            float colW = _width / strips;
            float auroraEnergy = 0.52f + _smoothMid * 0.55f + _smoothBass * 0.25f + _smoothBeat * 0.20f;
            for (int i = 0; i < strips; i++)
            {
                float u = (i + 0.5f) / strips;
                float px = (u - 0.5f) * 1.8f;
                float yCenter = 0.28f - 0.05f * MathF::Sin(px * 1.8f + _time * 0.10f) - 0.025f * MathF::Sin(px * 4.3f - _time * 0.14f);
                float streak = 0.35f + 0.65f * MathF::Pow(0.5f + 0.5f * MathF::Sin(px * 6.5f + _time * 0.18f + MathF::Sin(px * 2.7f - _time * 0.09f)), 1.6f);
                float band = _smoothBands[i * 26 / strips];
                float h = _height * (0.14f + 0.10f * streak + band * 0.07f);
                float yTop = yCenter * _height - h * 0.5f;

                _auroraBrush.StartPoint = Vector2(0, yTop);
                _auroraBrush.EndPoint = Vector2(0, yTop + h);
                _auroraBrush.Opacity = Math::Clamp(streak * auroraEnergy * (0.28f + band * 0.35f), 0.02f, 0.75f);
                ds.FillRectangle(i * colW, yTop, colW + 1.2f, h, _auroraBrush);
            }
        }

void DrawStars(CanvasDrawingSession ds)
{
            float trebleBoost = 0.70f + _smoothTreble * 0.45f;
            for (int i = 0; i < StarCount; i++)
            {
                Star& s = _stars[i];
                float tw = 0.55f + 0.45f * MathF::Sin(_time * s.Speed + s.Phase);
                byte a = (byte)Math::Clamp(tw * trebleBoost * 155.0f, 12.0f, 220.0f);
                ds.FillCircle(s.X * _width, s.Y * _height, s.Size * 0.6f, Color::FromArgb(a, 195, 210, 255));
            }
        }

void DrawDisguisedMeadowVu(CanvasDrawingSession ds)
{
            if (_glowLime == nullptr || _glowGold == nullptr) return;
            auto srcRect = Rect(0, 0, SpriteSize, SpriteSize);
            constexpr int cols = 24;
            constexpr int maxDots = 8;
            float marginX = _width * 0.06f;
            float colStep = (_width - marginX * 2.0f) / cols;
            float baseY = _height * 0.65f;
            float maxBarH = _height * 0.22f;
            float dotR = Math::Clamp(_height * 0.0085f, 4.0f, 11.0f);

            for (int c = 0; c < cols; c++)
            {
                float lvl = _vuLevels[c];
                float peak = _vuPeaks[c];
                if (peak < 0.03f) continue;

                float baseX = marginX + (c + 0.5f) * colStep;
                auto sprite = (c & 1) == 0 ? _glowLime : _glowGold;

                int lit = (int)MathF::Floor(lvl * maxDots);
                for (int s = 0; s < lit; s++)
                {
                    float frac = (s + 0.5f) / maxDots;
                    
                    float sway = MathF::Sin(_time * 1.6f + c * 0.9f + s * 0.7f) * colStep * 0.14f;
                    float cx = baseX + sway;
                    float cy = baseY - frac * maxBarH;
                    float a = (0.14f + 0.16f * frac) * (0.85f + lvl * 0.3f);
                    float r = dotR * (0.75f + 0.35f * (1.0f - frac));
                    ds.DrawImage(sprite,
                        Rect(cx - r, cy - r, r * 2.0f, r * 2.0f),
                        srcRect, a, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                }

                if (peak > 0.10f)
                {
                    float swayP = MathF::Sin(_time * 1.9f + c * 1.1f) * colStep * 0.14f;
                    float px = baseX + swayP;
                    float py = baseY - peak * maxBarH;
                    float pr = dotR * 1.15f;
                    ds.DrawImage(_glowGold,
                        Rect(px - pr, py - pr, pr * 2.0f, pr * 2.0f),
                        srcRect, 0.36f, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                }
            }
        }

void DrawFireflies(CanvasDrawingSession ds)
{
            auto srcRect = Rect(0, 0, SpriteSize, SpriteSize);

            for (int i = 0; i < FireflyCount; i++)
            {
                Firefly& f = _flies[i];
                auto sprite = f.ColorVariant == 0 ? _glowLime : _glowGold;
                if (sprite == nullptr) continue;

                float baseR = _height * (0.008f + f.Depth * 0.011f);
                int row = i * TrailLen;

                for (int age = TrailLen - 1; age >= 1; age--)
                {
                    int slot = Mod((_trailHead - age + TrailLen), TrailLen);
                    float fade = (1.0f - age / (float)TrailLen);
                    float a = _trailA[row + slot] * fade * fade * 0.42f;
                    if (a < 0.02f) continue;

                    float tx = _trailX[row + slot] * _width;
                    float ty = _trailY[row + slot] * _height;
                    float tr = baseR * (0.55f + 0.45f * fade);
                    ds.DrawImage(sprite,
                        Rect(tx - tr, ty - tr, tr * 2.0f, tr * 2.0f),
                        srcRect, a, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                }

                float cx = f.CurX * _width;
                float cy = f.CurY * _height;
                float r = baseR * (1.0f + _smoothBands[f.BandIdx] * 0.35f + _smoothBeat * 0.15f);
                ds.DrawImage(sprite,
                    Rect(cx - r, cy - r, r * 2.0f, r * 2.0f),
                    srcRect, f.CurAlpha, CanvasImageInterpolation::Linear, CanvasComposite::Add);
            }
        }

void DrawForegroundGrass(CanvasDrawingSession ds)
{
            if (_fgGrassSprite == nullptr) return;
            float sway = MathF::Sin(_time * 0.55f) * _width * (0.012f + _smoothBass * 0.008f);
            float x = -_width * 0.06f + sway;
            float y = _height - (float)_fgGrassSprite.Size.Height;
            ds.DrawImage(_fgGrassSprite, Vector2(x, y));
        }

void DrawNearLensBokeh(CanvasDrawingSession ds)
{
            auto srcRect = Rect(0, 0, SpriteSize, SpriteSize);
            for (int i = 0; i < BokehCount; i++)
            {
                BokehOrb& b = _bokeh[i];
                auto sprite = b.ColorVariant == 0 ? _bokehLime : _bokehGold;
                if (sprite == nullptr) continue;

                float band = _smoothBands[b.BandIdx];
                float xNorm = ModF(b.X - _time * 0.0045f + 0.025f * MathF::Sin(_time * 0.08f + b.Phase), 1.3f) - 0.15f;
                float yNorm = b.Y + 0.020f * MathF::Cos(_time * 0.06f + b.Phase * 0.7f);
                float blink = SmoothStep(0.05f, 0.95f, MathF::Sin(_time * b.BlinkSpeed + b.Phase));
                float a = Math::Clamp(b.Alpha * (0.35f + 0.65f * blink) * (0.9f + band * 0.8f + _smoothBeat * 0.3f), 0.0f, 0.45f);
                if (a < 0.01f) continue;

                float r = b.Radius * _height * (1.0f + band * 0.18f + _smoothBeat * 0.08f);
                float cx = xNorm * _width;
                float cy = yNorm * _height;
                ds.DrawImage(sprite,
                    Rect(cx - r, cy - r, r * 2.0f, r * 2.0f),
                    srcRect, a, CanvasImageInterpolation::Linear, CanvasComposite::Add);
            }
        }

Arr<Star> _stars = Arr<Star>(StarCount);
Arr<Firefly> _flies = Arr<Firefly>(FireflyCount);
Arr<float> _trailX = Arr<float>(FireflyCount * TrailLen);
Arr<float> _trailY = Arr<float>(FireflyCount * TrailLen);
Arr<float> _trailA = Arr<float>(FireflyCount * TrailLen);
int _trailHead{};
bool _trailsSeeded{};
Arr<BokehOrb> _bokeh = Arr<BokehOrb>(BokehCount);
Arr<float> _smoothBands = Arr<float>(26);
Arr<float> _vuLevels = Arr<float>(24);
Arr<float> _vuPeaks = Arr<float>(24);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
float _time{};
float _flyClock{};
float _width{}, _height{};
float _dpi = 96.0f;
CanvasDevice _device{};
CanvasLinearGradientBrush _skyBrush{};
CanvasRadialGradientBrush _horizonGlowBrush{};
CanvasLinearGradientBrush _meadowBrush{};
CanvasLinearGradientBrush _auroraBrush{};
float _cachedBgH{};
CanvasBitmap _glowLime{};
CanvasBitmap _glowGold{};
CanvasBitmap _bokehLime{};
CanvasBitmap _bokehGold{};
CanvasRenderTarget _treeBackdrop{};
CanvasRenderTarget _fgGrassSprite{};
float _bgW{}, _bgH{}, _bgDpi{};
};
}

std::unique_ptr<IAudioVisualizer> MakeFireflyBokeh()
{
    return std::make_unique<FireflyBokehVisualizer>();
}
}
