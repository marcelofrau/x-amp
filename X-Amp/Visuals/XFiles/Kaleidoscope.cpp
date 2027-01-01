// Made from KaleidoscopeVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class KaleidoscopeVisualizer final : public IAudioVisualizer
{
public:
static constexpr int Symmetry = 12;
static constexpr int SourceSize = 512;
static constexpr float AudioSmooth = 0.22f;
static constexpr int GemCount = 54;

enum class GemKind { Diamond, Circle, Ring, Triangle, Petal, Crescent };

struct GlassGem
{
float OrbitR{};
float OrbitAngle{};
float OrbitSpeed{};
float RadialSpeed{};
float RadialPhase{};
float Spin{};
float SpinSpeed{};
float Size{};
float HueOffset{};
float Alpha{};
int BandIndex{};
GemKind Kind{};
};

static void DrawPetal(CanvasDrawingSession ds, float x, float y, float sz, float angle, Color fill, Color rim)
{
            auto prev = ds.Transform;
            ds.Transform = Matrix3x2::CreateRotation(angle) * Matrix3x2::CreateTranslation(x, y);
            ds.FillEllipse(0, 0, sz * 0.9f, sz * 0.34f, fill);
            ds.DrawEllipse(0, 0, sz * 0.9f, sz * 0.34f, rim, 1.8f);
            ds.Transform = prev;
        }

static Color HslToRgb(float h, float s, float l)
{
            h -= MathF::Floor(h);
            float hue = h * 360.0f;
            float c = (1.0f - Math::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - Math::Abs(Mod((hue / 60.0f), 2.0f) - 1.0f));
            float m = l - c / 2.0f;
            float r, g, b;
            if (hue < 60.0f) { r = c; g = x; b = 0.0f; }
            else if (hue < 120.0f) { r = x; g = c; b = 0.0f; }
            else if (hue < 180.0f) { r = 0.0f; g = c; b = x; }
            else if (hue < 240.0f) { r = 0.0f; g = x; b = c; }
            else if (hue < 300.0f) { r = x; g = 0.0f; b = c; }
            else { r = c; g = 0.0f; b = x; }
            return Color::FromArgb(255,
                (byte)Math::Clamp((r + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((g + m) * 255.0f, 0.0f, 255.0f),
                (byte)Math::Clamp((b + m) * 255.0f, 0.0f, 255.0f));
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitGems();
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
            _chamberTarget.Dispose(); _chamberTarget = nullptr;
            _wedgeClip.Dispose(); _wedgeClip = nullptr;
            _chamberBgBrush.Dispose(); _chamberBgBrush = nullptr;
            _eyepieceMaskBrush.Dispose(); _eyepieceMaskBrush = nullptr;
            _cachedW = 0;
            _cachedH = 0;
        }

void EnsureGpuResources(float dpi)
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;
            if (dpi <= 0.0f) dpi = 96.0f;
            if (_chamberTarget != nullptr && MathF::Abs(_cachedW - _width) < 1.0f && MathF::Abs(_cachedH - _height) < 1.0f && MathF::Abs(_cachedDpi - dpi) < 0.5f)
                return;

            DisposeGpuResources();
            _cachedW = _width;
            _cachedH = _height;
            _cachedDpi = dpi;

            _chamberTarget = CanvasRenderTarget(
                _device, SourceSize, SourceSize, dpi,
                DirectXPixelFormat::B8G8R8A8UIntNormalized, CanvasAlphaMode::Premultiplied);

            _wedgeRadius = MathF::Sqrt(_width * _width + _height * _height) * 0.54f;

            float halfAngle = (MathF::PI / Symmetry) + 0.008f;
            { auto pb = CanvasPathBuilder(_device);
                pb.BeginFigure(0.0f, 0.0f);
                pb.AddLine(MathF::Cos(-halfAngle) * _wedgeRadius, MathF::Sin(-halfAngle) * _wedgeRadius);
                pb.AddArc(
                    Vector2(MathF::Cos(halfAngle) * _wedgeRadius, MathF::Sin(halfAngle) * _wedgeRadius),
                    _wedgeRadius, _wedgeRadius, 0.0f, CanvasSweepDirection::Clockwise, CanvasArcSize::Small);
                pb.EndFigure(CanvasFigureLoop::Closed);
                _wedgeClip = CanvasGeometry::CreatePath(pb);
            }

            _chamberBgBrush = [&] { auto _o = CanvasRadialGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(255, 22, 10, 44) },
                CanvasGradientStop{ .Position = 0.55f, .Color = Color::FromArgb(255, 8, 5, 22) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 2, 1, 8) }
            })); _o.Center = Vector2(SourceSize * 0.35f, SourceSize * 0.5f); _o.RadiusX = SourceSize * 0.85f; _o.RadiusY = SourceSize * 0.85f; return _o; }();

            float tubeR = MathF::Max(_width, _height) * 0.58f;
            _eyepieceMaskBrush = [&] { auto _o = CanvasRadialGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(0, 0, 0, 0) },
                CanvasGradientStop{ .Position = 0.72f, .Color = Color::FromArgb(0, 0, 0, 0) },
                CanvasGradientStop{ .Position = 0.92f, .Color = Color::FromArgb(140, 2, 1, 8) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(235, 1, 0, 4) }
            })); _o.Center = Vector2(_width * 0.5f, _height * 0.5f); _o.RadiusX = tubeR; _o.RadiusY = tubeR; return _o; }();
        }

