// Made from ThreeDOClassicVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ThreeDOClassicVisualizer final : public IAudioVisualizer
{
public:
static constexpr int LaneCount = 3;
static constexpr int RowCount = 14;
static constexpr int GridCols = LaneCount + 1;
static constexpr int GridRows = RowCount + 1;

static Arr<Vector2> BuildOvalUv(int count)
{
            auto pts = Arr<Vector2>(count);
            for (int i = 0; i < count; i++)
            {
                float a = (i / (float)count) * MathF::PI * 2.0f;
                pts[i] = Vector2(0.50f + MathF::Cos(a) * 0.43f, 0.50f + MathF::Sin(a) * 0.42f);
            }
            return pts;
        }

static void MapUvPoly(Arr<Vector2> uvs, Arr<Vector2> dst, Vector2 p00, Vector2 p10, Vector2 p11, Vector2 p01)
{
            for (int i = 0; i < uvs.Length; i++)
            {
                float u = uvs[i].X;
                float v = uvs[i].Y;
                Vector2 top = Vector2::Lerp(p00, p10, u);
                Vector2 bot = Vector2::Lerp(p01, p11, u);
                dst[i] = Vector2::Lerp(top, bot, v);
            }
        }

static void FillPoly(CanvasDrawingSession ds, Arr<Vector2> pts, Color color)
{
            { auto geo = CanvasGeometry::CreatePolygon(ds, pts); ds.FillGeometry(geo, color); }
        }

inline static Arr<Vector2> BlockUv = MakeArray({
            Vector2(0.14f, 0.14f),
            Vector2(0.86f, 0.14f),
            Vector2(0.94f, 0.28f),
            Vector2(0.94f, 0.72f),
            Vector2(0.86f, 0.86f),
            Vector2(0.14f, 0.86f),
            Vector2(0.06f, 0.72f),
            Vector2(0.06f, 0.28f)
        });
inline static Arr<Vector2> DiamondUv = MakeArray({
            Vector2(0.50f, 0.08f),
            Vector2(0.94f, 0.50f),
            Vector2(0.50f, 0.92f),
            Vector2(0.06f, 0.50f)
        });
inline static Arr<Vector2> OvalUv = BuildOvalUv(16);

void Initialize(CanvasDevice device) override
{
            _device = device;
            BuildResources();
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
        }

void Dispose() override
{
            _marbleBrush.Dispose(); _marbleBrush = nullptr;
            _marbleBitmap.Dispose(); _marbleBitmap = nullptr;
            _yellowSphereBrush.Dispose(); _yellowSphereBrush = nullptr;
            _device = nullptr;
        }

void BuildResources()
{
            if (_device == nullptr) return;
            _marbleBrush.Dispose();
            _marbleBitmap.Dispose();
            _yellowSphereBrush.Dispose();

            constexpr int Size = 256;
            Arr<byte> pixels = Arr<byte>(Size * Size * 4);
            for (int y = 0; y < Size; y++)
            {
                float ny = (y / (float)Size) * MathF::PI * 2.0f;
                for (int x = 0; x < Size; x++)
                {
                    float nx = (x / (float)Size) * MathF::PI * 2.0f;
                    float warp =
                        MathF::Sin(nx * 2.0f + ny * 1.0f) * 1.1f +
                        MathF::Sin(nx * 3.0f - ny * 4.0f) * 0.55f +
                        MathF::Cos(nx * 5.0f + ny * 3.0f) * 0.30f +
                        MathF::Sin(nx * 8.0f - ny * 7.0f) * 0.16f +
                        MathF::Cos(nx * 13.0f + ny * 11.0f) * 0.08f;

                    float vein = MathF::Sin((nx * 2.0f - ny * 2.0f) + warp * 2.15f);
                    float ridge = MathF::Pow(MathF::Abs(vein), 0.55f);
                    float grain = 0.5f + 0.5f * MathF::Sin(nx * 17.0f + ny * 19.0f + warp * 4.0f);
                    float tone = Math::Clamp(0.36f + ridge * 0.44f + grain * 0.09f, 0.0f, 1.0f);

                    byte r = (byte)Math::Clamp(tone * 172.0f + 16.0f, 0.0f, 255.0f);
                    byte g = (byte)Math::Clamp(tone * 190.0f + 22.0f, 0.0f, 255.0f);
                    byte b = (byte)Math::Clamp(tone * 184.0f + 20.0f, 0.0f, 255.0f);

                    int idx = (y * Size + x) * 4;
                    pixels[idx + 0] = b;
                    pixels[idx + 1] = g;
                    pixels[idx + 2] = r;
                    pixels[idx + 3] = 255;
                }
            }

            _marbleBitmap = CanvasBitmap::CreateFromBytes(
                _device, pixels, Size, Size, DirectXPixelFormat::B8G8R8A8UIntNormalized);
            _marbleBrush = [&] { auto _o = CanvasImageBrush(_device, _marbleBitmap); _o.ExtendX = CanvasEdgeBehavior::Wrap; _o.ExtendY = CanvasEdgeBehavior::Wrap; _o.Interpolation = CanvasImageInterpolation::Linear; return _o; }();

            _yellowSphereBrush = CanvasRadialGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(255, 255, 255, 200) },
                CanvasGradientStop{ .Position = 0.35f, .Color = Color::FromArgb(255, 246, 232, 34) },
                CanvasGradientStop{ .Position = 0.78f, .Color = Color::FromArgb(255, 194, 176, 12) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 122, 110, 8) }
            }));
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.05f);
            _time += dt;
            _bgCycleTimer += dt;

            float rawEnergy = 0.0f;
            if (data.BandLevels != nullptr && data.BandLevels.Length > 0)
            {
                int n = data.BandLevels.Length;
                float bass = 0.0f, mid = 0.0f, treble = 0.0f;
                int bEnd = Math::Min(6, n);
                int mStart = Math::Min(6, n), mEnd = Math::Min(16, n);
                int tStart = Math::Min(16, n), tEnd = Math::Min(26, n);
                for (int i = 0; i < bEnd; i++) bass += data.BandLevels[i];
                bass /= Math::Max(1, bEnd);
                for (int i = mStart; i < mEnd; i++) mid += data.BandLevels[i];
                mid /= Math::Max(1, mEnd - mStart);
                for (int i = tStart; i < tEnd; i++) treble += data.BandLevels[i];
                treble /= Math::Max(1, tEnd - tStart);

                _smoothBass += (bass - _smoothBass) * 0.28f;
                _smoothMid += (mid - _smoothMid) * 0.26f;
                _smoothTreble += (treble - _smoothTreble) * 0.26f;
                _beatPulse = Math::Max(_beatPulse * MathF::Pow(0.05f, dt), data.Beat);
                rawEnergy = bass + mid + treble;
            }
            else
            {
                _smoothBass *= MathF::Pow(0.08f, dt);
                _smoothMid *= MathF::Pow(0.08f, dt);
                _smoothTreble *= MathF::Pow(0.08f, dt);
                _beatPulse *= MathF::Pow(0.04f, dt);
            }

            float targetActivity = rawEnergy > 0.015f ? Math::Clamp(rawEnergy * 2.2f, 0.0f, 1.0f) : 0.0f;
            _audioActivity += (targetActivity - _audioActivity) * MathF::Min(1.0f, dt * (targetActivity > _audioActivity ? 8.0f : 3.5f));

            _wavePhase += _audioActivity * (2.2f + _smoothBass * 3.8f + _beatPulse * 2.0f) * dt;

            float rowsPerSec = 0.65f + _audioActivity * (1.8f + _smoothBass * 2.8f + _beatPulse * 1.1f);
            _scrollZ += rowsPerSec * dt;

            float liveEnergy = _audioActivity * (_smoothBass * 0.60f + _smoothMid * 0.35f + _beatPulse * 0.25f);
            _waveHistory[0] += (liveEnergy - _waveHistory[0]) * MathF::Min(1.0f, dt * 12.0f);

            while (_scrollZ >= 1.0f)
            {
                _scrollZ -= 1.0f;
                _rowCounter++;
                for (int r = GridRows - 1; r > 0; r--)
                    _waveHistory[r] = _waveHistory[r - 1];
                _waveHistory[0] = liveEnergy;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            float navyWave = MathF::Sin(_bgCycleTimer * 0.22f - 0.6f);
            float navyMix = Math::Clamp((navyWave - 0.45f) / 0.45f, 0.0f, 1.0f);

            if (_marbleBrush != nullptr)
            {
                float tileScale = MathF::Max(_width, _height) / 480.0f;
                float scrollPx = _time * 12.0f;
                _marbleBrush.Transform =
                    Matrix3x2::CreateScale(tileScale, tileScale) *
                    Matrix3x2::CreateTranslation(scrollPx * 0.5f, scrollPx * 0.85f);
                ds.FillRectangle(0, 0, _width, _height, _marbleBrush);
            }
            else
            {
                ds.Clear(Color::FromArgb(255, 118, 134, 132));
            }

            if (navyMix > 0.01f)
            {
                byte na = (byte)(navyMix * 255.0f);
                ds.FillRectangle(0, 0, _width, _height, Color::FromArgb(na, 8, 26, 82));
            }

            float cx = _width * 0.5f;
            float horizonY = _height * 0.07f;
            float groundY = _height * 0.22f;
            float focal = MathF::Min(_width, _height) * 1.18f;

            float globalRoll = MathF::Sin(_time * 0.75f) * _audioActivity * (0.04f + _smoothMid * 0.08f);
            float cosRoll = MathF::Cos(globalRoll);
            float sinRoll = MathF::Sin(globalRoll);

            for (int r = 0; r < GridRows; r++)
            {
                float rowPos = (r + _scrollZ) / (float)RowCount; 
                float z = 14.2f - rowPos * 11.9f;
                if (z < 1.1f) z = 1.1f;
                float invZ = 1.0f / z;

                float hist = _waveHistory[r];
                float clothAmp = _audioActivity * (hist * 0.42f + _smoothBass * 0.16f);

                float ribbonSwayX = MathF::Sin(_time * 0.95f - rowPos * 3.2f) * _audioActivity * (0.14f + _smoothMid * 0.28f);
                
                float longWaveY = MathF::Sin(_wavePhase - rowPos * 5.8f) * clothAmp;

                for (int c = 0; c < GridCols; c++)
                {
                    float laneX = (c - LaneCount * 0.5f) * 1.48f;
                    float crossWaveY = MathF::Cos(_wavePhase * 0.7f + c * 1.1f - rowPos * 3.0f) * _audioActivity * _smoothTreble * 0.12f;

                    float wx = laneX * cosRoll + ribbonSwayX;
                    float tiltY = laneX * sinRoll;
                    float waveLift = longWaveY + crossWaveY + tiltY;

                    float worldY = 1.68f - waveLift;
                    float echoWorldY = worldY + (0.08f + hist * 0.24f);
                    float shadowWorldY = 1.98f;

                    _meshHeight(c, r) = waveLift;
                    _meshPts(c, r) = Vector2(cx + wx * focal * invZ, horizonY + groundY + worldY * focal * invZ);
                    _echoPts(c, r) = Vector2(cx + wx * focal * invZ, horizonY + groundY + echoWorldY * focal * invZ);
                    _shadowPts(c, r) = Vector2(cx + wx * focal * invZ, horizonY + groundY + shadowWorldY * focal * invZ);
                }
            }

            for (int r = 0; r < RowCount; r++)
            {
                float rowPos = (r + 0.5f + _scrollZ) / (float)RowCount;
                float farFade = Math::Clamp(rowPos * 4.5f, 0.0f, 1.0f);
                float nearFade = Math::Clamp((1.05f - rowPos) * 7.5f, 0.0f, 1.0f);
                float alpha = farFade * nearFade;
                if (alpha < 0.02f) continue;

                int rowPhase = Mod((Mod((_rowCounter - r), 3) + 3), 3);

                for (int lane = 0; lane < LaneCount; lane++)
                {
                    int shapeType = Mod((rowPhase + lane), 3);

                    Vector2 p00 = _meshPts(lane, r);
                    Vector2 p10 = _meshPts(lane + 1, r);
                    Vector2 p11 = _meshPts(lane + 1, r + 1);
                    Vector2 p01 = _meshPts(lane, r + 1);

                    Vector2 e00 = _echoPts(lane, r);
                    Vector2 e10 = _echoPts(lane + 1, r);
                    Vector2 e11 = _echoPts(lane + 1, r + 1);
                    Vector2 e01 = _echoPts(lane, r + 1);

                    Vector2 s00 = _shadowPts(lane, r);
                    Vector2 s10 = _shadowPts(lane + 1, r);
                    Vector2 s11 = _shadowPts(lane + 1, r + 1);
                    Vector2 s01 = _shadowPts(lane, r + 1);

                    float slopeZ = (_meshHeight(lane, r + 1) - _meshHeight(lane, r));
                    float shade = Math::Clamp(0.92f + slopeZ * 0.28f + _beatPulse * 0.08f, 0.68f, 1.25f);

                    DrawWovenCellShape(ds, shapeType, p00, p10, p11, p01, e00, e10, e11, e01, s00, s10, s11, s01, shade, alpha, navyMix);
                }
            }
        }

