// Made from StarfieldVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class StarfieldVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.22f;
static constexpr int BgStarCount = 240;
static constexpr int StarCount = 720;
static constexpr int NebulaCount = 5;
static constexpr int GalaxyStarCount = 140;
static constexpr int PlanetCount = 4;
static constexpr int CometCount = 3;

static void DrawPlanetRing(CanvasDrawingSession ds, float sx, float sy, float radius, float tilt, float hue, float depthFade, bool frontHalf, CanvasStrokeStyle stroke)
{
            float rx = radius * 2.15f;
            float ry = radius * 0.48f;
            float cosT = MathF::Cos(tilt);
            float sinT = MathF::Sin(tilt);

            Color ringOuter = HslToRgb(hue + 0.06f, 0.36f, 0.66f);
            Color ringInner = HslToRgb(hue + 0.02f, 0.42f, 0.52f);
            byte aOuter = (byte)Math::Clamp(depthFade * 130.0f, 0.0f, 175.0f);
            byte aInner = (byte)Math::Clamp(depthFade * 95.0f, 0.0f, 130.0f);

            constexpr int segs = 16;
            float startA = frontHalf ? 0.0f : MathF::PI;
            float endA = frontHalf ? MathF::PI : MathF::PI * 2.0f;
            float step = (endA - startA) / segs;

            float prevOx = 0, prevOy = 0, prevIx = 0, prevIy = 0;
            for (int s = 0; s <= segs; s++)
            {
                float a = startA + s * step;
                float ca = MathF::Cos(a);
                float sa = MathF::Sin(a);

                float lx = ca * rx, ly = sa * ry;
                float ox = sx + lx * cosT - ly * sinT;
                float oy = sy + lx * sinT + ly * cosT;

                float ilx = ca * rx * 0.78f, ily = sa * ry * 0.78f;
                float ix = sx + ilx * cosT - ily * sinT;
                float iy = sy + ilx * sinT + ily * cosT;

                if (s > 0)
                {
                    ds.DrawLine(prevOx, prevOy, ox, oy,
                        Color::FromArgb(aOuter, ringOuter.R, ringOuter.G, ringOuter.B),
                        Math::Max(1.4f, radius * 0.11f), stroke);
                    ds.DrawLine(prevIx, prevIy, ix, iy,
                        Color::FromArgb(aInner, ringInner.R, ringInner.G, ringInner.B),
                        Math::Max(1.0f, radius * 0.07f), stroke);
                }

                prevOx = ox; prevOy = oy;
                prevIx = ix; prevIy = iy;
            }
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

inline static Arr<Color> StarPalette = MakeArray({
            Color::FromArgb(255, 165, 205, 255), 
            Color::FromArgb(255, 205, 225, 255), 
            Color::FromArgb(255, 248, 250, 255), 
            Color::FromArgb(255, 255, 246, 228), 
            Color::FromArgb(255, 255, 228, 178), 
            Color::FromArgb(255, 255, 196, 145), 
            Color::FromArgb(255, 215, 195, 255), 
        });

void Initialize(CanvasDevice device) override
{
            _device = device;
            InitBackdropStars();
            InitWarpStars();
            InitNebulae();
            InitGalaxy();
            InitPlanets();
            InitComets();
            RebuildBrushes();
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
            if (_starX == nullptr)
            {
                InitBackdropStars();
                InitWarpStars();
                InitNebulae();
                InitGalaxy();
                InitPlanets();
                InitComets();
            }
            RebuildBrushes();
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;
            float dt = Math::Clamp((float)elapsed.TotalSeconds, 0.001f, 0.05f);
            _time += dt;

            int n = data.BandLevels.Length;
            float bass = 0, mid = 0, treble = 0;
            int bEnd = Math::Min(6, n);
            int mStart = Math::Min(8, n), mEnd = Math::Min(18, n);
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
            float energy = (bass + mid + treble) / 3.0f;
            _smoothEnergy += (energy - _smoothEnergy) * AudioSmooth;

            _beatPulse = Math::Max(_beatPulse * MathF::Pow(0.06f, dt), data.Beat);
            _warpBoost += ((_smoothBass * 1.4f + _beatPulse * 1.2f) - _warpBoost) * Math::Min(1.0f, dt * 8.0f);

            for (int i = 0; i < 32; i++)
            {
                float target = i < n ? data.BandLevels[i] : 0.0f;
                float rate = target > _vuBands[i] ? 0.45f : 0.14f;
                _vuBands[i] += (target - _vuBands[i]) * rate;
            }

            float baseSpeed = (0.28f + _warpBoost * 0.65f) * dt;
            for (int i = 0; i < StarCount; i++)
            {
                _starPrevZ[i] = _starZ[i];
                _starZ[i] -= baseSpeed * _starSpeed[i];
                if (_starZ[i] <= 0.025f)
                {
                    ResetWarpStar(i, true);
                }
            }

            _galRotation += (0.045f + _smoothMid * 0.08f) * dt;

            float planetSpeed = (0.045f + _smoothBass * 0.07f) * dt;
            for (int i = 0; i < PlanetCount; i++)
            {
                _planetZ[i] -= planetSpeed;
                _planetMoonAngle[i] += (0.9f + i * 0.25f) * dt;
                if (_planetZ[i] <= 0.14f)
                {
                    ResetPlanet(i, true);
                }
            }

            for (int i = 0; i < CometCount; i++)
            {
                if (_cometLife[i] > 0.0f)
                {
                    _cometX[i] += _cometVx[i] * dt;
                    _cometY[i] += _cometVy[i] * dt;
                    _cometLife[i] -= dt;
                }
                else
                {
                    _cometCooldown[i] -= dt * (1.0f + _smoothTreble * 2.5f + _beatPulse * 2.0f);
                    if (_cometCooldown[i] <= 0.0f)
                    {
                        SpawnComet(i);
                    }
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            float cx = _width * 0.5f + MathF::Sin(_time * 0.23f) * _width * 0.045f;
            float cy = _height * 0.5f + MathF::Cos(_time * 0.17f) * _height * 0.04f;

            if (_spaceBgBrush != nullptr)
            {
                ds.FillRectangle(0, 0, _width, _height, _spaceBgBrush);
            }
            else
            {
                ds.Clear(Color::FromArgb(255, 2, 3, 9));
            }

            DrawNebulae(ds);

            DrawGalaxy(ds);

            DrawBackdropStars(ds);

            DrawComets(ds);

            DrawPulsarAperture(ds, cx, cy);

            DrawWarpStars(ds, cx, cy);

            DrawPlanets(ds, cx, cy);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.38f;
            pipeline.FeedbackZoom = 1.006f;
            pipeline.FeedbackDecay = 0.025f;
            pipeline.BloomEnabled = true;
            pipeline.BloomAmount = 0.34f;
            pipeline.BloomBlur = 6.5f;
            pipeline.BloomThreshold = 0.25f;
        }

void Dispose() override
{
            DisposeBrushes();
            _device = nullptr;
        }

void DisposeBrushes()
{
            _spaceBgBrush.Dispose();
            _spaceBgBrush = nullptr;
            _galaxyCoreBrush.Dispose();
            _galaxyCoreBrush = nullptr;
            if (_nebBrushes != nullptr)
            {
                for (int i = 0; i < _nebBrushes.Length; i++)
                {
                    _nebBrushes[i].Dispose();
                    _nebBrushes[i] = nullptr;
                }
            }
        }

void RebuildBrushes()
{
            DisposeBrushes();
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            float maxR = MathF::Sqrt(_width * _width + _height * _height) * 0.65f;
            _spaceBgBrush = [&] { auto _o = CanvasRadialGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(255, 7, 10, 24) },
                CanvasGradientStop{ .Position = 0.55f, .Color = Color::FromArgb(255, 3, 5, 14) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 1, 2, 6) }
            })); _o.Center = Vector2(_width * 0.5f, _height * 0.5f); _o.RadiusX = maxR; _o.RadiusY = maxR; return _o; }();

            Arr<Color> nebColors = MakeArray({
                Color::FromArgb(44, 58, 92, 220),
                Color::FromArgb(38, 165, 52, 195),
                Color::FromArgb(34, 24, 155, 195),
                Color::FromArgb(36, 110, 48, 210),
                Color::FromArgb(30, 210, 72, 130)
            });

            _nebBrushes = Arr<CanvasRadialGradientBrush>(NebulaCount);
            for (int i = 0; i < NebulaCount; i++)
            {
                Color c = nebColors[Mod(i, nebColors.Length)];
                _nebBrushes[i] = CanvasRadialGradientBrush(_device, MakeArray({
                    CanvasGradientStop{ .Position = 0.0f, .Color = c },
                    CanvasGradientStop{ .Position = 0.45f, .Color = Color::FromArgb((byte)(c.A * 0.45f), c.R, c.G, c.B) },
                    CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(0, c.R, c.G, c.B) }
                }));
            }

            _galaxyCoreBrush = CanvasRadialGradientBrush(_device, MakeArray({
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(145, 255, 242, 215) },
                CanvasGradientStop{ .Position = 0.35f, .Color = Color::FromArgb(65, 175, 155, 255) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(0, 70, 95, 210) }
            }));
        }