void InitGems()
{
            auto kinds = Arr<GemKind>{ GemKind::Diamond, GemKind::Circle, GemKind::Ring, GemKind::Triangle, GemKind::Petal, GemKind::Crescent };
            for (int i = 0; i < GemCount; i++)
            {
                float tier = (float)i / GemCount;
                auto gem = GlassGem();
gem.OrbitR = 0.08f + tier * 0.84f;
gem.OrbitAngle = (float)(_rng.NextDouble() * Math::PI * 2.0);
gem.OrbitSpeed = (0.14f + (float)_rng.NextDouble() * 0.38f);
gem.OrbitSpeed *= (_rng.Next(2) == 0 ? 1.0f : -1.0f);
gem.RadialSpeed = 0.3f + (float)_rng.NextDouble() * 0.7f;
gem.RadialPhase = (float)(_rng.NextDouble() * Math::PI * 2.0);
gem.Spin = (float)(_rng.NextDouble() * Math::PI * 2.0);
gem.SpinSpeed = (0.4f + (float)_rng.NextDouble() * 1.4f);
gem.SpinSpeed *= (_rng.Next(2) == 0 ? 1.0f : -1.0f);
gem.Size = 14.0f + (float)_rng.NextDouble() * 44.0f;
gem.HueOffset = (float)_rng.NextDouble();
gem.Alpha = 0.45f + (float)_rng.NextDouble() * 0.45f;
gem.BandIndex = Mod(i, AudioData::BandCount);
gem.Kind = kinds[Mod(i, kinds.Length)];
_gems[i] = gem;
            }
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.05f);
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
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;
            _beatPulse = Math::Max(_beatPulse * MathF::Pow(0.08f, dt), data.Beat);

            int bc = Math::Min(AudioData::BandCount, n);
            for (int i = 0; i < bc; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;

            _chamberAngle += (0.28f + _smoothMid * 0.65f + _beatPulse * 0.45f) * dt;
            _viewRotation += (0.09f + _smoothBass * 0.18f) * dt;
            _hueDrift = Mod((_hueDrift + (0.025f + _smoothTreble * 0.045f) * dt), 1.0f);

            for (int i = 0; i < GemCount; i++)
            {
                auto g = _gems[i];
                g.OrbitAngle += g.OrbitSpeed * (1.0f + _smoothMid * 1.1f) * dt;
                g.Spin += g.SpinSpeed * (1.0f + _smoothTreble * 1.2f) * dt;
                _gems[i] = g;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;
            EnsureGpuResources(ds.Dpi);
            if (_chamberTarget == nullptr || _wedgeClip == nullptr) return;

            DrawSourceChamber();

            ds.Clear(Color::FromArgb(255, 3, 1, 10));
            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float sliceAngle = (MathF::PI * 2.0f) / Symmetry;

            float imgScale = (_wedgeRadius * 1.04f) / SourceSize;
            float zoomPulse = 1.0f + _smoothBass * 0.14f + _beatPulse * 0.08f;
            float finalScale = imgScale * zoomPulse;

            auto destRect = Rect(0, -SourceSize * 0.5f * finalScale, SourceSize * finalScale, SourceSize * finalScale);
            auto srcRect = Rect(0, 0, SourceSize, SourceSize);

            auto savedTransform = ds.Transform;

            for (int s = 0; s < Symmetry; s++)
            {
                bool mirror = (s & 1) == 1;
                float angle = s * sliceAngle + _viewRotation;

                Matrix3x2 mat = mirror
                    ? Matrix3x2::CreateScale(1.0f, -1.0f) * Matrix3x2::CreateRotation(angle) * Matrix3x2::CreateTranslation(cx, cy)
                    : Matrix3x2::CreateRotation(angle) * Matrix3x2::CreateTranslation(cx, cy);

                ds.Transform = mat;
                { auto _held = ds.CreateLayer(1.0f, _wedgeClip);
                    ds.DrawImage(_chamberTarget, destRect, srcRect, 1.0f, CanvasImageInterpolation::Linear);
                }
            }

            ds.Transform = savedTransform;

            DrawOpticalFinish(ds, cx, cy);
        }

void DrawSourceChamber()
{
            { auto cds = _chamberTarget.CreateDrawingSession();
                if (_chamberBgBrush != nullptr)
                    cds.FillRectangle(0, 0, SourceSize, SourceSize, _chamberBgBrush);
                else
                    cds.Clear(Color::FromArgb(255, 8, 4, 20));

                float cy = SourceSize * 0.5f;
                auto stroke = AudioVisualizerBase::RoundCapStroke;

                for (int r = 0; r < 4; r++)
                {
                    float baseX = SourceSize * (0.18f + r * 0.22f);
                    float hue = Mod((_hueDrift + r * 0.22f), 1.0f);
                    Color col = HslToRgb(hue, 0.88f, 0.48f + _smoothMid * 0.15f);
                    byte a = (byte)(95 + _smoothBass * 75);

                    float prevX = 0, prevY = 0;
                    constexpr int steps = 20;
                    for (int k = 0; k <= steps; k++)
                    {
                        float t = k / (float)steps;
                        float y = t * SourceSize;
                        int band = Mod((r * 7 + k), AudioData::BandCount);
                        float lvl = _smoothBands[band];
                        float wave = MathF::Sin(t * MathF::PI * 3.0f + _chamberAngle * (1.2f + r * 0.3f) + r) * (36.0f + lvl * 80.0f);
                        float x = baseX + wave;
                        if (k > 0)
                        {
                            cds.DrawLine(prevX, prevY, x, y, Color::FromArgb((byte)(a * 0.4f), col.R, col.G, col.B), 16.0f + lvl * 18.0f, stroke);
                            cds.DrawLine(prevX, prevY, x, y, Color::FromArgb(a, col.R, col.G, col.B), 4.5f + lvl * 5.0f, stroke);
                        }
                        prevX = x;
                        prevY = y;
                    }
                }

                float focusX = SourceSize * (0.46f + MathF::Sin(_chamberAngle * 0.45f) * 0.14f);
                float focusY = cy + MathF::Cos(_chamberAngle * 0.37f) * SourceSize * 0.18f;

                for (int i = 0; i < GemCount; i++)
                {
                    auto g = _gems[i];
                    float bandLvl = _smoothBands[g.BandIndex];
                    float r = (g.OrbitR + MathF::Sin(_time * g.RadialSpeed + g.RadialPhase) * 0.08f) * SourceSize * 0.56f;
                    float gx = focusX + MathF::Cos(g.OrbitAngle + _chamberAngle * 0.35f) * r;
                    float gy = focusY + MathF::Sin(g.OrbitAngle + _chamberAngle * 0.35f) * r;

                    float sz = g.Size * (0.78f + bandLvl * 0.72f + _beatPulse * 0.22f);
                    float hue = Mod((_hueDrift + g.HueOffset + bandLvl * 0.08f), 1.0f);
                    Color fill = HslToRgb(hue, 0.90f, 0.46f + bandLvl * 0.22f);
                    Color rim = HslToRgb(hue + 0.08f, 0.95f, 0.78f);
                    byte fa = (byte)Math::Clamp(g.Alpha * (165.0f + bandLvl * 90.0f), 55.0f, 235.0f);
                    byte ra = (byte)Math::Clamp(fa * 0.95f, 80.0f, 255.0f);

                    switch (g.Kind)
                    {
                        case GemKind::Diamond:
                            DrawFacetedDiamond(cds, gx, gy, sz, g.Spin, Color::FromArgb(fa, fill.R, fill.G, fill.B), Color::FromArgb(ra, rim.R, rim.G, rim.B));
                            break;
                        case GemKind::Triangle:
                            DrawFacetedTriangle(cds, gx, gy, sz, g.Spin, Color::FromArgb(fa, fill.R, fill.G, fill.B), Color::FromArgb(ra, rim.R, rim.G, rim.B));
                            break;
                        case GemKind::Ring:
                            cds.DrawCircle(gx, gy, sz * 0.75f, Color::FromArgb((byte)(fa * 0.45f), fill.R, fill.G, fill.B), 8.0f);
                            cds.DrawCircle(gx, gy, sz * 0.75f, Color::FromArgb(ra, rim.R, rim.G, rim.B), 2.5f);
                            break;
                        case GemKind::Petal:
                            DrawPetal(cds, gx, gy, sz, g.Spin, Color::FromArgb(fa, fill.R, fill.G, fill.B), Color::FromArgb(ra, rim.R, rim.G, rim.B));
                            break;
                        case GemKind::Crescent:
                            cds.FillCircle(gx, gy, sz * 0.62f, Color::FromArgb(fa, fill.R, fill.G, fill.B));
                            cds.FillCircle(gx + MathF::Cos(g.Spin) * sz * 0.26f, gy + MathF::Sin(g.Spin) * sz * 0.26f,
                                sz * 0.48f, Color::FromArgb(190, 10, 4, 24));
                            break;
                        default: 
                            cds.FillCircle(gx, gy, sz * 0.65f, Color::FromArgb(fa, fill.R, fill.G, fill.B));
                            cds.DrawCircle(gx, gy, sz * 0.65f, Color::FromArgb(ra, rim.R, rim.G, rim.B), 2.0f);
                            cds.FillCircle(gx - sz * 0.18f, gy - sz * 0.18f, sz * 0.2f, Color::FromArgb(180, 255, 255, 255));
                            break;
                    }
                }

                for (int b = 0; b < 12; b++)
                {
                    float lvl = _smoothBands[b * 2];
                    float px = 16.0f + b * (SourceSize * 0.075f);
                    float py = cy + MathF::Sin(_chamberAngle * 1.4f + b * 0.6f) * (18.0f + lvl * 55.0f);
                    float radius = 6.0f + lvl * 28.0f;
                    Color c = HslToRgb(Mod((_hueDrift + b * 0.07f), 1.0f), 0.95f, 0.65f);
                    cds.FillCircle(px, py, radius, Color::FromArgb((byte)(110 + lvl * 130), c.R, c.G, c.B));
                    cds.FillCircle(px, py, radius * 0.35f, Color::FromArgb(200, 255, 255, 245));
                }
            }
        }

void DrawFacetedDiamond(CanvasDrawingSession ds, float x, float y, float sz, float angle, Color fill, Color rim)
{
            float c = MathF::Cos(angle), s = MathF::Sin(angle);
            float rx = sz * 0.95f, ry = sz * 0.52f;
            _diamondPts[0] = Vector2(x + c * rx, y + s * rx);
            _diamondPts[1] = Vector2(x - s * ry, y + c * ry);
            _diamondPts[2] = Vector2(x - c * rx, y - s * rx);
            _diamondPts[3] = Vector2(x + s * ry, y - c * ry);
            { auto geo = CanvasGeometry::CreatePolygon(ds, _diamondPts);
                ds.FillGeometry(geo, fill);
                ds.DrawGeometry(geo, rim, 2.0f);
            }
            ds.DrawLine(_diamondPts[0], _diamondPts[2], Color::FromArgb(110, 255, 255, 255), 1.2f);
        }

void DrawFacetedTriangle(CanvasDrawingSession ds, float x, float y, float sz, float angle, Color fill, Color rim)
{
            for (int k = 0; k < 3; k++)
            {
                float a = angle + k * (MathF::PI * 2.0f / 3.0f);
                _triPts[k] = Vector2(x + MathF::Cos(a) * sz * 0.78f, y + MathF::Sin(a) * sz * 0.78f);
            }
            { auto geo = CanvasGeometry::CreatePolygon(ds, _triPts);
                ds.FillGeometry(geo, fill);
                ds.DrawGeometry(geo, rim, 2.0f);
            }
        }

void DrawOpticalFinish(CanvasDrawingSession ds, float cx, float cy)
{
            
            float sliceAngle = (MathF::PI * 2.0f) / Symmetry;
            float halfAngle = sliceAngle * 0.5f;
            byte seamA = (byte)Math::Clamp(16.0f + _smoothTreble * 26.0f, 12.0f, 44.0f);
            Color seamCol = Color::FromArgb(seamA, 225, 240, 255);
            for (int s = 0; s < Symmetry; s++)
            {
                float a = s * sliceAngle + halfAngle + _viewRotation;
                ds.DrawLine(cx, cy, cx + MathF::Cos(a) * _wedgeRadius, cy + MathF::Sin(a) * _wedgeRadius, seamCol, 0.8f);
            }

            if (_eyepieceMaskBrush != nullptr)
            {
                ds.FillRectangle(0, 0, _width, _height, _eyepieceMaskBrush);
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.Rotation = 0.002f;
            pipeline.FeedbackOpacity = 0.52f;
            pipeline.FeedbackZoom = 1.010f;
            pipeline.FeedbackDecay = 0.018f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.36f;
            pipeline.BloomBlur = 7.5f;
            pipeline.BloomThreshold = 0.26f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.22f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _chamberAngle{}, _viewRotation{}, _hueDrift{};
CanvasRenderTarget _chamberTarget{};
CanvasGeometry _wedgeClip{};
CanvasRadialGradientBrush _chamberBgBrush{};
CanvasRadialGradientBrush _eyepieceMaskBrush{};
float _cachedW{}, _cachedH{}, _cachedDpi{};
float _wedgeRadius{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
float _beatPulse{};
Arr<GlassGem> _gems = Arr<GlassGem>(GemCount);
Arr<Vector2> _diamondPts = Arr<Vector2>(4);
Arr<Vector2> _triPts = Arr<Vector2>(3);
Random _rng = Random(2026);
};
}

std::unique_ptr<IAudioVisualizer> MakeKaleidoscope()
{
    return std::make_unique<KaleidoscopeVisualizer>();
}
}
