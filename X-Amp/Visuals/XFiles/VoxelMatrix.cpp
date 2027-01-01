// Made from VoxelMatrixVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class VoxelMatrixVisualizer final : public IAudioVisualizer
{
public:
static constexpr int GridX = 8;
static constexpr int GridZ = 8;
static constexpr float AudioSmooth = 0.25f;

struct VoxelCell
{
float Depth{};
float RotX{};
float RotZ{};
int CellIndex{};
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
            return Color::FromArgb(255, (byte)((r + m) * 255), (byte)((g + m) * 255), (byte)((b + m) * 255));
        }

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;

            float bass = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            float avg = 0;
            for (int i = 0; i < AudioData::BandCount; i++) avg += data.BandLevels[i]; avg /= AudioData::BandCount;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            _smoothAvg += (avg - _smoothAvg) * AudioSmooth;

            _cameraAngle += (0.15f + _smoothAvg * 0.2f) * (float)elapsed.TotalSeconds;

            int totalCells = GridX * GridZ;
            for (int gz = 0; gz < GridZ; gz++)
            {
                for (int gx = 0; gx < GridX; gx++)
                {
                    int cellIdx = gz * GridX + gx;
                    int bandIdx = ((totalCells - 1 - cellIdx) * AudioData::BandCount) / totalCells;
                    bandIdx = Math::Min(bandIdx, AudioData::BandCount - 1);
                    _smoothLevels[cellIdx] += (data.BandLevels[bandIdx] - _smoothLevels[cellIdx]) * AudioSmooth;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            ds.Clear(Color::FromArgb(255, 4, 2, 10));

            DrawSkyGlow(ds);
            DrawCity(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawSkyGlow(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f;
            float cy = _height * 0.35f;
            float rx = _width * 0.5f;
            float ry = _height * 0.25f;

            Color c = HslToRgb(Mod((_time * 0.02f), 1.0f), 0.8f, 0.25f + _smoothBeat * 0.15f);
            byte alpha = (byte)(30 + _smoothBeat * 40);

            ds.FillCircle(cx, cy, ry, Color::FromArgb(alpha, c.R, c.G, c.B));
            ds.FillCircle(cx, cy, ry * 0.4f, Color::FromArgb((byte)(alpha * 1.5f), 255, 255, 255));
        }

void DrawCity(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f;
            float groundY = _height * 0.65f;
            float tileW = _width * 0.055f;
            float tileH = tileW * 0.5f;
            float maxHeight = _height * 0.30f;

            float cosCam = (float)Math::Cos(_cameraAngle);
            float sinCam = (float)Math::Sin(_cameraAngle);

            int cellCounter = 0;
            for (int gz = 0; gz < GridZ; gz++)
            {
                for (int gx = 0; gx < GridX; gx++)
                {
                    float relX = gx - (GridX - 1) * 0.5f;
                    float relZ = gz - (GridZ - 1) * 0.5f;

                    float rotX = relX * cosCam - relZ * sinCam;
                    float rotZ = relX * sinCam + relZ * cosCam;

                    _renderCells[cellCounter] = VoxelCell{ .Depth = rotZ, .RotX = rotX, .RotZ = rotZ, .CellIndex = gz * GridX + gx };
                    cellCounter++;
                }
            }

            Array::Sort(_renderCells, [&](const auto& a, const auto& b) { return CompareTo(a.Depth, b.Depth); });

            for (int i = 0; i < _renderCells.Length; i++)
            {
                auto cell = _renderCells[i];
                int cellIdx = cell.CellIndex;

                float level = _smoothLevels[cellIdx];
                float blockH = Math::Max(3.0f, level * maxHeight);

                float depthOffset = cell.RotZ + GridZ * 0.5f;
                float depthScale = 1.0f / (1.0f + depthOffset * 0.06f);

                float sx = cx + cell.RotX * tileW * depthScale;
                float sy = groundY + cell.RotZ * tileH * 0.45f * depthScale;
                float drawW = tileW * 0.85f * depthScale;
                float drawH = tileH * 0.45f * depthScale;
                float drawBlockH = blockH * depthScale;

                float fog = Math::Clamp(1.0f - (depthOffset * 0.05f), 0.2f, 1.0f);
                float bandT = (float)cellIdx / (_renderCells.Length - 1);

                Color blockColor = HslToRgb(
                    Mod((0.55f - bandT * 0.35f + _time * 0.03f), 1.0f),
                    0.85f,
                    (0.3f + level * 0.4f) * fog
                );

                DrawVoxelBlock(ds, sx, sy, drawW, drawH, drawBlockH, blockColor, level);
            }
        }

void DrawVoxelBlock(CanvasDrawingSession ds, float sx, float sy, float w, float h, float blockH, Color color, float level)
{
            float hw = w * 0.5f;
            float hh = h * 0.5f;

            _polyBuffer[0] = Vector2(sx, sy - blockH);
            _polyBuffer[1] = Vector2(sx + hw, sy - blockH + hh);
            _polyBuffer[2] = Vector2(sx, sy - blockH + h);
            _polyBuffer[3] = Vector2(sx - hw, sy - blockH + hh);

            Color topColor = Color::FromArgb(255,
                (byte)Math::Min(255, color.R * 1.5f),
                (byte)Math::Min(255, color.G * 1.5f),
                (byte)Math::Min(255, color.B * 1.5f));

            { auto geo = CanvasGeometry::CreatePolygon(ds, _polyBuffer);
                ds.FillGeometry(geo, topColor);
            }

            _polyBuffer[0] = Vector2(sx, sy - blockH + h);
            _polyBuffer[1] = Vector2(sx - hw, sy - blockH + hh);
            _polyBuffer[2] = Vector2(sx - hw, sy + hh);
            _polyBuffer[3] = Vector2(sx, sy + h);

            Color leftColor = Color::FromArgb(255, (byte)(color.R * 0.6f), (byte)(color.G * 0.6f), (byte)(color.B * 0.6f));

            { auto geo = CanvasGeometry::CreatePolygon(ds, _polyBuffer);
                ds.FillGeometry(geo, leftColor);
            }

            _polyBuffer[0] = Vector2(sx, sy - blockH + h);
            _polyBuffer[1] = Vector2(sx + hw, sy - blockH + hh);
            _polyBuffer[2] = Vector2(sx + hw, sy + hh);
            _polyBuffer[3] = Vector2(sx, sy + h);

            Color rightColor = Color::FromArgb(255, (byte)(color.R * 0.35f), (byte)(color.G * 0.35f), (byte)(color.B * 0.35f));

            { auto geo = CanvasGeometry::CreatePolygon(ds, _polyBuffer);
                ds.FillGeometry(geo, rightColor);
            }

            if (level > 0.3f)
            {
                Color wireColor = Color::FromArgb((byte)(level * 200), 255, 255, 255);
                ds.DrawLine(sx, sy - blockH, sx + hw, sy - blockH + hh, wireColor, 1.2f);
                ds.DrawLine(sx + hw, sy - blockH + hh, sx, sy - blockH + h, wireColor, 1.2f);
                ds.DrawLine(sx, sy - blockH + h, sx - hw, sy - blockH + hh, wireColor, 1.2f);
                ds.DrawLine(sx - hw, sy - blockH + hh, sx, sy - blockH, wireColor, 1.2f);
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.65f;
            pipeline.FeedbackZoom = 1.003f;
            pipeline.FeedbackDecay = 0.015f;
            pipeline.BloomAmount = 0.30f;
            pipeline.BloomBlur = 5.0f;
            pipeline.BloomThreshold = 0.20f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothLevels = Arr<float>(GridX * GridZ);
float _smoothBass{}, _smoothBeat{}, _smoothAvg{};
float _cameraAngle{};
Arr<VoxelCell> _renderCells = Arr<VoxelCell>(GridX * GridZ);
Arr<Vector2> _polyBuffer = Arr<Vector2>(4);
};
}

std::unique_ptr<IAudioVisualizer> MakeVoxelMatrix()
{
    return std::make_unique<VoxelMatrixVisualizer>();
}
}
