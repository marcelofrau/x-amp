// Made from PlasmaVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class PlasmaVisualizer final : public IAudioVisualizer
{
public:
static constexpr float SmoothFactor = 0.25f;
static constexpr int CpuWidth = 160;
static constexpr int CpuHeight = 90;

static Arr<float> BuildVignetteLut()
{
            auto lut = Arr<float>(CpuWidth * CpuHeight);
            for (int y = 0; y < CpuHeight; y++)
            {
                float dy = (y + 0.5f) / CpuHeight - 0.5f;
                for (int x = 0; x < CpuWidth; x++)
                {
                    float dx = (x + 0.5f) / CpuWidth - 0.5f;
                    float vig = 1.0f - MathF::Sqrt(dx * dx + dy * dy) * 1.2f;
                    lut[y * CpuWidth + x] = vig > 0.0f ? vig : 0.0f;
                }
            }
            return lut;
        }

static void HslToBgra(float h, float s, float l, Arr<byte> dst, int offset)
{
            float hue = h * 6.0f;
            float c = (1.0f - MathF::Abs(2.0f * l - 1.0f)) * s;
            float x = c * (1.0f - MathF::Abs(Mod(hue, 2.0f) - 1.0f));
            float m = l - c * 0.5f;
            float r, g, b;
            if (hue < 1.0f) { r = c; g = x; b = 0.0f; }
            else if (hue < 2.0f) { r = x; g = c; b = 0.0f; }
            else if (hue < 3.0f) { r = 0.0f; g = c; b = x; }
            else if (hue < 4.0f) { r = 0.0f; g = x; b = c; }
            else if (hue < 5.0f) { r = x; g = 0.0f; b = c; }
            else { r = c; g = 0.0f; b = x; }

            dst[offset] = (byte)((b + m) * 255.0f);
            dst[offset + 1] = (byte)((g + m) * 255.0f);
            dst[offset + 2] = (byte)((r + m) * 255.0f);
            dst[offset + 3] = 255;
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float bass = 0, mid = 0, treble = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;
            _smoothBass += (bass - _smoothBass) * SmoothFactor;
            _smoothMid += (mid - _smoothMid) * SmoothFactor;
            _smoothTreble += (treble - _smoothTreble) * SmoothFactor;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.3f;
            float avg = (bass + mid + treble) / 3.0f;
            _smoothAvgEnergy += (avg - _smoothAvgEnergy) * SmoothFactor;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            DrawCpuFallback(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{
            _device = nullptr;

            _cpuBitmap.Dispose();
            _cpuBitmap = nullptr;
        }

void DrawCpuFallback(CanvasDrawingSession ds)
{
            float dpi = ds.Dpi > 0.0f ? ds.Dpi : 96.0f;
            if (_cpuBitmap == nullptr || Math::Abs(_cpuBitmapDpi - dpi) > 0.1f)
            {
                _cpuBitmap.Dispose();
                _cpuBitmap = CanvasBitmap::CreateFromBytes(
                    _device, _cpuPixels, CpuWidth, CpuHeight,
                    DirectXPixelFormat::B8G8R8A8UIntNormalized, dpi);
                _cpuBitmapDpi = dpi;
            }

            float freq1 = 3.0f + _smoothBass * 8.0f;
            float freq2 = 4.0f + _smoothMid * 6.0f;
            float freq3 = 5.0f + _smoothTreble * 10.0f;
            float t = _time;
            float sat = 0.7f + 0.3f * _smoothBeat;
            
            float baseLightness = 0.45f + 0.32f * Math::Min(1.0f, _smoothAvgEnergy);
            float hueShift = t * 0.05f;
            constexpr float InvW = 1.0f / CpuWidth;
            constexpr float InvH = 1.0f / CpuHeight;

            for (int x = 0; x < CpuWidth; x++)
                _wave1Row[x] = MathF::Sin((x + 0.5f) * InvW * freq1 + t);

            int px = 0;
            int lutIdx = 0;
            for (int y = 0; y < CpuHeight; y++)
            {
                float v = (y + 0.5f) * InvH;
                float wave2 = MathF::Cos(v * freq2 + t * 0.7f);
                float vFreq3 = v * freq3 + t * 1.3f;
                for (int x = 0; x < CpuWidth; x++)
                {
                    float u = (x + 0.5f) * InvW;
                    float wave3 = MathF::Sin(u * freq3 + vFreq3);
                    float plasma = (_wave1Row[x] + wave2 + wave3) * (1.0f / 3.0f);
                    float hue = plasma * 0.5f + hueShift;
                    hue -= MathF::Floor(hue);

                    float l = baseLightness * _vignetteLut[lutIdx++];
                    HslToBgra(hue, sat, l, _cpuPixels, px);
                    px += 4;
                }
            }

            _cpuBitmap.SetPixelBytes(_cpuPixels);
            ds.DrawImage(_cpuBitmap, Rect(0, 0, _width, _height), _cpuBitmap.Bounds,
                1.0f, CanvasImageInterpolation::Linear);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.BloomEnabled = false;
            pipeline.FeedbackOpacity = 0.35f;
            pipeline.FeedbackZoom = 1.0f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{}, _smoothAvgEnergy{};
Arr<byte> _cpuPixels = Arr<byte>(CpuWidth * CpuHeight * 4);
Arr<float> _wave1Row = Arr<float>(CpuWidth);
Arr<float> _vignetteLut = BuildVignetteLut();
CanvasBitmap _cpuBitmap{};
float _cpuBitmapDpi{};
Arr<float> _bandLevels = Arr<float>(AudioData::BandCount);
};
}

std::unique_ptr<IAudioVisualizer> MakePlasma()
{
    return std::make_unique<PlasmaVisualizer>();
}
}
