// Made from RipplePulseVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class RipplePulseVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.3f;
static constexpr int MaxRipples = 12;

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
{ _device = device; InitRipples(); }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float bass = 0, mid = 0, treble = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;
            _waveform = data.Waveform;
            _waveformCount = data.WaveformCount;

            float maxR = Math::Max(_width, _height) * 0.7f;
            float speed = 150.0f + _smoothBass * 200.0f;

            for (int i = 0; i < MaxRipples; i++)
            {
                if (_rippleAlpha[i] <= 0) continue;
                _rippleRadius[i] += speed * (float)elapsed.TotalSeconds;
                _rippleAlpha[i] -= 0.25f * (float)elapsed.TotalSeconds;
                if (_rippleAlpha[i] < 0) _rippleAlpha[i] = 0;
            }

            _rippleCooldown -= (float)elapsed.TotalSeconds;
            if (data.Beat > 0.6f && _rippleCooldown <= 0)
            {
                SpawnRipple();
                _rippleCooldown = 0.08f;
            }

            if (_rippleCooldown <= 0 && _smoothBass > 0.4f)
            {
                SpawnRipple();
                _rippleCooldown = 0.15f;
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 2, 2, 5));

            float cx = _width * 0.5f, cy = _height * 0.5f;

            DrawRipples(ds, cx, cy);
            DrawCenterOrb(ds, cx, cy);
            DrawRadialGlows(ds, cx, cy);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void InitRipples()
{
            _rippleRadius = Arr<float>(MaxRipples);
            _rippleAlpha = Arr<float>(MaxRipples);
            _rippleHue = Arr<float>(MaxRipples);
        }

void SpawnRipple()
{
            _rippleRadius[_nextRipple] = 5.0f;
            _rippleAlpha[_nextRipple] = 0.9f;
            _rippleHue[_nextRipple] = Mod((_time * 0.1f + _nextRipple * 0.08f), 1.0f);
            _nextRipple = Mod((_nextRipple + 1), MaxRipples);
        }

void DrawRipples(CanvasDrawingSession ds, float cx, float cy)
{
            for (int i = 0; i < MaxRipples; i++)
            {
                float alpha = _rippleAlpha[i];
                if (alpha <= 0) continue;
                float r = _rippleRadius[i];
                float hue = _rippleHue[i];

                Color c = HslToRgb(hue, 0.85f, 0.5f + alpha * 0.3f);
                byte a = (byte)(alpha * 180);

                int segCount = 90;
                float twoPi = (float)(Math::PI * 2.0);
                float waveAmp = Math::Min(r * 0.15f, 30.0f) * alpha;
                auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

                float prevAngle = 0.0f;
                float prevWave = _waveform != nullptr && _waveformCount > 0 ? _waveform[0] : 0.0f;
                float prevX = cx + (float)Math::Cos(prevAngle) * (r + prevWave * waveAmp);
                float prevY = cy + (float)Math::Sin(prevAngle) * (r + prevWave * waveAmp);

                for (int s = 1; s <= segCount; s++)
                {
                    float angle = (float)s / segCount * twoPi;
                    int idx = Mod((int)((float)s / segCount * _waveformCount), Math::Max(1, _waveformCount));
                    float sample = _waveform != nullptr && _waveformCount > 0 ? _waveform[idx] : 0.0f;
                    float drawR = r + sample * waveAmp;
                    float x = cx + (float)Math::Cos(angle) * drawR;
                    float y = cy + (float)Math::Sin(angle) * drawR;
                    ds.DrawLine(prevX, prevY, x, y, Color::FromArgb(a, c.R, c.G, c.B), 2.0f + alpha * 2.0f, strokeStyle);
                    prevX = x; prevY = y;
                }

                Color gc = HslToRgb(hue, 0.8f, 0.4f);
                byte ga = (byte)(alpha * 15);
                float glowR = r * 1.1f;
                ds.DrawEllipse(cx, cy, glowR, glowR, Color::FromArgb(ga, gc.R, gc.G, gc.B), 8.0f);
            }
        }

void DrawCenterOrb(CanvasDrawingSession ds, float cx, float cy)
{
            float r = 8.0f + _smoothBass * 15.0f + _smoothBeat * 10.0f;
            float hue = Mod((_time * 0.08f), 1.0f);
            Color c = HslToRgb(hue, 1.0f, 0.75f + _smoothBeat * 0.25f);

            ds.FillEllipse(cx, cy, r * 5.0f, r * 5.0f,
                Color::FromArgb(10, c.R, c.G, c.B));
            ds.FillEllipse(cx, cy, r * 3.0f, r * 3.0f,
                Color::FromArgb(15, c.R, c.G, c.B));
            ds.FillEllipse(cx, cy, r * 1.5f, r * 1.5f,
                Color::FromArgb(40, c.R, c.G, c.B));
            ds.FillEllipse(cx, cy, r, r, c);
            ds.FillEllipse(cx, cy, r * 0.3f, r * 0.3f, Colors::White);

            float flareLen = r * 5.0f * (1.0f + _smoothBeat * 0.5f);
            byte flareAlpha = (byte)Math::Min(255, (int)(50 + _smoothBeat * 70));
            auto fStyle = AudioVisualizerBase::RoundCapStroke;
            Color fColor = Color::FromArgb(flareAlpha, c.R, c.G, c.B);
            ds.DrawLine(cx - flareLen, cy, cx + flareLen, cy, fColor, 1.5f, fStyle);
            ds.DrawLine(cx, cy - flareLen, cx, cy + flareLen, fColor, 1.5f, fStyle);
            float d = flareLen * 0.6f;
            byte da2 = (byte)(flareAlpha / 2);
            ds.DrawLine(cx - d, cy - d, cx + d, cy + d, Color::FromArgb(da2, c.R, c.G, c.B), 1.0f, fStyle);
            ds.DrawLine(cx + d, cy - d, cx - d, cy + d, Color::FromArgb(da2, c.R, c.G, c.B), 1.0f, fStyle);
        }

void DrawRadialGlows(CanvasDrawingSession ds, float cx, float cy)
{
            float maxR = Math::Min(_width, _height) * 0.45f;
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;
            int lineCount = 16;
            for (int i = 0; i < lineCount; i++)
            {
                float angle = (float)i / lineCount * 2.0f * (float)Math::PI;
                int bandIdx = Mod((int)((float)i / lineCount * AudioData::BandCount), AudioData::BandCount);
                float level = _smoothBeat * 0.5f;
                if (level < 0.05f) continue;
                float innerR = 20.0f + _smoothBass * 30.0f;
                float outerR = innerR + maxR * 0.3f * level;
                Color c = HslToRgb((float)i / lineCount, 0.7f, 0.5f);
                byte a = (byte)(level * 100);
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
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
Arr<float> _waveform{};
int _waveformCount{};
Arr<float> _rippleRadius{}, _rippleAlpha{}, _rippleHue{};
int _nextRipple{};
float _rippleCooldown{};
};
}

std::unique_ptr<IAudioVisualizer> MakeRipplePulse()
{
    return std::make_unique<RipplePulseVisualizer>();
}
}