void DrawWovenCellShape(CanvasDrawingSession ds, int shapeType, Vector2 p00, Vector2 p10, Vector2 p11, Vector2 p01, Vector2 e00, Vector2 e10, Vector2 e11, Vector2 e01, Vector2 s00, Vector2 s10, Vector2 s11, Vector2 s01, float shade, float alpha, float navyMix)
{
            byte shadowA = (byte)Math::Clamp(alpha * (navyMix > 0.5f ? 38.0f : 56.0f), 0.0f, 85.0f);
            byte echoA = (byte)Math::Clamp(alpha * 92.0f, 0.0f, 120.0f);
            byte mainA = (byte)Math::Clamp(alpha * 246.0f, 0.0f, 255.0f);

            if (shapeType == 0)
            {
                
                MapUvPoly(BlockUv, _blockPts, s00, s10, s11, s01);
                FillPoly(ds, _blockPts, Color::FromArgb(shadowA, 22, 8, 40));

                MapUvPoly(BlockUv, _blockPts, e00, e10, e11, e01);
                FillPoly(ds, _blockPts, Color::FromArgb(echoA, 120, 26, 200));

                MapUvPoly(BlockUv, _blockPts, p00, p10, p11, p01);
                byte r = (byte)Math::Clamp(124.0f * shade, 0.0f, 220.0f);
                byte g = (byte)Math::Clamp(22.0f * shade, 0.0f, 95.0f);
                byte b = (byte)Math::Clamp(202.0f * shade, 0.0f, 255.0f);
                FillPoly(ds, _blockPts, Color::FromArgb(mainA, r, g, b));

                ds.DrawLine(_blockPts[0], _blockPts[1], Color::FromArgb((byte)(alpha * 115.0f), 220, 165, 255), 1.3f);
            }
            else if (shapeType == 1)
            {
                
                MapUvPoly(OvalUv, _ovalPts, s00, s10, s11, s01);
                FillPoly(ds, _ovalPts, Color::FromArgb(shadowA, 38, 34, 8));

                MapUvPoly(OvalUv, _ovalPts, e00, e10, e11, e01);
                FillPoly(ds, _ovalPts, Color::FromArgb(echoA, 225, 205, 32));

                MapUvPoly(OvalUv, _ovalPts, p00, p10, p11, p01);
                if (_yellowSphereBrush != nullptr)
                {
                    Vector2 center = (p00 + p10 + p11 + p01) * 0.25f;
                    float rx = MathF::Max(4.0f, Vector2::Distance(p00, p10) * 0.48f);
                    float ry = MathF::Max(3.0f, Vector2::Distance(p00, p01) * 0.48f);
                    _yellowSphereBrush.Center = center;
                    _yellowSphereBrush.OriginOffset = Vector2(-rx * 0.28f, -ry * 0.30f);
                    _yellowSphereBrush.RadiusX = rx * 1.1f;
                    _yellowSphereBrush.RadiusY = ry * 1.1f;
                    _yellowSphereBrush.Opacity = alpha;
                    { auto geo = CanvasGeometry::CreatePolygon(ds, _ovalPts);
                        ds.FillGeometry(geo, _yellowSphereBrush);
                        ds.DrawGeometry(geo, Color::FromArgb((byte)(alpha * 115.0f), 96, 86, 6), 1.1f);
                    }
                }
                else
                {
                    FillPoly(ds, _ovalPts, Color::FromArgb(mainA, 236, 220, 28));
                }
            }
            else
            {
                
                MapUvPoly(DiamondUv, _diamondPts, s00, s10, s11, s01);
                FillPoly(ds, _diamondPts, Color::FromArgb(shadowA, 42, 6, 6));

                MapUvPoly(DiamondUv, _diamondPts, e00, e10, e11, e01);
                FillPoly(ds, _diamondPts, Color::FromArgb(echoA, 222, 34, 34));

                MapUvPoly(DiamondUv, _diamondPts, p00, p10, p11, p01);
                byte r = (byte)Math::Clamp(225.0f * shade, 0.0f, 255.0f);
                byte g = (byte)Math::Clamp(24.0f * shade, 0.0f, 95.0f);
                byte b = (byte)Math::Clamp(22.0f * shade, 0.0f, 75.0f);
                FillPoly(ds, _diamondPts, Color::FromArgb(mainA, r, g, b));

                ds.DrawLine(_diamondPts[0], _diamondPts[1], Color::FromArgb((byte)(alpha * 110.0f), 255, 160, 150), 1.2f);
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.24f;
            pipeline.FeedbackZoom = 1.002f;
            pipeline.FeedbackDecay = 0.04f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.20f;
            pipeline.BloomBlur = 5.0f;
            pipeline.BloomThreshold = 0.42f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.22f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
CanvasBitmap _marbleBitmap{};
CanvasImageBrush _marbleBrush{};
CanvasRadialGradientBrush _yellowSphereBrush{};
Grid<Vector2> _meshPts = Grid<Vector2>(GridCols, GridRows);
Grid<Vector2> _echoPts = Grid<Vector2>(GridCols, GridRows);
Grid<Vector2> _shadowPts = Grid<Vector2>(GridCols, GridRows);
Grid<float> _meshHeight = Grid<float>(GridCols, GridRows);
float _scrollZ{};
int _rowCounter{};
float _wavePhase{};
float _bgCycleTimer{};
Arr<float> _waveHistory = Arr<float>(GridRows);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _beatPulse{};
float _audioActivity{};
Arr<Vector2> _diamondPts = Arr<Vector2>(4);
Arr<Vector2> _blockPts = Arr<Vector2>(8);
Arr<Vector2> _ovalPts = Arr<Vector2>(16);
};
}

std::unique_ptr<IAudioVisualizer> MakeThreeDOClassic()
{
    return std::make_unique<ThreeDOClassicVisualizer>();
}
}
