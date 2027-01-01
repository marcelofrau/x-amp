// Made from ThreeDOVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ThreeDOVisualizer final : public IAudioVisualizer
{
public:
static constexpr int CubeCount = 64;
static constexpr float AudioSmooth = 0.20f;

struct Cube3D
{
float X{}, Y{}, Z{};
float Size{};
int BandIndex{};
float BaseHue{};
};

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
{
            _device = device;
            InitCubes();
        }

void InitCubes()
{
            
            for (int i = 0; i < CubeCount; i++)
            {
                float angle = (float)(_rand.NextDouble() * Math::PI * 2);
                float radius = 120.0f + (float)_rand.NextDouble() * 250.0f;

                _cubes[i] = Cube3D{ .X = MathF::Cos(angle) * radius, .Y = MathF::Sin(angle) * radius, .Z = (float)_rand.NextDouble() * 1000.0f, .Size = 14.0f + (float)_rand.NextDouble() * 10.0f, .BandIndex = Mod(i, AudioData::BandCount), .BaseHue = (float)i / CubeCount };
            }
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
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;

            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
            {
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
            }

            float speed = 250.0f + _smoothBass * 400.0f;
            float dt = (float)elapsed.TotalSeconds;

            for (int i = 0; i < CubeCount; i++)
            {
                _cubes[i].Z -= speed * dt;

                if (_cubes[i].Z <= 10.0f)
                {
                    _cubes[i].Z += 1000.0f;
                    float angle = (float)(_rand.NextDouble() * Math::PI * 2);
                    float radius = 100.0f + (float)_rand.NextDouble() * 260.0f;
                    _cubes[i].X = MathF::Cos(angle) * radius;
                    _cubes[i].Y = MathF::Sin(angle) * radius;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            float cx = _width * 0.5f;
            float cy = _height * 0.5f;

            ds.Clear(Color::FromArgb(255, 10, 4, 28));

            DrawBackgroundGrid(ds, cx, cy);

            float rotAngle = _time * 0.4f + _smoothBass * 0.2f;
            float cosR = MathF::Cos(rotAngle);
            float sinR = MathF::Sin(rotAngle);

            float fov = 380.0f; 

            for (int i = 0; i < CubeCount; i++)
            {
                auto cube = _cubes[i];

                float rx = cube.X * cosR - cube.Y * sinR;
                float ry = cube.X * sinR + cube.Y * cosR;

                float invZ = 1.0f / cube.Z;
                float screenX = cx + (rx * fov * invZ);
                float screenY = cy + (ry * fov * invZ);

                float audioScale = 1.0f + _smoothBands[cube.BandIndex] * 1.8f;
                float projectedSize = (cube.Size * audioScale * fov * invZ);

                float fog = Math::Clamp(1.0f - (cube.Z / 1000.0f), 0.05f, 1.0f);

                if (screenX > -projectedSize && screenX < _width + projectedSize &&
                    screenY > -projectedSize && screenY < _height + projectedSize)
                {
                    
                    float hue = Mod((cube.BaseHue + _time * 0.05f + _smoothBeat * 0.1f), 1.0f);
                    Color fillColor = HslToRgb(hue, 0.9f, 0.45f * fog);
                    Color wireColor = HslToRgb(Mod((hue + 0.2f), 1.0f), 1.0f, 0.85f * fog);

                    float drawX = screenX - projectedSize * 0.5f;
                    float drawY = screenY - projectedSize * 0.5f;

                    ds.FillRectangle(drawX, drawY, projectedSize, projectedSize, fillColor);

                    ds.DrawRectangle(drawX, drawY, projectedSize, projectedSize, wireColor, 1.5f);
                }
            }
        }

void DrawBackgroundGrid(CanvasDrawingSession ds, float cx, float cy)
{
            
            int ringCount = 8;
            float maxRadius = Math::Max(_width, _height) * 0.65f;

            for (int r = 1; r <= ringCount; r++)
            {
                float baseR = (r / (float)ringCount) * maxRadius;
                float pulseR = baseR + MathF::Sin(_time * 3.0f + r) * 12.0f * _smoothBass;

                float hue = Mod((0.70f + (r / (float)ringCount) * 0.25f), 1.0f);
                Color ringColor = Color::FromArgb((byte)(80 * (1.0f - r / (float)ringCount)), 
                                                 HslToRgb(hue, 0.8f, 0.5f).R, 
                                                 HslToRgb(hue, 0.8f, 0.5f).G, 
                                                 HslToRgb(hue, 0.8f, 0.5f).B);

                ds.DrawCircle(cx, cy, pulseR, ringColor, 1.5f);
            }
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            
            pipeline.BloomAmount = 0.40f;
            pipeline.BloomBlur = 2.5f;
            pipeline.BloomThreshold = 0.20f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<Cube3D> _cubes = Arr<Cube3D>(CubeCount);
Random _rand = Random();
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{};
};
}

std::unique_ptr<IAudioVisualizer> MakeThreeDO()
{
    return std::make_unique<ThreeDOVisualizer>();
}
}
