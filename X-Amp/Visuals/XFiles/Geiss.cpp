// Made from GeissVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class GeissVisualizer final : public IAudioVisualizer
{
public:
static constexpr int Rings = 12;
static constexpr int Angles = 80;
static constexpr float MaxZ = 8.0f;
static constexpr float FocalLen = 2.5f;
static constexpr float NearPlane = 0.5f;
static constexpr float BaseRadius = 1.8f;
static constexpr float RingStep = 1.2f;
static constexpr float ScrollSpeed = 0.025f;
static constexpr int GridSize = Rings * Angles;
static constexpr float AudioSmooth = 0.15f;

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
            _zScroll += ScrollSpeed;
            if (_zScroll > MaxZ) _zScroll -= MaxZ;

            _circWaveform = data.Waveform;
            _circWaveformCount = data.WaveformCount;

            float bass = 0.0f, treble = 0.0f;
            int halfBands = Math::Min(6, data.BandLevels.Length);
            for (int i = 0; i < halfBands; i++) bass += data.BandLevels[i];
            bass /= halfBands;
            int trebleBands = Math::Max(1, data.BandLevels.Length - halfBands);
            for (int i = halfBands; i < data.BandLevels.Length; i++) treble += data.BandLevels[i];
            treble /= trebleBands;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.3f;
            for (int i = 0; i < Math::Min(AudioData::BandCount, data.BandLevels.Length); i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float scale = Math::Min(_width, _height) * 0.22f;

            float bassPull = 1.0f + _smoothBass * 0.6f;
            float trebleShimmer = _smoothTreble * 0.5f;

            float hueOffset = Mod((_time * 0.06f), 1.0f);

            int idx = 0;
            for (int ring = 0; ring < Rings; ring++)
            {
                float rawZ = (ring / (float)Rings) * MaxZ;
                float z = Mod((rawZ + _zScroll), MaxZ);
                float zNorm = z / MaxZ;
                float invZ = 1.0f - zNorm;
                float persp = FocalLen / (z + NearPlane);
                float ringR = (BaseRadius + ring * RingStep * 0.12f) * bassPull * persp * scale;

                for (int a = 0; a < Angles; a++)
                {
                    float angle = (a / (float)Angles) * MathF::PI * 2.0f;
                    int bandIdx = Mod((int)((float)a / Angles * AudioData::BandCount), AudioData::BandCount);
                    float audioDeform = _smoothBands[bandIdx] * 0.35f;

                    float mountain = MathF::Sin(angle * 4.0f + z * 5.0f + _time * 0.5f) * 0.15f
                        + MathF::Cos(angle * 7.0f - z * 3.0f) * 0.10f
                        + MathF::Sin(angle * 12.0f + z * 8.0f + _time) * 0.06f;

                    float r = ringR * (1.0f + mountain + audioDeform + trebleShimmer * 0.1f);
                    float hue = Mod((hueOffset + zNorm * 0.3f + angle * 0.08f), 1.0f);
                    float lightness = 0.3f + 0.5f * invZ + 0.15f * _smoothBeat;
                    byte alpha = (byte)(180 * invZ + 40);

                    Color c = HslToRgb(hue, 0.85f, lightness);

                    _gx[idx] = cx + r * MathF::Cos(angle);
                    _gy[idx] = cy + r * MathF::Sin(angle);
                    _ga[idx] = alpha;
                    _gr[idx] = c.R;
                    _gg[idx] = c.G;
                    _gb[idx] = c.B;
                    idx++;
                }
            }

            int thickness = (int)(1.5f + _smoothBass * 2.0f);
            for (int ring = 0; ring < Rings; ring++)
            {
                for (int a = 0; a < Angles; a++)
                {
                    int cur = ring * Angles + a;
                    int next = ring * Angles + Mod((a + 1), Angles);

                    byte avgA = (byte)((_ga[cur] + _ga[next]) / 2);
                    Color lineColor = Color::FromArgb(avgA, (byte)((_gr[cur] + _gr[next]) / 2),
                        (byte)((_gg[cur] + _gg[next]) / 2), (byte)((_gb[cur] + _gb[next]) / 2));
                    ds.DrawLine(_gx[cur], _gy[cur], _gx[next], _gy[next], lineColor, thickness);

                    if (ring > 0)
                    {
                        int prevCur = (ring - 1) * Angles + a;
                        Color vertColor = Color::FromArgb(_ga[cur], _gr[cur], _gg[cur], _gb[cur]);
                        ds.DrawLine(_gx[cur], _gy[cur], _gx[prevCur], _gy[prevCur], vertColor, thickness);
                    }
                }
            }

            if (_smoothTreble > 0.15f)
            {
                int sparkCount = (int)(_smoothTreble * 30);
                for (int i = 0; i < sparkCount; i++)
                {
                    float t = (float)i / Math::Max(1, sparkCount);
                    float sparkZ = t * MaxZ;
                    float perspS = FocalLen / (sparkZ + NearPlane);
                    float sparkR = 0.05f * perspS * scale;
                    float sparkAngle = Mod((_time * 3.0f + i * 2.1f + sparkZ), (MathF::PI * 2.0f));
                    float bandS = _smoothBands[Mod(i, AudioData::BandCount)];
                    float dist = (BaseRadius * 1.2f + bandS * 0.3f) * perspS * scale;
                    float sx = cx + dist * MathF::Cos(sparkAngle);
                    float sy = cy + dist * MathF::Sin(sparkAngle);
                    float invZS = 1.0f - sparkZ / MaxZ;
                    Color sparkColor = HslToRgb(Mod((hueOffset + t * 0.5f), 1.0f), 1.0f, 0.7f + 0.3f * _smoothBeat);
                    ds.FillCircle(sx, sy, sparkR + _smoothTreble * 1.5f, sparkColor);
                }
            }

            DrawCenterWaveform(ds, cx, cy, scale);
        }

void DrawCenterWaveform(CanvasDrawingSession ds, float cx, float cy, float scale)
{
            if (_circWaveform == nullptr || _circWaveformCount <= 1) return;

            float r = scale * 0.20f;
            float waveAmp = r * 0.35f;
            int steps = Math::Min(_circWaveformCount, 60);
            int step = Math::Max(1, _circWaveformCount / steps);
            auto strokeStyle = AudioVisualizerBase::RoundCapStroke;

            for (int s = 1; s >= 0; s--)
            {
                float opacity = s == 0 ? 1.0f : 0.3f;
                float thick = s == 0 ? 1.5f : 4.0f;
                byte baseA = (byte)(200 * opacity);

                float prevX = 0, prevY = 0;
                bool first = true;

                for (int i = 0; i <= _circWaveformCount; i += step)
                {
                    int idx = Math::Min(i, _circWaveformCount - 1);
                    float t = (float)idx / _circWaveformCount;
                    float angle = t * MathF::PI * 2.0f - MathF::PI * 0.5f + _time * 0.1f;
                    float val = _circWaveform[idx] * waveAmp;
                    float x = cx + (r + val) * MathF::Cos(angle);
                    float y = cy + (r + val) * MathF::Sin(angle);

                    if (!first)
                    {
                        byte a = (byte)(baseA * (0.6f + 0.4f * Math::Abs(_circWaveform[idx])));
                        ds.DrawLine(prevX, prevY, x, y,
                            Color::FromArgb(a, 200, 220, 255), thick, strokeStyle);
                    }
                    else first = false;
                    prevX = x; prevY = y;
                }
            }

            ds.FillCircle(cx, cy, 2.0f, Color::FromArgb(200, 255, 255, 255));
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.88f;
            pipeline.FeedbackZoom = 1.018f;
            pipeline.FeedbackDecay = 0.018f;
            pipeline.BloomAmount = 0.4f;
            pipeline.BloomBlur = 3.0f;
            pipeline.BloomThreshold = 0.1f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _zScroll{};
Arr<float> _circWaveform{};
int _circWaveformCount{};
Arr<float> _gx = Arr<float>(GridSize);
Arr<float> _gy = Arr<float>(GridSize);
Arr<byte> _ga = Arr<byte>(GridSize);
Arr<byte> _gr = Arr<byte>(GridSize);
Arr<byte> _gg = Arr<byte>(GridSize);
Arr<byte> _gb = Arr<byte>(GridSize);
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBass{}, _smoothBeat{}, _smoothTreble{};
};
}

std::unique_ptr<IAudioVisualizer> MakeGeiss()
{
    return std::make_unique<GeissVisualizer>();
}
}