void InitBackdropStars()
{
            _bgX = Arr<float>(BgStarCount);
            _bgY = Arr<float>(BgStarCount);
            _bgSize = Arr<float>(BgStarCount);
            _bgPhase = Arr<float>(BgStarCount);
            _bgTwinkleSpeed = Arr<float>(BgStarCount);
            _bgColor = Arr<Color>(BgStarCount);

            for (int i = 0; i < BgStarCount; i++)
            {
                _bgX[i] = (float)_rng.NextDouble();
                _bgY[i] = (float)_rng.NextDouble();
                float r = (float)_rng.NextDouble();
                _bgSize[i] = 0.6f + r * r * 1.6f;
                _bgPhase[i] = (float)(_rng.NextDouble() * Math::PI * 2.0);
                _bgTwinkleSpeed[i] = 1.2f + (float)_rng.NextDouble() * 3.5f;
                _bgColor[i] = StarPalette[_rng.Next(StarPalette.Length)];
            }
        }

void InitWarpStars()
{
            _starX = Arr<float>(StarCount);
            _starY = Arr<float>(StarCount);
            _starZ = Arr<float>(StarCount);
            _starPrevZ = Arr<float>(StarCount);
            _starSpeed = Arr<float>(StarCount);
            _starBrightness = Arr<float>(StarCount);
            _starColor = Arr<Color>(StarCount);

            for (int i = 0; i < StarCount; i++)
                ResetWarpStar(i, false);
        }

