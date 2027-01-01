// Made from ComancheVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ComancheVisualizer final : public IAudioVisualizer
{
public:
static constexpr int BufW = 320;
static constexpr int BufH = 180;
static constexpr int MaxStepsPerColumn = 58;
static constexpr float NearZ = 1.2f;
static constexpr float MaxDistance = 260.0f;
static constexpr float StepGrowth = 1.048f;
static constexpr float BaseStep = 1.4f;
static constexpr float MaxHeightScale = 42.0f;
static constexpr float HoverOffset = 12.0f;
static constexpr float HorizonFraction = 0.50f;
static constexpr float NearBoostRadius = 40.0f;
static constexpr float SpikeScale = 10.0f;
static constexpr float FovDeg = 75.0f;
static constexpr float NoiseScale = 0.045f;
static constexpr int CloudCount = 14;

struct CloudParticle
{
float X{}, Y{}, W{}, H{}, Speed{}, BaseAlpha{};
};

static Color GetTerrainColor(float h)
{
            float n = Math::Clamp(h / MaxHeightScale, 0.0f, 1.5f);
            if (n < 0.28f) return LerpColor(ColorValley, ColorLowland, n / 0.28f);
            if (n < 0.60f) return LerpColor(ColorLowland, ColorHighland, (n - 0.28f) / 0.32f);
            if (n < 0.90f) return LerpColor(ColorHighland, ColorRock, (n - 0.60f) / 0.30f);
            return LerpColor(ColorRock, ColorSnow, Math::Clamp((n - 0.90f) / 0.15f, 0.0f, 1.0f));
        }

static Color LerpColor(Color a, Color b, float t)
{
            t = Math::Clamp(t, 0.0f, 1.0f);
            return Color::FromArgb(
                (byte)(a.A + (b.A - a.A) * t),
                (byte)(a.R + (b.R - a.R) * t),
                (byte)(a.G + (b.G - a.G) * t),
                (byte)(a.B + (b.B - a.B) * t));
        }

static float ValueNoise(float x, float z)
{
            int xi = (int)MathF::Floor(x);
            int zi = (int)MathF::Floor(z);
            float xf = x - xi;
            float zf = z - zi;

            float v00 = Hash(xi, zi);
            float v10 = Hash(xi + 1, zi);
            float v01 = Hash(xi, zi + 1);
            float v11 = Hash(xi + 1, zi + 1);

            float u = xf * xf * (3.0f - 2.0f * xf);
            float v = zf * zf * (3.0f - 2.0f * zf);

            float top = v00 + (v10 - v00) * u;
            float bottom = v01 + (v11 - v01) * u;
            return top + (bottom - top) * v;
        }

static float Hash(int x, int z)
{
            
            {
                int n = x * 374761393 + z * 668265263;
                n = (n ^ (n >> 13)) * 1274126177;
                n ^= n >> 16;
                return (n & 0x7fffffff) / (float)0x7fffffff;
            }
        }

inline static Color SkyTop = Color::FromArgb(255, 28, 22, 42);
inline static Color SkyHorizon = Color::FromArgb(255, 255, 150, 118);
inline static Color ColorValley = Color::FromArgb(255, 38, 66, 40);
inline static Color ColorLowland = Color::FromArgb(255, 92, 108, 58);
inline static Color ColorHighland = Color::FromArgb(255, 130, 105, 62);
inline static Color ColorRock = Color::FromArgb(255, 145, 112, 78);
inline static Color ColorSnow = Color::FromArgb(255, 230, 220, 205);

void Initialize(CanvasDevice device) override
{ _device = device; }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.1f);

            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;
            int bassBands = Math::Min(6, data.BandLevels.Length);
            float bass = 0.0f;
            for (int i = 0; i < bassBands; i++) bass += data.BandLevels[i];
            bass /= Math::Max(1, bassBands);
            _smoothBass += (bass - _smoothBass) * 0.2f;

            if (_smoothBands == nullptr || _smoothBands.Length != data.BandLevels.Length)
                _smoothBands = Arr<float>(data.BandLevels.Length);
            for (int i = 0; i < data.BandLevels.Length; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * 0.25f;

            float forwardSpeed = 9.0f + _smoothBass * 15.0f + _smoothBeat * 9.0f;
            _camAngle += MathF::Sin(_time * 0.09f) * 0.28f * dt + _smoothBeat * 0.15f * dt;
            _camX += MathF::Cos(_camAngle) * forwardSpeed * dt;
            _camZ += MathF::Sin(_camAngle) * forwardSpeed * dt;

            float groundHeight = FractalHeight(_camX, _camZ);
            float desiredHeight = groundHeight + HoverOffset + _smoothBass * 6.0f;
            float followRate = 1.0f - MathF::Exp(-2.4f * dt);
            _camHeight += (desiredHeight - _camHeight) * followRate;

            UpdateClouds(dt);
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;
            ds.Clear(SkyTop);
            DrawSky(ds);
            DrawSunGlow(ds);
            DrawTerrain(ds);
            DrawClouds(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{
            _skyBrush.Dispose();
            _skyBrush = nullptr;
            _terrainBitmap.Dispose();
            _terrainBitmap = nullptr;
            _device = nullptr;
        }

void DrawSky(CanvasDrawingSession ds)
{
            float horizonY = _height * HorizonFraction;
            if (_skyBrush == nullptr || Math::Abs(_skyBrushHorizonY - horizonY) > 0.5f)
            {
                _skyBrush.Dispose();
                _skyBrush = [&] { auto _o = CanvasLinearGradientBrush(_device, SkyTop, SkyHorizon); _o.StartPoint = Vector2(0, 0); _o.EndPoint = Vector2(0, horizonY); return _o; }();
                _skyBrushHorizonY = horizonY;
            }
            ds.FillRectangle(0, 0, _width, horizonY, _skyBrush);
            ds.FillRectangle(0, horizonY, _width, _height - horizonY, SkyHorizon);
        }

void DrawSunGlow(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float r = _height * 0.09f * (1.0f + _smoothBeat * 0.25f);
            ds.FillEllipse(cx, cy, r * 1.8f, r * 1.8f, Color::FromArgb(40, 255, 200, 140));
            ds.FillEllipse(cx, cy, r, r, Color::FromArgb(220, 255, 225, 180));
        }

void InitClouds()
{
            _clouds = Arr<CloudParticle>(CloudCount);
            auto rng = Random(137);
            for (int i = 0; i < CloudCount; i++)
            {
                _clouds[i] = CloudParticle{ .X = (float)rng.NextDouble() * _width, .Y = (float)rng.NextDouble() * _height * 0.32f, .W = 40.0f + (float)rng.NextDouble() * 120.0f, .H = 12.0f + (float)rng.NextDouble() * 20.0f, .Speed = 6.0f + (float)rng.NextDouble() * 10.0f, .BaseAlpha = 0.08f + (float)rng.NextDouble() * 0.12f };
            }
        }

void DrawClouds(CanvasDrawingSession ds)
{
            if (_clouds == nullptr) return;
            float beatPulse = 1.0f + _smoothBeat * 0.4f;
            float bandBoost = _smoothBass * 0.3f;
            for (auto cloud : _clouds)
            {
                float alpha = Math::Min(cloud.BaseAlpha + bandBoost, 0.35f);
                float w = cloud.W * beatPulse;
                float h = cloud.H * beatPulse;
                ds.FillRoundedRectangle(cloud.X - w * 0.5f, cloud.Y - h * 0.5f, w, h, h * 0.5f, h * 0.5f,
                    Color::FromArgb((byte)(alpha * 255.0f), 220, 225, 235));
            }
        }

void UpdateClouds(float dt)
{
            if (_clouds == nullptr && _width > 0 && _height > 0)
                InitClouds();
            if (_clouds == nullptr) return;
            float wind = 1.0f + _smoothBass * 0.5f + _smoothBeat * 0.3f;
            for (int i = 0; i < _clouds.Length; i++)
            {
                _clouds[i].X += _clouds[i].Speed * wind * dt;
                if (_clouds[i].X - _clouds[i].W > _width)
                    _clouds[i].X = -_clouds[i].W;
            }
        }

void DrawTerrain(CanvasDrawingSession ds)
{
            if (_terrainBitmap == nullptr)
            {
                _terrainBitmap = CanvasBitmap::CreateFromBytes(
                    _device, _terrainBytes, BufW, BufH, DirectXPixelFormat::B8G8R8A8UIntNormalized,
                    ds.Dpi > 0.0f ? ds.Dpi : 96.0f);
            }

            float horizonY = BufH * HorizonFraction;
            float fovRad = FovDeg * MathF::PI / 180.0f;
            float scaleY = BufH * 1.42f;

            byte* pBytes = _terrainBytes.Data();
            {
                uint* pDst = (uint*)pBytes;
                int total = BufW * BufH;
                for (int i = 0; i < total; i++) pDst[i] = 0u; 

                for (int c = 0; c < BufW; c++)
                {
                    float t = (c + 0.5f) / BufW - 0.5f;
                    float rayAngle = _camAngle + t * fovRad;
                    float cosA = MathF::Cos(rayAngle), sinA = MathF::Sin(rayAngle);

                    float bandEnergy = 0.0f;
                    if (_smoothBands != nullptr && _smoothBands.Length > 0)
                    {
                        int bandIdx = (int)((float)c / BufW * _smoothBands.Length);
                        bandEnergy = _smoothBands[Math::Min(bandIdx, _smoothBands.Length - 1)];
                    }

                    int currentTop = BufH;
                    float distance = NearZ;
                    float step = BaseStep;

                    for (int s = 0; s < MaxStepsPerColumn && distance < MaxDistance; s++)
                    {
                        float sx = _camX + cosA * distance;
                        float sz = _camZ + sinA * distance;
                        float h = FractalHeight(sx, sz);

                        if (distance < NearBoostRadius)
                            h += bandEnergy * SpikeScale * (1.0f - distance / NearBoostRadius);

                        float heightFade = Math::Clamp((distance - NearZ) / 45.0f, 0.0f, 1.0f);
                        heightFade = heightFade * heightFade * (3.0f - 2.0f * heightFade);
                        h *= heightFade;

                        int screenY = (int)(horizonY + (_camHeight - h) / distance * scaleY);
                        if (screenY < 0) screenY = 0;

                        if (screenY < currentTop)
                        {
                            float fogT = Math::Clamp(distance / MaxDistance, 0.0f, 1.0f);
                            fogT *= fogT;
                            Color terrainCol = GetTerrainColor(h);
                            Color finalCol = LerpColor(terrainCol, SkyHorizon, fogT);
                            uint px = 0xFF000000u | ((uint)finalCol.R << 16) | ((uint)finalCol.G << 8) | finalCol.B;

                            for (int y = screenY; y < currentTop; y++)
                                pDst[y * BufW + c] = px;

                            currentTop = screenY;
                            if (currentTop <= 0) break;
                        }

                        distance += step;
                        step *= StepGrowth;
                    }
                }
            }

            _terrainBitmap.SetPixelBytes(_terrainBytes);
            ds.DrawImage(_terrainBitmap, Rect(0, 0, _width, _height), _terrainBitmap.Bounds,
                1.0f, CanvasImageInterpolation::Linear);
        }

float FractalHeight(float x, float z)
{
            float amp = 1.0f, freq = NoiseScale, sum = 0.0f, acc = 0.0f;
            for (int oct = 0; oct < 3; oct++)
            {
                acc += ValueNoise(x * freq, z * freq) * amp;
                sum += amp;
                amp *= 0.5f;
                freq *= 2.0f;
            }
            float n = acc / sum;
            float ridge = 1.0f - MathF::Abs(n * 2.0f - 1.0f);
            float shaped = MathF::Pow(Math::Clamp(ridge, 0.0f, 1.0f), 1.6f);
            return shaped * MaxHeightScale * (0.65f + _smoothBass * 0.25f);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.0f;
            pipeline.FeedbackZoom = 1.0f;
            pipeline.BloomAmount = 0.14f;
            pipeline.BloomBlur = 4.5f;
            pipeline.BloomThreshold = 0.55f;
            pipeline.VignetteEnabled = true;
        }

CanvasDevice _device{};
CanvasLinearGradientBrush _skyBrush{};
float _skyBrushHorizonY{};
CanvasBitmap _terrainBitmap{};
Arr<byte> _terrainBytes = Arr<byte>(BufW * BufH * 4);
float _width{}, _height{}, _time{};
float _camX{}, _camZ{}, _camAngle{}, _camHeight{};
float _smoothBass{}, _smoothBeat{};
Arr<float> _smoothBands{};
Arr<CloudParticle> _clouds{};
};
}

std::unique_ptr<IAudioVisualizer> MakeComanche()
{
    return std::make_unique<ComancheVisualizer>();
}
}
