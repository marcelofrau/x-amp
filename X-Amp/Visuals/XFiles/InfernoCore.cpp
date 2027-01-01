// Made from InfernoCoreVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class InfernoCoreVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int PlasmaGrid = 8;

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

inline static Grid<float> _corners = Grid<float>{
            {-1,-1,-1}, {1,-1,-1}, {1,1,-1}, {-1,1,-1},
            {-1,-1,1}, {1,-1,1}, {1,1,1}, {-1,1,1}
        };
inline static Grid<int> _edges = Grid<int>{
            {0,1},{1,2},{2,3},{3,0},
            {4,5},{5,6},{6,7},{7,4},
            {0,4},{1,5},{2,6},{3,7}
        };

void Initialize(CanvasDevice device) override
{ _device = device; InitPlasmaNoise(); }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float dt = (float)elapsed.TotalSeconds;

            float bass = 0, mid = 0, treble = 0, avg = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;
            for (int i = 0; i < AudioData::BandCount; i++) avg += data.BandLevels[i]; avg /= AudioData::BandCount;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            _smoothAvg += (avg - _smoothAvg) * AudioSmooth;

            float rotSpeed = 0.4f + _smoothMid * 1.5f;
            _cubeAngleX += rotSpeed * dt * (1.0f + _smoothBeat * 0.5f);
            _cubeAngleY += rotSpeed * 0.7f * dt * (1.0f + _smoothBeat * 0.3f);
            _cubeAngleZ += rotSpeed * 0.3f * dt;

            if (data.Beat > 0.7f) _flashIntensity = 1.0f;
            _flashIntensity *= 0.88f;
            _waveform = data.Waveform;
            _waveformCount = data.WaveformCount;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 3, 1, 1));

            DrawPlasmaBackground(ds);
            DrawCube(ds);
            DrawBeatFlash(ds);
            DrawRadialEnergy(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void InitPlasmaNoise()
{
            _plasmaNoise = Grid<float>(PlasmaGrid, PlasmaGrid, PlasmaGrid);
            auto rng = Random(42);
            for (int x = 0; x < PlasmaGrid; x++)
                for (int y = 0; y < PlasmaGrid; y++)
                    for (int z = 0; z < PlasmaGrid; z++)
                        _plasmaNoise(x, y, z) = (float)rng.NextDouble();
        }

void DrawPlasmaBackground(CanvasDrawingSession ds)
{
            int cols = (int)Math::Ceiling(_width / 10.0f);
            int rows = (int)Math::Ceiling(_height / 10.0f);
            float invW = 1.0f / _width, invH = 1.0f / _height;
            float plasmaSpeed = 0.3f + _smoothBass * 0.5f;
            float trebleMod = _smoothTreble * 0.15f;

            for (int gy = 0; gy < rows; gy++)
            {
                float v = gy * 10.0f * invH;
                for (int gx = 0; gx < cols; gx++)
                {
                    float u = gx * 10.0f * invW;
                    float wave1 = (float)Math::Sin(u * 4.0f + _time * plasmaSpeed);
                    float wave2 = (float)Math::Cos(v * 3.0f + _time * plasmaSpeed * 0.7f);
                    float wave3 = (float)Math::Sin((u + v) * 2.5f + _time * plasmaSpeed * 1.3f);
                    float plasma = (wave1 + wave2 + wave3) / 3.0f;

                    float hue = plasma * 0.3f + trebleMod + _time * 0.04f;
                    hue -= (float)Math::Floor(hue);
                    float fireHue = hue * 0.15f;
                    float sat = 0.8f + plasma * 0.2f;
                    float brightness = (0.04f + plasma * 0.05f + _smoothBass * 0.03f);

                    float dx = u - 0.5f, dy = v - 0.5f;
                    float vignette = 1.0f - (float)Math::Sqrt(dx * dx + dy * dy) * 0.8f;
                    if (vignette < 0.0f) vignette = 0.0f;

                    brightness *= vignette;
                    ds.FillRectangle(gx * 10.0f, gy * 10.0f, 10.0f, 10.0f, HslToRgb(fireHue, sat, brightness));
                }
            }
        }

void DrawCube(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float baseSize = Math::Min(_width, _height) * 0.14f;
            float scale = 1.0f + _smoothBass * 0.9f + _flashIntensity * 0.5f;
            float size = baseSize * scale;

            float cosX = (float)Math::Cos(_cubeAngleX), sinX = (float)Math::Sin(_cubeAngleX);
            float cosY = (float)Math::Cos(_cubeAngleY), sinY = (float)Math::Sin(_cubeAngleY);
            float cosZ = (float)Math::Cos(_cubeAngleZ), sinZ = (float)Math::Sin(_cubeAngleZ);

            Grid<float> verts = _verts;
            Grid<float> projected = _projected;
            Arr<float> depth = _depth;
            float half = size * 0.5f;

            for (int i = 0; i < 8; i++)
            {
                float x = _corners(i, 0) * half;
                float y = _corners(i, 1) * half;
                float z = _corners(i, 2) * half;

                float y1 = y * cosX - z * sinX;
                float z1 = y * sinX + z * cosX;
                float x2 = x * cosY + z1 * sinY;
                float z2 = -x * sinY + z1 * cosY;
                float x3 = x2 * cosZ - y1 * sinZ;
                float y3 = x2 * sinZ + y1 * cosZ;

                float fov = 300.0f / (300.0f + z2);
                projected(i, 0) = cx + x3 * fov;
                projected(i, 1) = cy + y3 * fov;
                depth[i] = z2;
            }
            float cubeHue = Mod((_time * 0.05f), 1.0f);
            Color edgeColor = HslToRgb(cubeHue, 0.9f, 0.5f + _smoothBeat * 0.3f);

            for (int e = 0; e < 12; e++)
            {
                int a = _edges(e, 0), b = _edges(e, 1);
                float avgDepth = (depth[a] + depth[b]) * 0.5f;
                float depthFade = Math::Max(0.15f, 1.0f - avgDepth * 0.003f);

                byte er = (byte)Math::Min(255, (int)(edgeColor.R * depthFade));
                byte eg = (byte)Math::Min(255, (int)(edgeColor.G * depthFade));
                byte eb = (byte)Math::Min(255, (int)(edgeColor.B * depthFade));

                float ax = projected(a, 0), ay = projected(a, 1);
                float bx = projected(b, 0), by = projected(b, 1);
                float edgeLen = (float)Math::Sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
                float edgeAngle = (float)Math::Atan2(by - ay, bx - ax);
                float perpX = -(float)Math::Sin(edgeAngle);
                float perpY = (float)Math::Cos(edgeAngle);
                float waveAmp = Math::Min(edgeLen * 0.15f, 12.0f) * (1.0f + _smoothBass * 0.5f);

                int segCount = 12;
                float prevPx = ax, prevPy = ay;
                for (int s = 1; s <= segCount; s++)
                {
                    float t = (float)s / segCount;
                    float baseX = ax + (bx - ax) * t;
                    float baseY = ay + (by - ay) * t;
                    int wIdx = Mod((int)(t * _waveformCount), Math::Max(1, _waveformCount));
                    float sample = _waveform != nullptr && _waveformCount > 0 ? _waveform[wIdx] : 0.0f;
                    float waveOffset = sample * waveAmp;
                    float px = baseX + perpX * waveOffset;
                    float py = baseY + perpY * waveOffset;
                    ds.DrawLine(prevPx, prevPy, px, py, Color::FromArgb(255, er, eg, eb), 2.0f + _smoothBeat * 1.5f);
                    prevPx = px; prevPy = py;
                }

                float glowA = 20 + (int)(_smoothBeat * 20);
                ds.DrawLine(ax, ay, bx, by, Color::FromArgb((byte)glowA, er, eg, eb), 6.0f);
            }

            for (int i = 0; i < 8; i++)
            {
                ds.FillCircle(projected(i, 0), projected(i, 1), 2.5f + _smoothBeat * 1.5f,
                    Color::FromArgb(200, 255, 200, 100));
            }
        }

void DrawBeatFlash(CanvasDrawingSession ds)
{
            if (_flashIntensity < 0.05f) return;
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float flashR = Math::Max(_width, _height) * 0.6f * _flashIntensity;
            byte a = (byte)Math::Min(255, (int)(60 * _flashIntensity));
            Color flashColor = Color::FromArgb(a, 255, 180, 60);
            ds.FillEllipse(cx, cy, flashR, flashR, flashColor);
        }

void DrawRadialEnergy(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float maxR = Math::Min(_width, _height) * 0.45f;
            int lineCount = 16;
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

            for (int i = 0; i < lineCount; i++)
            {
                float angle = (float)i / lineCount * 2.0f * (float)Math::PI + _time * 0.1f;
                float intensity = _smoothBeat * 0.6f + _flashIntensity * 0.4f;
                if (intensity < 0.05f) continue;

                float innerR = Math::Min(_width, _height) * 0.1f * (1.0f + _smoothBass * 0.3f);
                float outerR = innerR + maxR * 0.3f * intensity;
                float hue = (float)i / lineCount;
                Color c = HslToRgb(hue, 0.7f, 0.5f);
                byte a = (byte)Math::Min(255, (int)(intensity * 80));

                ds.DrawLine(
                    cx + (float)Math::Cos(angle) * innerR, cy + (float)Math::Sin(angle) * innerR,
                    cx + (float)Math::Cos(angle) * outerR, cy + (float)Math::Sin(angle) * outerR,
                    Color::FromArgb(a, c.R, c.G, c.B), 1.5f, strokeStyle);
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{}, _smoothAvg{};
float _cubeAngleX{}, _cubeAngleY{}, _cubeAngleZ{};
float _flashIntensity{};
Arr<float> _waveform{};
int _waveformCount{};
Grid<float> _plasmaNoise{};
Grid<float> _verts = Grid<float>(8, 3);
Grid<float> _projected = Grid<float>(8, 2);
Arr<float> _depth = Arr<float>(8);
};
}

std::unique_ptr<IAudioVisualizer> MakeInfernoCore()
{
    return std::make_unique<InfernoCoreVisualizer>();
}
}