void ResetWarpStar(int i, bool farSpawn)
{

            float angle = (float)(_rng.NextDouble() * Math::PI * 2.0);
            float radius = 0.04f + MathF::Pow((float)_rng.NextDouble(), 0.65f) * 1.45f;
            _starX[i] = MathF::Cos(angle) * radius;
            _starY[i] = MathF::Sin(angle) * radius * 0.72f;
            _starZ[i] = farSpawn
                ? 0.92f + (float)_rng.NextDouble() * 0.35f
                : 0.05f + (float)_rng.NextDouble() * 1.22f;
            _starPrevZ[i] = _starZ[i];
            _starSpeed[i] = 0.55f + (float)_rng.NextDouble() * 1.35f;
            _starBrightness[i] = 0.45f + (float)_rng.NextDouble() * 0.55f;
            _starColor[i] = StarPalette[_rng.Next(StarPalette.Length)];
        }

void InitNebulae()
{
            _nebX = Arr<float>{ 0.22f, 0.76f, 0.62f, 0.32f, 0.80f };
            _nebY = Arr<float>{ 0.28f, 0.30f, 0.72f, 0.74f, 0.68f };
            _nebRx = Arr<float>{ 0.34f, 0.30f, 0.32f, 0.28f, 0.26f };
            _nebRy = Arr<float>{ 0.26f, 0.24f, 0.25f, 0.22f, 0.22f };
            _nebDriftX = Arr<float>{ 0.04f, -0.035f, 0.03f, -0.025f, -0.03f };
            _nebDriftY = Arr<float>{ 0.025f, 0.03f, -0.025f, -0.02f, 0.025f };
            _nebPhase = Arr<float>{ 0.0f, 1.4f, 2.7f, 4.1f, 5.3f };
        }

