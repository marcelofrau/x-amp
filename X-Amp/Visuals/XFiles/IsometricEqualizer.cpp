// Made from IsometricEqualizerVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class IsometricEqualizerVisualizer final : public IAudioVisualizer
{
public:
static constexpr int GridX = 8;
static constexpr int GridZ = 6;
static constexpr float AudioSmooth = 0.25f;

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

            int totalCells = GridX * GridZ;
            for (int gz = 0; gz < GridZ; gz++)
            {
                for (int gx = 0; gx < GridX; gx++)
                {
                    int cellIdx = gz * GridX + gx;
                    int bandIdx = (cellIdx * AudioData::BandCount) / totalCells;
                    bandIdx = Math::Min(bandIdx, AudioData::BandCount - 1);
                    _smoothLevels[cellIdx] += (data.BandLevels[bandIdx] - _smoothLevels[cellIdx]) * AudioSmooth;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 5, 3, 10));

            DrawSkyGlow(ds);
            DrawGrid(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawSkyGlow(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f;
            float cy = _height * 0.55f;
            float beatPulse = _smoothBeat;
            float hue = Mod((_time * 0.03f), 1.0f);

            float outerR = _width * 0.35f * (1.0f + beatPulse * 0.6f);
            float outerH = _height * 0.2f * (1.0f + beatPulse * 0.5f);
            byte outerA = (byte)Math::Min(255, (int)(4 + beatPulse * 20));
            Color outerC = HslToRgb(hue, 0.5f, 0.2f);
            ds.FillEllipse(cx, cy, outerR, outerH, Color::FromArgb(outerA, outerC.R, outerC.G, outerC.B));

            float innerR = _width * 0.18f * (1.0f + beatPulse * 0.8f);
            float innerH = _height * 0.1f * (1.0f + beatPulse * 0.7f);
            byte innerA = (byte)Math::Min(255, (int)(3 + beatPulse * 28));
            Color innerC = HslToRgb(Mod((hue + 0.05f), 1.0f), 0.6f, 0.3f);
            ds.FillEllipse(cx, cy, innerR, innerH, Color::FromArgb(innerA, innerC.R, innerC.G, innerC.B));

            if (beatPulse > 0.3f)
            {
                float coreR = _width * 0.06f * beatPulse;
                float coreH = _height * 0.04f * beatPulse;
                byte coreA = (byte)Math::Min(200, (int)(beatPulse * 120));
                ds.FillEllipse(cx, cy, coreR, coreH, Color::FromArgb(coreA, 255, 255, 255));
            }
        }

void DrawGrid(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f;
            float groundY = _height * 0.68f;

            float tileW = _width * 0.065f;
            float tileH = tileW * 0.5f;
            float halfW = tileW * 0.5f * 1.22f;
            float halfH = tileH * 0.5f * 1.22f;

            float maxHeight = _height * 0.35f;

            for (int gz = 0; gz < GridZ; gz++)
            {
                for (int gx = 0; gx < GridX; gx++)
                {
                    int cellIdx = gz * GridX + gx;
                    float level = _smoothLevels[cellIdx];
                    float blockH = Math::Max(4.0f, level * maxHeight);

                    float isoX = (gx - (GridX - 1) * 0.5f) - (gz - (GridZ - 1) * 0.5f);
                    float isoY = (gx - (GridX - 1) * 0.5f) + (gz - (GridZ - 1) * 0.5f);

                    float sx = cx + isoX * halfW;
                    float sy = groundY + isoY * halfH;

                    float depthFactor = (float)(gx + gz) / (GridX + GridZ - 2);
                    float fog = Math::Max(0.4f, 1.0f - (1.0f - depthFactor) * 0.3f);

                    float gxNorm = (float)gx / (GridX - 1);
                    float colHue = Mod((0.0f + gxNorm * 0.75f), 1.0f);
                    float beatWobble = (float)Math::Sin(_time * 2.5f + gx * 1.1f) * 0.04f;
                    float hue = Mod((colHue + beatWobble), 1.0f);
                    float satBoost = 0.75f + _smoothBeat * 0.25f;
                    Color blockColor = HslToRgb(
                        hue,
                        satBoost,
                        (0.32f + level * 0.40f) * fog
                    );

                    DrawVoxelBlock(ds, sx, sy, tileW, tileH, blockH, blockColor);
                }
            }
        }

void DrawVoxelBlock(CanvasDrawingSession ds, float sx, float sy, float w, float h, float blockH, Color color)
{
            float hw = w * 0.5f;
            float hh = h * 0.5f;

            float topY = sy - blockH;

            _topFace[0] = Vector2(sx, topY - hh);
            _topFace[1] = Vector2(sx + hw, topY);
            _topFace[2] = Vector2(sx, topY + hh);
            _topFace[3] = Vector2(sx - hw, topY);

            Color topColor = Color::FromArgb(255,
                (byte)Math::Min(255, (int)(color.R * 1.3f)),
                (byte)Math::Min(255, (int)(color.G * 1.3f)),
                (byte)Math::Min(255, (int)(color.B * 1.3f)));

            _leftFace[0] = Vector2(sx - hw, topY);
            _leftFace[1] = Vector2(sx, topY + hh);
            _leftFace[2] = Vector2(sx, sy + hh);
            _leftFace[3] = Vector2(sx - hw, sy);

            Color leftColor = Color::FromArgb(255,
                (byte)(color.R * 0.70f),
                (byte)(color.G * 0.70f),
                (byte)(color.B * 0.70f));

            _rightFace[0] = Vector2(sx, topY + hh);
            _rightFace[1] = Vector2(sx + hw, topY);
            _rightFace[2] = Vector2(sx + hw, sy);
            _rightFace[3] = Vector2(sx, sy + hh);

            Color rightColor = Color::FromArgb(255,
                (byte)(color.R * 0.45f),
                (byte)(color.G * 0.45f),
                (byte)(color.B * 0.45f));

            { auto topGeo = CanvasGeometry::CreatePolygon(ds, _topFace); { auto leftGeo = CanvasGeometry::CreatePolygon(ds, _leftFace); { auto rightGeo = CanvasGeometry::CreatePolygon(ds, _rightFace);
                ds.FillGeometry(topGeo, topColor);
                ds.FillGeometry(leftGeo, leftColor);
                ds.FillGeometry(rightGeo, rightColor);
                ds.DrawGeometry(topGeo, Color::FromArgb(200, 255, 255, 255), 1.0f);
            } } }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.Rotation = 0.0f;
            pipeline.SlideX = 0.0f;
            pipeline.SlideY = 0.0f;
            pipeline.FeedbackOpacity = 0.0f;
            pipeline.FeedbackZoom = 1.0f;
            pipeline.FeedbackDecay = 0.0f;
            pipeline.BloomEnabled = false;
            pipeline.BloomAmount = 0.0f;
            pipeline.BloomBlur = 0.0f;
            pipeline.BloomThreshold = 0.65f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<Vector2> _topFace = Arr<Vector2>(4);
Arr<Vector2> _leftFace = Arr<Vector2>(4);
Arr<Vector2> _rightFace = Arr<Vector2>(4);
Arr<float> _smoothLevels = Arr<float>(GridX * GridZ);
float _smoothBass{}, _smoothBeat{}, _smoothAvg{};
};
}

std::unique_ptr<IAudioVisualizer> MakeIsometricEqualizer()
{
    return std::make_unique<IsometricEqualizerVisualizer>();
}
}
