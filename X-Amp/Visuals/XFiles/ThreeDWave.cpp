// Made from ThreeDWaveVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ThreeDWaveVisualizer final : public IAudioVisualizer
{
public:
static constexpr int GridCols = 32;
static constexpr int GridRows = 26;
static constexpr float AudioSmooth = 0.20f;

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
{
            _device = device;
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;

            _time = data.Time;

            float bass = 0;
            int bassBands = Math::Min(4, data.BandLevels.Length);
            for (int i = 0; i < bassBands; i++) bass += data.BandLevels[i];
            bass /= bassBands;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;

            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
            {
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
            }

            for (int r = 0; r < GridRows; r++)
            {
                
                float bandPower = _smoothBands[Mod(r, AudioData::BandCount)];

                for (int c = 0; c < GridCols; c++)
                {
                    
                    float dx = c - GridCols / 2.0f;
                    float dz = r - GridRows / 2.0f;
                    float dist = MathF::Sqrt(dx * dx + dz * dz);

                    float wave = MathF::Sin(dist * 0.35f - _time * 4.5f) * 22.0f;
                    float audioDeform = bandPower * 55.0f * MathF::Cos((c - GridCols / 2.0f) * 0.3f);

                    _heights(c, r) = wave + audioDeform;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            float cx = _width * 0.5f;
            float cy = _height * 0.45f; 

            ds.Clear(Color::FromArgb(255, 6, 2, 18));

            float fov = 400.0f;
            float cameraHeight = 140.0f + MathF::Sin(_time * 0.8f) * 15.0f; 
            float spacingX = 38.0f;
            float spacingZ = 35.0f;

            for (int r = 0; r < GridRows; r++)
            {
                
                float z = 120.0f + r * spacingZ;
                float invZ = 1.0f / z;

                for (int c = 0; c < GridCols; c++)
                {
                    float worldX = (c - GridCols / 2.0f) * spacingX;

                    float worldY = cameraHeight - _heights(c, r);

                    _projX(c, r) = cx + (worldX * fov * invZ);
                    _projY(c, r) = cy + (worldY * fov * invZ);
                }
            }

            for (int r = GridRows - 1; r >= 0; r--)
            {
                
                float fog = Math::Clamp(1.0f - (r / (float)GridRows), 0.05f, 1.0f);
                float lineThickness = 1.6f * fog;

                byte red = (byte)(Math::Clamp((1.0f - fog) * 255 + _smoothBass * 50, 0, 255));
                byte green = (byte)(Math::Clamp(fog * 220, 0, 255));
                byte blue = (byte)(Math::Clamp(fog * 255, 0, 255));
                Color gridColor = Color::FromArgb((byte)(255 * fog), red, green, blue);

                for (int c = 0; c < GridCols - 1; c++)
                {
                    ds.DrawLine(_projX(c, r), _projY(c, r), _projX(c + 1, r), _projY(c + 1, r), gridColor, lineThickness);
                }

                if (r < GridRows - 1)
                {
                    for (int c = 0; c < GridCols; c++)
                    {
                        ds.DrawLine(_projX(c, r), _projY(c, r), _projX(c, r + 1), _projY(c, r + 1), gridColor, lineThickness * 0.8f);
                    }
                }
            }

            DrawHorizonVuMeter(ds, cx, cy);
        }

void DrawHorizonVuMeter(CanvasDrawingSession ds, float cx, float cy)
{
            int vuCount = 24;
            float vuWidth = _width * 0.55f;
            float startX = cx - vuWidth * 0.5f;
            float barW = vuWidth / vuCount;

            for (int i = 0; i < vuCount; i++)
            {
                int bandIdx = (i * AudioData::BandCount) / vuCount;
                bandIdx = Math::Min(bandIdx, AudioData::BandCount - 1);
                float level = _smoothBands[bandIdx];
                float height = Math::Max(1.0f, level * 35.0f);

                float x = startX + i * barW;
                float hue = Mod((0.55f + (float)i / vuCount * 0.25f + _time * 0.02f), 1.0f);
                auto col = HslToRgb(hue, 0.8f, 0.4f + level * 0.4f);

                ds.FillRectangle(x, cy - height, barW - 1, height,
                    Color::FromArgb(180, col.R, col.G, col.B));

                if (level > 0.1f)
                {
                    ds.DrawRectangle(x, cy - height, barW - 1, height,
                        Color::FromArgb((byte)(level * 180), 255, 255, 255), 0.5f);
                }
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            
            pipeline.BloomAmount = 0.55f;
            pipeline.BloomBlur = 3.2f;
            pipeline.BloomThreshold = 0.15f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Grid<float> _heights = Grid<float>(GridCols, GridRows);
Grid<float> _projX = Grid<float>(GridCols, GridRows);
Grid<float> _projY = Grid<float>(GridCols, GridRows);
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{};
};
}

std::unique_ptr<IAudioVisualizer> MakeThreeDWave()
{
    return std::make_unique<ThreeDWaveVisualizer>();
}
}