void InitGalaxy()
{
            _galAngle = Arr<float>(GalaxyStarCount);
            _galRadius = Arr<float>(GalaxyStarCount);
            _galSize = Arr<float>(GalaxyStarCount);
            _galColor = Arr<Color>(GalaxyStarCount);

            for (int i = 0; i < GalaxyStarCount; i++)
            {
                int arm = Mod(i, 2);
                float t = (float)_rng.NextDouble();
                float r = 0.08f + t * 0.92f;
                float scatter = ((float)_rng.NextDouble() - 0.5f) * (0.45f + t * 0.6f);
                _galAngle[i] = arm * MathF::PI + r * 3.8f + scatter;
                _galRadius[i] = r;
                _galSize[i] = 0.7f + (1.0f - t) * 1.4f;
                _galColor[i] = t < 0.3f
                    ? Color::FromArgb(170, 255, 232, 195)
                    : (Mod(i, 3) == 0 ? Color::FromArgb(145, 165, 195, 255) : Color::FromArgb(135, 205, 175, 255));
            }
        }

void InitPlanets()
{
            _planetX = Arr<float>(PlanetCount);
            _planetY = Arr<float>(PlanetCount);
            _planetZ = Arr<float>(PlanetCount);
            _planetRadius = Arr<float>(PlanetCount);
            _planetTilt = Arr<float>(PlanetCount);
            _planetHue = Arr<float>(PlanetCount);
            _planetHasRing = Arr<bool>(PlanetCount);
            _planetHasMoon = Arr<bool>(PlanetCount);
            _planetMoonAngle = Arr<float>(PlanetCount);

            for (int i = 0; i < PlanetCount; i++)
            {
                ResetPlanet(i, false);
                _planetZ[i] = 0.45f + i * 0.42f;
            }
        }

void ResetPlanet(int i, bool farSpawn)
{
            
            float angle = (float)(_rng.NextDouble() * Math::PI * 2.0);
            float dist = 0.28f + (float)_rng.NextDouble() * 0.42f;
            _planetX[i] = MathF::Cos(angle) * dist;
            _planetY[i] = MathF::Sin(angle) * dist * 0.62f;
            _planetZ[i] = farSpawn ? 1.55f + (float)_rng.NextDouble() * 0.45f : 0.55f + (float)_rng.NextDouble() * 1.25f;
            _planetRadius[i] = 16.0f + (float)_rng.NextDouble() * 20.0f;
            _planetTilt[i] = -0.35f + (float)_rng.NextDouble() * 0.7f;
            
            Arr<float> paletteHues = { 0.07f, 0.58f, 0.96f, 0.76f, 0.48f, 0.12f };
            _planetHue[i] = paletteHues[_rng.Next(paletteHues.Length)] + ((float)_rng.NextDouble() - 0.5f) * 0.04f;
            _planetHasRing[i] = _rng.Next(100) < 48;
            _planetHasMoon[i] = !_planetHasRing[i] && _rng.Next(100) < 65;
            _planetMoonAngle[i] = (float)(_rng.NextDouble() * Math::PI * 2.0);
        }

void InitComets()
{
            _cometX = Arr<float>(CometCount);
            _cometY = Arr<float>(CometCount);
            _cometVx = Arr<float>(CometCount);
            _cometVy = Arr<float>(CometCount);
            _cometLife = Arr<float>(CometCount);
            _cometMaxLife = Arr<float>(CometCount);
            _cometCooldown = Arr<float>(CometCount);
            _cometColor = Arr<Color>(CometCount);

            for (int i = 0; i < CometCount; i++)
            {
                _cometLife[i] = 0.0f;
                _cometCooldown[i] = 0.8f + i * 2.2f;
            }
        }

