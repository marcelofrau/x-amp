// Made from FloatingVoxelIslandVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class FloatingVoxelIslandVisualizer final : public IAudioVisualizer
{
public:
static constexpr int BufW = 384;
static constexpr int BufH = 216;
static constexpr int GridSize = 11;
static constexpr int MaxCols = GridSize * GridSize;
static constexpr int DropCount = 42;
static constexpr float AudioSmooth = 0.22f;

struct IslandCell
{
bool Present{};
bool IsCrystalVu{};
bool IsWaterSource{};
int GridX{}, GridZ{};
int BandIdx{};
float BaseTop{};
float UndersideDepth{};
float Hue{};
};

struct RenderItem
{
int CellIdx{};
float Depth{};
float ScreenX{};
float ScreenY{};
};

struct WaterDrop
{
float X{}, Y{}, Z{}, Vy{}, Life{};
};

static void DrawIsoColumn(uint* pDst, int cx, int baseY, int colH, int hw, int hh, uint topCol, uint leftCol, uint rightCol)
{
            int topY = baseY - colH;

            for (int dx = -hw; dx <= hw; dx++)
            {
                int sx = cx + dx;
                if (sx < 0 || sx >= BufW) continue;
                int distEdge = hw - Math::Abs(dx);
                int yOffset = (distEdge * hh) / Math::Max(1, hw); 

                int wallTop = topY + yOffset;
                int wallBot = baseY + yOffset;
                uint col = dx <= 0 ? leftCol : rightCol;

                int y0 = Math::Max(0, wallTop);
                int y1 = Math::Min(BufH - 1, wallBot);
                for (int y = y0; y <= y1; y++)
                    pDst[y * BufW + sx] = col;

                int d0 = Math::Max(0, topY - yOffset);
                int d1 = Math::Min(BufH - 1, topY + yOffset);
                for (int y = d0; y <= d1; y++)
                    pDst[y * BufW + sx] = topCol;
            }
        }

static void FillRectFast(uint* pDst, int x0, int y0, int w, int h, uint col)
{
            int xStart = Math::Max(0, x0);
            int xEnd = Math::Min(BufW - 1, x0 + w - 1);
            int yStart = Math::Max(0, y0);
            int yEnd = Math::Min(BufH - 1, y0 + h - 1);
            for (int y = yStart; y <= yEnd; y++)
            {
                uint* row = pDst + y * BufW;
                for (int x = xStart; x <= xEnd; x++)
                    row[x] = col;
            }
        }

static uint PackRgb(float r, float g, float b)
{
            uint r8 = (uint)Math::Clamp((int)r, 0, 255);
            uint g8 = (uint)Math::Clamp((int)g, 0, 255);
            uint b8 = (uint)Math::Clamp((int)b, 0, 255);
            return 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
        }

static void HslToRgb(float h, float s, float l, float& rOut, float& gOut, float& bOut)
{
            h -= MathF::Floor(h);
            float hue = h * 360.0f;
            float c = (1.0f - MathF::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - MathF::Abs(Mod((hue / 60.0f), 2.0f) - 1.0f));
            float m = l - c * 0.5f;
            float r, g, b;
            if (hue < 60.0f) { r = c; g = x; b = 0.0f; }
            else if (hue < 120.0f) { r = x; g = c; b = 0.0f; }
            else if (hue < 180.0f) { r = 0.0f; g = c; b = x; }
            else if (hue < 240.0f) { r = 0.0f; g = x; b = c; }
            else if (hue < 300.0f) { r = x; g = 0.0f; b = c; }
            else { r = c; g = 0.0f; b = x; }
            rOut = (r + m) * 255.0f;
            gOut = (g + m) * 255.0f;
            bOut = (b + m) * 255.0f;
        }

static float Hash01(int x, int z, int seed)
{
            
            {
                int n = x * 374761393 + z * 668265263 + seed * 1442695041;
                n = (n ^ (n >> 13)) * 1274126177;
                n ^= n >> 16;
                return (n & 0x7fffffff) * (1.0f / 0x7fffffff);
            }
        }

static int HashInt(int x, int y)
{
            
            {
                int n = x * 374761393 + y * 668265263;
                n = (n ^ (n >> 13)) * 1274126177;
                return n ^ (n >> 16);
            }
        }

static float AvgRange(Arr<float> arr, int start, int end)
{
            int s = Math::Clamp(start, 0, arr.Length);
            int e = Math::Clamp(end, s, arr.Length);
            if (e <= s) return 0.0f;
            float sum = 0.0f;
            for (int i = s; i < e; i++) sum += arr[i];
            return sum / (e - s);
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            BuildIsland();
            InitDrops();
        }

void BuildIsland()
{
            _cellCount = 0;
            float half = (GridSize - 1) * 0.5f;
            int crystalIndex = 0;

            for (int gz = 0; gz < GridSize; gz++)
            {
                for (int gx = 0; gx < GridSize; gx++)
                {
                    float dx = gx - half;
                    float dz = gz - half;
                    float r = MathF::Sqrt(dx * dx + dz * dz);
                    float edgeNoise = (Hash01(gx, gz, 17) - 0.5f) * 1.15f;
                    if (r + edgeNoise > half + 0.35f) continue;

                    bool isCore = MathF::Abs(dx) <= 2.2f && MathF::Abs(dz) <= 2.2f;
                    bool isWater = !isCore && gx == GridSize - 2 && MathF::Abs(dz) <= 1.2f;

                    int band = isCore
                        ? Mod((crystalIndex++ * 26 / 25), 26)
                        : Math::Clamp((int)((r / (half + 0.5f)) * 24.0f), 0, 25);

                    float coreBias = Math::Clamp(1.0f - r / (half + 0.8f), 0.0f, 1.0f);
                    float baseTop = isCore
                        ? 1.4f + coreBias * 1.2f
                        : (isWater ? 0.5f : 0.6f + coreBias * 1.8f + Hash01(gx, gz, 31) * 0.7f);
                    float under = 1.2f + coreBias * coreBias * 4.8f + Hash01(gx, gz, 53) * 1.4f;

                    _cells[_cellCount++] = IslandCell{ .Present = true, .IsCrystalVu = isCore, .IsWaterSource = isWater, .GridX = gx, .GridZ = gz, .BandIdx = band, .BaseTop = baseTop, .UndersideDepth = under, .Hue = Mod((0.48f + (band / 26.0f) * 0.38f), 1.0f) };
                }
            }
        }

void InitDrops()
{
            for (int i = 0; i < DropCount; i++)
                ResetDrop(i, true);
        }

void ResetDrop(int i, bool initial)
{
            float half = (GridSize - 1) * 0.5f;
            _drops[i] = [&] { auto _o = WaterDrop{}; _o.X = (GridSize - 1.4f) - half + (Hash01(i, 1, 71) - 0.5f) * 0.7f; _o.Z = (Hash01(i, 2, 73) - 0.5f) * 2.1f; _o.Y = initial ? -(Hash01(i, 3, 79) * 11.0f) : 0.4f; _o.Vy = 3.2f + Hash01(i, 4, 83) * 2.4f; _o.Life = 1.0f; return _o; }();
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.1f);
            _time += dt;

            if (data.BandLevels != nullptr && data.BandLevels.Length > 0)
            {
                int n = data.BandLevels.Length;
                for (int i = 0; i < 26 && i < n; i++)
                {
                    float raw = Math::Clamp(data.BandLevels[i] * 1.42f, 0.0f, 1.0f);
                    if (raw > _vuLevels[i]) _vuLevels[i] += (raw - _vuLevels[i]) * 0.56f;
                    else _vuLevels[i] = Math::Max(0.0f, _vuLevels[i] - dt * 1.50f);

                    if (_vuLevels[i] >= _vuPeaks[i]) _vuPeaks[i] = _vuLevels[i];
                    else _vuPeaks[i] = Math::Max(_vuLevels[i], _vuPeaks[i] - dt * 0.38f);
                }

                float bass = AvgRange(data.BandLevels, 0, 6);
                float mid = AvgRange(data.BandLevels, 10, 16);
                float treble = AvgRange(data.BandLevels, 20, 26);

                _smoothBass += (bass - _smoothBass) * AudioSmooth;
                _smoothMid += (mid - _smoothMid) * AudioSmooth;
                _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
                _smoothBeat += (data.Beat - _smoothBeat) * 0.38f;
            }

            _orbitAngle += (0.20f + _smoothMid * 0.16f) * dt;

            float fallBoost = 1.0f + _smoothBass * 0.9f;
            for (int i = 0; i < DropCount; i++)
            {
                _drops[i].Y -= _drops[i].Vy * fallBoost * dt;
                if (_drops[i].Y < -11.5f)
                    ResetDrop(i, false);
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0.0f || _height <= 0.0f) return;

            if (ds.Dpi > 0.0f && MathF::Abs(ds.Dpi - _dpi) > 0.1f)
                _dpi = ds.Dpi;

            {
                if (_device == nullptr) return;
                EnsureBitmap();
                if (_bitmap == nullptr) return;

                RenderIsland();
                _bitmap.SetPixelBytes(_pixels);
                ds.DrawImage(_bitmap, Rect(0, 0, _width, _height), _bitmap.Bounds,
                    1.0f, CanvasImageInterpolation::NearestNeighbor);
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
                _bitmap.Dispose();
                _bitmap = nullptr;
                _device = nullptr;
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.0f;
            pipeline.FeedbackZoom = 1.0f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.44f;
            pipeline.BloomBlur = 4.2f;
            pipeline.BloomThreshold = 0.30f;
            pipeline.VignetteEnabled = true;
            pipeline.VignetteAmount = 0.34f;
            pipeline.NoiseGrainEnabled = true;
            pipeline.NoiseGrainAmount = 0.02f;
            pipeline.NightTintEnabled = false;
            pipeline.WaterRippleEnabled = false;
        }

void EnsureBitmap()
{
            if (_bitmap != nullptr && MathF::Abs(_bitmap.Dpi - _dpi) < 0.1f) return;
            _bitmap.Dispose();
            _bitmap = nullptr;
            _bitmap = CanvasBitmap::CreateFromBytes(
                _device, _pixels, BufW, BufH, DirectXPixelFormat::B8G8R8A8UIntNormalized, _dpi);
        }

void RenderIsland()
{
            float half = (GridSize - 1) * 0.5f;
            float cosA = MathF::Cos(_orbitAngle);
            float sinA = MathF::Sin(_orbitAngle);
            float bobY = MathF::Sin(_time * 1.15f) * 4.2f + _smoothBass * 3.5f;

            constexpr float tileW = 14.5f; 
            constexpr float tileH = 7.4f;  
            constexpr float unitY = 8.4f;  
            float originX = BufW * 0.5f;
            float originY = BufH * 0.54f + bobY;

            for (int i = 0; i < _cellCount; i++)
            {
                auto& c = _cells[i];
                float lx = c.GridX - half;
                float lz = c.GridZ - half;
                float rx = lx * cosA - lz * sinA;
                float rz = lx * sinA + lz * cosA;
                _renderList[i] = RenderItem{ .CellIdx = i, .Depth = rx + rz, .ScreenX = originX + (rx - rz) * tileW, .ScreenY = originY + (rx + rz) * tileH };
            }
            for (int i = 1; i < _cellCount; i++)
            {
                auto key = _renderList[i];
                int j = i - 1;
                while (j >= 0 && _renderList[j].Depth > key.Depth)
                {
                    _renderList[j + 1] = _renderList[j];
                    j--;
                }
                _renderList[j + 1] = key;
            }

            byte* pBytes = _pixels.Data();
            {
                uint* pDst = (uint*)pBytes;

                float haloCy = originY - 8.0f;
                float auraBoost = 0.35f + _smoothBass * 0.45f + _smoothBeat * 0.25f;
                for (int y = 0; y < BufH; y++)
                {
                    float t = (float)y / BufH;
                    float sr = 7.0f + 22.0f * t;
                    float sg = 11.0f + 24.0f * t;
                    float sb = 26.0f + 46.0f * t;
                    float dy = (y - haloCy) * 1.35f;
                    float dy2 = dy * dy;
                    uint* row = pDst + y * BufW;

                    for (int x = 0; x < BufW; x++)
                    {
                        float r = sr, g = sg, b = sb;
                        float dx = x - originX;
                        float d2 = dx * dx + dy2;
                        if (d2 < 12500.0f)
                        {
                            float h = 1.0f - MathF::Sqrt(d2) * (1.0f / 112.0f);
                            float h2 = h * h * auraBoost;
                            r += 35.0f * h2;
                            g += 115.0f * h2;
                            b += 145.0f * h2;
                        }
                        int st = HashInt(x, y);
                        if ((st & 511) == 0)
                        {
                            float tw = 0.45f + 0.55f * MathF::Sin(_time * 2.2f + (st & 63));
                            float v = (80.0f + 130.0f * tw) * (1.0f - t * 0.6f);
                            r += v; g += v; b += v * 1.15f;
                        }
                        row[x] = PackRgb(r, g, b);
                    }
                }

                for (int i = 0; i < DropCount; i++)
                {
                    auto& d = _drops[i];
                    float rx = d.X * cosA - d.Z * sinA;
                    float rz = d.X * sinA + d.Z * cosA;
                    int sx = (int)(originX + (rx - rz) * tileW);
                    int sy = (int)(originY + (rx + rz) * tileH - d.Y * unitY);
                    float fade = Math::Clamp(1.0f + d.Y / 11.5f, 0.1f, 1.0f);
                    uint dropCol = PackRgb(70.0f * fade, 210.0f * fade, 255.0f * fade);
                    FillRectFast(pDst, sx - 1, sy - 1, 3, 4, dropCol);
                }

                constexpr int halfW = 10;
                constexpr int halfH = 5;

                for (int i = 0; i < _cellCount; i++)
                {
                    auto& item = _renderList[i];
                    auto& cell = _cells[item.CellIdx];

                    int cx = (int)item.ScreenX;
                    int baseY = (int)item.ScreenY;
                    float vu = _vuLevels[cell.BandIdx];
                    float pk = _vuPeaks[cell.BandIdx];

                    int underH = (int)(cell.UndersideDepth * unitY);
                    DrawIsoColumn(pDst, cx, baseY + underH, underH, halfW - 1, halfH - 1,
                        PackRgb(42, 46, 66), PackRgb(28, 31, 48), PackRgb(18, 20, 34));

                    if (cell.IsCrystalVu)
                    {
                        
                        float totalUnits = cell.BaseTop + vu * 7.8f + _smoothBeat * 0.65f;
                        int colH = Math::Max(4, (int)(totalUnits * unitY));
                        float lum = Math::Clamp(0.36f + vu * 0.36f + _smoothBeat * 0.08f, 0.25f, 0.85f);
                        float cr{}; float cg{}; float cb{}; HslToRgb(cell.Hue, 0.88f, lum, cr, cg, cb);

                        uint topCol = PackRgb(cr * 1.22f + 24.0f, cg * 1.22f + 24.0f, cb * 1.22f + 24.0f);
                        uint leftCol = PackRgb(cr * 0.82f, cg * 0.82f, cb * 0.82f);
                        uint rightCol = PackRgb(cr * 0.52f, cg * 0.52f, cb * 0.52f);

                        DrawIsoColumn(pDst, cx, baseY, colH, halfW, halfH, topCol, leftCol, rightCol);

                        if (pk > vu + 0.05f && pk > 0.14f)
                        {
                            int pkY = baseY - (int)((cell.BaseTop + pk * 7.8f) * unitY) - 2;
                            uint capTop = PackRgb(220.0f, 250.0f, 255.0f);
                            uint capSide = PackRgb(cr * 0.9f, cg * 0.9f, cb * 0.9f);
                            DrawIsoColumn(pDst, cx, pkY, 3, halfW - 1, halfH - 1, capTop, capSide, capSide);
                        }
                    }
                    else if (cell.IsWaterSource)
                    {
                        int colH = Math::Max(3, (int)((cell.BaseTop + vu * 0.8f) * unitY));
                        float sh = 0.78f + 0.22f * MathF::Sin(_time * 4.0f + cell.GridZ);
                        DrawIsoColumn(pDst, cx, baseY, colH, halfW, halfH,
                            PackRgb(70.0f * sh, 225.0f * sh, 255.0f * sh),
                            PackRgb(38.0f * sh, 155.0f * sh, 210.0f * sh),
                            PackRgb(24.0f * sh, 110.0f * sh, 175.0f * sh));
                    }
                    else
                    {
                        
                        int colH = Math::Max(4, (int)((cell.BaseTop + vu * 1.15f) * unitY));
                        float glow = 1.0f + vu * 0.35f;
                        DrawIsoColumn(pDst, cx, baseY, colH, halfW, halfH,
                            PackRgb(56.0f * glow, 146.0f * glow, 116.0f * glow),
                            PackRgb(58.0f, 64.0f, 88.0f),
                            PackRgb(34.0f, 38.0f, 58.0f));
                    }
                }
            }
        }

Arr<IslandCell> _cells = Arr<IslandCell>(MaxCols);
Arr<RenderItem> _renderList = Arr<RenderItem>(MaxCols);
int _cellCount{};
Arr<WaterDrop> _drops = Arr<WaterDrop>(DropCount);
Arr<float> _vuLevels = Arr<float>(26);
Arr<float> _vuPeaks = Arr<float>(26);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
float _time{};
float _orbitAngle = 0.65f;
CanvasDevice _device{};
CanvasBitmap _bitmap{};
Arr<byte> _pixels = Arr<byte>(BufW * BufH * 4);
float _width{}, _height{};
float _dpi = 96.0f;
};
}

std::unique_ptr<IAudioVisualizer> MakeFloatingVoxelIsland()
{
    return std::make_unique<FloatingVoxelIslandVisualizer>();
}
}
