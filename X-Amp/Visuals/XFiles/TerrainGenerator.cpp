// Made from TerrainGeneratorVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class TerrainGeneratorVisualizer final : public IAudioVisualizer
{
public:
static constexpr int MapSize = 64;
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
            return Color::FromArgb(255, (byte)((r + m) * 255), (byte)((g + m) * 255), (byte)((b + m) * 255));
        }

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;

            _time = data.Time;

            float bass = 0;
            if (data.BandLevels.Length >= 6)
            {
                for (int i = 0; i < 6; i++) bass += data.BandLevels[i];
                bass /= 6.0f;
            }
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;

            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
            {
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
            }

            float speed = 9.0f + _smoothBass * 7.0f;
            _cameraY += speed * (float)elapsed.TotalSeconds;
            if (_cameraY >= MapSize) _cameraY -= MapSize;

            GenerateVoxelHeights();
        }

void GenerateVoxelHeights()
{
            for (int y = 0; y < MapSize; y++)
            {
                for (int x = 0; x < MapSize; x++)
                {
                    int bandIdx = Mod((int)((float)x / MapSize * AudioData::BandCount), AudioData::BandCount);

                    float wave1 = MathF::Sin(_time * 2.5f + x * 0.25f + y * 0.15f) * 4.0f;
                    float wave2 = MathF::Cos(_time * 3.5f + y * 0.25f) * 3.0f * _smoothBass;

                    float audioHeight = _smoothBands[bandIdx] * 28.0f;
                    float beatSpike = (_smoothBeat > 0.4f) ? MathF::Sin(x * 0.5f) * 8.0f * _smoothBeat : 0.0f;

                    float h = 4.0f + audioHeight + wave1 + wave2 + beatSpike;
                    _heightMap(x, y) = Math::Clamp(h, 0.0f, 75.0f);
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            ds.Clear(Color::FromArgb(255, 3, 1, 10));

            RenderVoxelTerrain(ds);
        }

void RenderVoxelTerrain(CanvasDrawingSession ds)
{
            
            float horizon = _height * 0.50f;
            float focalLength = _height * 0.55f;
            int stepX = 4;
            int screenWidthInt = (int)_width;

            float maxTerrainScreenY = _height * 0.35f;

            Arr<float> yBuffer = _yBuffer;
            int needed = screenWidthInt + stepX;
            if (yBuffer == nullptr || needed > _yBufferWidth)
            {
                _yBufferWidth = needed;
                _yBuffer = Arr<float>(needed);
                yBuffer = _yBuffer;
            }
            for (int i = 0; i < needed; i++) yBuffer[i] = _height;

            float distanceStep = 0.6f;
            float maxDistance = 35.0f;

            for (float distance = 1.2f; distance < maxDistance; distance += distanceStep)
            {
                float invDistance = 1.0f / distance;
                float mapY = Mod((_cameraY + distance), MapSize);
                float fog = Math::Clamp(1.0f - (distance / maxDistance), 0.05f, 1.0f);

                for (int sx = 0; sx < screenWidthInt; sx += stepX)
                {
                    float normX = ((float)sx / _width) - 0.5f;
                    float mapX = Mod((_cameraX + normX * distance * 1.6f), MapSize);
                    if (mapX < 0) mapX += MapSize;

                    int ix = (int)mapX;
                    int iy = (int)mapY;

                    float heightValue = _heightMap(ix, iy);

                    float projectedY = horizon + (_cameraZ - heightValue) * invDistance * focalLength;

                    if (projectedY < yBuffer[sx])
                    {
                        
                        float topY = Math::Max(projectedY, maxTerrainScreenY);
                        float bottomY = yBuffer[sx];

                        if (topY < bottomY)
                        {
                            
                            float hue = Mod((0.52f + (heightValue / 75.0f) * 0.32f + _smoothBeat * 0.1f), 1.0f);
                            Color voxelColor = HslToRgb(hue, 0.85f, (0.30f + _smoothBeat * 0.25f) * fog);

                            ds.FillRectangle(sx, topY, stepX, bottomY - topY, voxelColor);

                            Color topColor = Color::FromArgb((byte)(220 * fog), 0, 255, 230);
                            ds.FillRectangle(sx, topY, stepX, 1.5f, topColor);
                        }

                        for (int k = 0; k < stepX; k++)
                        {
                            if (sx + k < yBuffer.Length) yBuffer[sx + k] = topY;
                        }
                    }
                }
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.BloomAmount = 0.35f;
            pipeline.BloomBlur = 2.0f;
            pipeline.BloomThreshold = 0.25f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Grid<float> _heightMap = Grid<float>(MapSize, MapSize);
float _cameraX = MapSize / 2.0f;
float _cameraY = 0.0f;
float _cameraZ = 35.0f;
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{};
Arr<float> _yBuffer{};
int _yBufferWidth{};
};
}

std::unique_ptr<IAudioVisualizer> MakeTerrainGenerator()
{
    return std::make_unique<TerrainGeneratorVisualizer>();
}
}