void SpawnComet(int i)
{
            bool fromLeft = _rng.Next(2) == 0;
            _cometX[i] = fromLeft ? -0.05f : 1.05f;
            _cometY[i] = 0.06f + (float)_rng.NextDouble() * 0.42f;
            float speed = 0.48f + (float)_rng.NextDouble() * 0.35f;
            float dirX = fromLeft ? 1.0f : -1.0f;
            _cometVx[i] = dirX * speed;
            _cometVy[i] = 0.16f + (float)_rng.NextDouble() * 0.22f;
            _cometMaxLife[i] = 1.2f + (float)_rng.NextDouble() * 0.9f;
            _cometLife[i] = _cometMaxLife[i];
            _cometCooldown[i] = 2.5f + (float)_rng.NextDouble() * 4.5f;
            _cometColor[i] = _rng.Next(2) == 0
                ? Color::FromArgb(255, 170, 230, 255)
                : Color::FromArgb(255, 255, 230, 185);
        }

void DrawNebulae(CanvasDrawingSession ds)
{
            if (_nebBrushes == nullptr) return;
            float breath = 1.0f + _smoothBass * 0.16f + _beatPulse * 0.08f;
            float alphaBoost = 0.72f + _smoothEnergy * 0.55f;

            for (int i = 0; i < NebulaCount; i++)
            {
                auto brush = _nebBrushes[i];
                if (brush == nullptr) continue;
                float nx = (_nebX[i] + MathF::Sin(_time * 0.11f + _nebPhase[i]) * _nebDriftX[i]) * _width;
                float ny = (_nebY[i] + MathF::Cos(_time * 0.09f + _nebPhase[i]) * _nebDriftY[i]) * _height;
                float rx = _nebRx[i] * _width * breath;
                float ry = _nebRy[i] * _height * breath;

                brush.Center = Vector2(nx, ny);
                brush.RadiusX = rx;
                brush.RadiusY = ry;
                brush.Opacity = Math::Clamp(alphaBoost, 0.5f, 1.0f);
                ds.FillEllipse(nx, ny, rx, ry, brush);
            }
        }

void DrawGalaxy(CanvasDrawingSession ds)
{
            float gx = _width * 0.78f + MathF::Sin(_time * 0.08f) * _width * 0.015f;
            float gy = _height * 0.24f + MathF::Cos(_time * 0.07f) * _height * 0.015f;
            float scale = Math::Min(_width, _height) * 0.13f;

            if (_galaxyCoreBrush != nullptr)
            {
                _galaxyCoreBrush.Center = Vector2(gx, gy);
                _galaxyCoreBrush.RadiusX = scale * 0.55f;
                _galaxyCoreBrush.RadiusY = scale * 0.24f;
                _galaxyCoreBrush.Opacity = 0.75f + _smoothMid * 0.25f;
                ds.FillEllipse(gx, gy, scale * 0.55f, scale * 0.24f, _galaxyCoreBrush);
            }

            constexpr float tiltCos = 0.92f;
            constexpr float tiltSin = -0.39f;
            for (int i = 0; i < GalaxyStarCount; i++)
            {
                float a = _galAngle[i] + _galRotation;
                float r = _galRadius[i] * scale;
                float lx = MathF::Cos(a) * r;
                float ly = MathF::Sin(a) * r * 0.42f; 
                float px = gx + lx * tiltCos - ly * tiltSin;
                float py = gy + lx * tiltSin + ly * tiltCos;
                ds.FillCircle(px, py, _galSize[i], _galColor[i]);
            }
        }

void DrawBackdropStars(CanvasDrawingSession ds)
{
            float driftX = MathF::Sin(_time * 0.05f) * 6.0f;
            float driftY = MathF::Cos(_time * 0.04f) * 4.0f;
            float twinkleBoost = 0.25f + _smoothTreble * 0.5f;

            for (int i = 0; i < BgStarCount; i++)
            {
                float twinkle = 0.55f + 0.45f * MathF::Sin(_time * _bgTwinkleSpeed[i] + _bgPhase[i]);
                float alpha = Math::Clamp(0.28f + twinkle * (0.45f + twinkleBoost * 0.3f), 0.12f, 0.95f);
                Color c = _bgColor[i];
                byte a = (byte)(alpha * 255.0f);
                float sx = _bgX[i] * _width + driftX;
                float sy = _bgY[i] * _height + driftY;
                ds.FillCircle(sx, sy, _bgSize[i], Color::FromArgb(a, c.R, c.G, c.B));
            }
        }

void DrawComets(CanvasDrawingSession ds)
{
            auto stroke = AudioVisualizerBase::RoundCapStroke;
            for (int i = 0; i < CometCount; i++)
            {
                if (_cometLife[i] <= 0.0f) continue;
                float progress = 1.0f - (_cometLife[i] / _cometMaxLife[i]);
                float env = MathF::Sin(progress * MathF::PI); 
                float hx = _cometX[i] * _width;
                float hy = _cometY[i] * _height;
                float tailScale = 0.16f + _smoothTreble * 0.08f;
                float tx = hx - _cometVx[i] * _width * tailScale;
                float ty = hy - _cometVy[i] * _height * tailScale;
                float mx = (hx + tx) * 0.5f;
                float my = (hy + ty) * 0.5f;

                Color c = _cometColor[i];
                byte tailA = (byte)Math::Clamp(env * 75.0f, 0.0f, 255.0f);
                byte midA = (byte)Math::Clamp(env * 180.0f, 0.0f, 255.0f);
                byte headA = (byte)Math::Clamp(env * 255.0f, 0.0f, 255.0f);

                ds.DrawLine(tx, ty, mx, my, Color::FromArgb(tailA, c.R, c.G, c.B), 1.4f, stroke);
                ds.DrawLine(mx, my, hx, hy, Color::FromArgb(midA, c.R, c.G, c.B), 2.4f, stroke);
                ds.FillCircle(hx, hy, 4.5f, Color::FromArgb(tailA, c.R, c.G, c.B));
                ds.FillCircle(hx, hy, 2.0f, Color::FromArgb(headA, 255, 255, 255));
            }
        }

void DrawPulsarAperture(CanvasDrawingSession ds, float cx, float cy)
{
            float minDim = Math::Min(_width, _height);
            float baseR = minDim * (0.11f + _beatPulse * 0.014f);
            float maxBar = minDim * 0.075f;
            auto stroke = AudioVisualizerBase::RoundCapStroke;

            byte ringA = (byte)Math::Clamp(22.0f + _smoothEnergy * 42.0f, 16.0f, 80.0f);
            ds.DrawCircle(cx, cy, baseR, Color::FromArgb(ringA, 120, 195, 255), 1.2f);

            constexpr int ticks = 32;
            float step = (MathF::PI * 2.0f) / ticks;
            float rot = _time * 0.14f;
            for (int i = 0; i < ticks; i++)
            {
                float level = _vuBands[i];
                if (level < 0.015f) continue;

                float angle = i * step + rot;
                float cos = MathF::Cos(angle);
                float sin = MathF::Sin(angle);
                float r0 = baseR + 3.0f;
                float r1 = r0 + level * maxBar;

                float hue = 0.54f + (i / (float)ticks) * 0.18f;
                Color c = HslToRgb(hue, 0.72f, 0.62f + level * 0.2f);
                byte a = (byte)Math::Clamp(55.0f + level * 165.0f, 30.0f, 220.0f);
                byte glowA = (byte)(a * 0.28f);

                float x0 = cx + cos * r0, y0 = cy + sin * r0;
                float x1 = cx + cos * r1, y1 = cy + sin * r1;
                ds.DrawLine(x0, y0, x1, y1, Color::FromArgb(glowA, c.R, c.G, c.B), 4.5f, stroke);
                ds.DrawLine(x0, y0, x1, y1, Color::FromArgb(a, c.R, c.G, c.B), 1.8f, stroke);
            }
        }

void DrawWarpStars(CanvasDrawingSession ds, float cx, float cy)
{
            float fov = Math::Min(_width, _height) * 0.95f;
            auto stroke = AudioVisualizerBase::RoundCapStroke;
            float streakBoost = 1.0f + _warpBoost * 2.4f;

            for (int i = 0; i < StarCount; i++)
            {
                float z = _starZ[i];
                if (z <= 0.02f) continue;

                float invZ = 1.0f / z;
                float sx = cx + _starX[i] * invZ * fov;
                float sy = cy + _starY[i] * invZ * fov;
                if (sx < -60.0f || sx > _width + 60.0f || sy < -60.0f || sy > _height + 60.0f) continue;

                float depth = Math::Clamp(1.18f - z, 0.0f, 1.0f);
                float alpha = depth * depth * _starBrightness[i];
                if (alpha < 0.02f) continue;

                float size = Math::Clamp(invZ * 1.15f * (1.0f + _beatPulse * 0.25f), 0.7f, 4.6f);
                Color c = _starColor[i];
                byte a = (byte)Math::Clamp(alpha * 255.0f, 0.0f, 255.0f);

                float trailZ = z + (_starPrevZ[i] - z) * (1.8f + streakBoost * 2.8f);
                if (trailZ > z + 0.001f)
                {
                    float invPrev = 1.0f / trailZ;
                    float tx = cx + _starX[i] * invPrev * fov;
                    float ty = cy + _starY[i] * invPrev * fov;
                    float dx = sx - tx, dy = sy - ty;
                    if (dx * dx + dy * dy > 2.2f)
                    {
                        byte streakA = (byte)Math::Clamp(alpha * (110.0f + _warpBoost * 85.0f), 0.0f, 210.0f);
                        ds.DrawLine(tx, ty, sx, sy, Color::FromArgb(streakA, c.R, c.G, c.B),
                            Math::Max(0.9f, size * 0.65f), stroke);
                    }
                }

                if (z < 0.36f && size > 2.1f)
                {
                    byte haloA = (byte)Math::Clamp(alpha * 55.0f, 0.0f, 90.0f);
                    ds.FillCircle(sx, sy, size * 3.0f, Color::FromArgb(haloA, c.R, c.G, c.B));

                    if (size > 2.8f)
                    {
                        float spike = size * (2.6f + _beatPulse * 1.4f);
                        byte spikeA = (byte)Math::Clamp(alpha * 130.0f, 0.0f, 180.0f);
                        Color sc = Color::FromArgb(spikeA, 235, 245, 255);
                        ds.DrawLine(sx - spike, sy, sx + spike, sy, sc, 0.9f);
                        ds.DrawLine(sx, sy - spike, sx, sy + spike, sc, 0.9f);
                    }
                }

                ds.FillCircle(sx, sy, size, Color::FromArgb(a, c.R, c.G, c.B));
                if (size > 1.7f)
                {
                    byte coreA = (byte)Math::Clamp(a * 0.95f, 0.0f, 255.0f);
                    ds.FillCircle(sx, sy, size * 0.45f, Color::FromArgb(coreA, 255, 255, 255));
                }
            }
        }

void DrawPlanets(CanvasDrawingSession ds, float cx, float cy)
{
            
            for (int i = 0; i < PlanetCount; i++) _planetOrder[i] = i;
            for (int i = 1; i < PlanetCount; i++)
            {
                int key = _planetOrder[i];
                int j = i - 1;
                while (j >= 0 && _planetZ[_planetOrder[j]] < _planetZ[key])
                {
                    _planetOrder[j + 1] = _planetOrder[j];
                    j--;
                }
                _planetOrder[j + 1] = key;
            }

            float fov = Math::Min(_width, _height) * 0.95f;
            auto stroke = AudioVisualizerBase::RoundCapStroke;

            for (int k = 0; k < PlanetCount; k++)
            {
                int i = _planetOrder[k];
                float z = _planetZ[i];
                if (z <= 0.14f) continue;

                float sx = cx + (_planetX[i] / z) * fov;
                float sy = cy + (_planetY[i] / z) * fov;
                float radius = Math::Clamp(_planetRadius[i] / z, 4.0f, Math::Min(_width, _height) * 0.22f);
                if (sx < -radius * 3.5f || sx > _width + radius * 3.5f ||
                    sy < -radius * 3.5f || sy > _height + radius * 3.5f)
                    continue;

                float depthFade = Math::Clamp((1.85f - z) / 1.4f, 0.0f, 1.0f);
                if (depthFade < 0.03f) continue;

                Color litColor = HslToRgb(_planetHue[i], 0.56f, 0.52f);
                Color midColor = HslToRgb(_planetHue[i], 0.52f, 0.32f);
                Color shadowColor = HslToRgb(_planetHue[i] + 0.04f, 0.45f, 0.10f);
                Color atmoColor = HslToRgb(_planetHue[i] - 0.04f, 0.70f, 0.65f);

                byte atmoA = (byte)Math::Clamp(depthFade * (52.0f + _smoothBass * 28.0f), 0.0f, 110.0f);
                byte bodyA = (byte)Math::Clamp(depthFade * 245.0f, 0.0f, 255.0f);

                if (_planetHasRing[i])
                {
                    DrawPlanetRing(ds, sx, sy, radius, _planetTilt[i], _planetHue[i], depthFade, false, stroke);
                }

                ds.FillCircle(sx, sy, radius * 1.24f, Color::FromArgb(atmoA, atmoColor.R, atmoColor.G, atmoColor.B));

                ds.FillCircle(sx, sy, radius, Color::FromArgb(bodyA, shadowColor.R, shadowColor.G, shadowColor.B));
                ds.FillCircle(sx - radius * 0.16f, sy - radius * 0.14f, radius * 0.84f,
                    Color::FromArgb((byte)(bodyA * 0.90f), midColor.R, midColor.G, midColor.B));
                ds.FillCircle(sx - radius * 0.28f, sy - radius * 0.25f, radius * 0.58f,
                    Color::FromArgb((byte)(bodyA * 0.78f), litColor.R, litColor.G, litColor.B));

                byte rimA = (byte)Math::Clamp(depthFade * 115.0f, 0.0f, 160.0f);
                ds.DrawCircle(sx - radius * 0.04f, sy - radius * 0.04f, radius * 0.96f,
                    Color::FromArgb(rimA, atmoColor.R, atmoColor.G, atmoColor.B), Math::Max(1.0f, radius * 0.04f));

                if (_planetHasRing[i])
                {
                    DrawPlanetRing(ds, sx, sy, radius, _planetTilt[i], _planetHue[i], depthFade, true, stroke);
                }

                if (_planetHasMoon[i] && radius > 12.0f)
                {
                    float ma = _planetMoonAngle[i];
                    float mx = sx + MathF::Cos(ma) * radius * 1.85f;
                    float my = sy + MathF::Sin(ma) * radius * 0.55f;
                    float mr = Math::Max(2.2f, radius * 0.16f);
                    ds.FillCircle(mx, my, mr, Color::FromArgb(bodyA, 155, 162, 180));
                    ds.FillCircle(mx - mr * 0.25f, my - mr * 0.2f, mr * 0.65f, Color::FromArgb(bodyA, 225, 232, 245));
                }
            }
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Random _rng = Random(42);
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{}, _smoothEnergy{};
float _beatPulse{};
float _warpBoost{};
Arr<float> _vuBands = Arr<float>(32);
Arr<float> _bgX{}, _bgY{}, _bgSize{}, _bgPhase{}, _bgTwinkleSpeed{};
Arr<Color> _bgColor{};
Arr<float> _starX{}, _starY{}, _starZ{}, _starPrevZ{}, _starSpeed{}, _starBrightness{};
Arr<Color> _starColor{};
Arr<float> _nebX{}, _nebY{}, _nebRx{}, _nebRy{}, _nebDriftX{}, _nebDriftY{}, _nebPhase{};
Arr<CanvasRadialGradientBrush> _nebBrushes{};
Arr<float> _galAngle{}, _galRadius{}, _galSize{};
Arr<Color> _galColor{};
float _galRotation{};
CanvasRadialGradientBrush _galaxyCoreBrush{};
Arr<float> _planetX{}, _planetY{}, _planetZ{}, _planetRadius{}, _planetTilt{}, _planetHue{};
Arr<bool> _planetHasRing{}, _planetHasMoon{};
Arr<float> _planetMoonAngle{};
Arr<int> _planetOrder = Arr<int>(PlanetCount);
Arr<float> _cometX{}, _cometY{}, _cometVx{}, _cometVy{}, _cometLife{}, _cometMaxLife{}, _cometCooldown{};
Arr<Color> _cometColor{};
CanvasRadialGradientBrush _spaceBgBrush{};
};
}

std::unique_ptr<IAudioVisualizer> MakeStarfield()
{
    return std::make_unique<StarfieldVisualizer>();
}
}
