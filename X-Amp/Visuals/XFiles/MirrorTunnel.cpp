// Made from MirrorTunnelVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class MirrorTunnelVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int RingCount = 20;
static constexpr float TunnelSpeed = 0.3f;
static constexpr float WallThickness = 2.5f;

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
            float bass = 0, mid = 0, treble = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;
            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            for (int i = 0; i < AudioData::BandCount; i++)
                _smoothBands[i] += (data.BandLevels[i] - _smoothBands[i]) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.35f;
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;
            ds.Clear(Color::FromArgb(255, 2, 2, 5));
            DrawTunnel(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawTunnel(CanvasDrawingSession ds)
{
            float cx = _width * 0.5f, cy = _height * 0.5f;
            float scroll = _time * TunnelSpeed;
            float warp = 1.0f + _smoothBeat * 0.15f;
            auto strokeStyle = AudioVisualizerBase::SquareCapStroke;

            for (int ring = RingCount; ring >= 1; ring--)
            {
                float depthNorm = (float)ring / RingCount;
                float depth = depthNorm + (Mod(scroll, (1.0f / RingCount)));
                if (depth <= 0.001f || depth > 1.5f) continue;
                float scale = Math::Min(1.0f / (depth * 4.0f + 0.1f), 2.0f);
                int bandIdx = Mod(ring, AudioData::BandCount);
                float bandLevel = _smoothBands[bandIdx];
                float halfW = cx * scale * warp, halfH = cy * scale * warp;
                float fog = 1.0f - depthNorm * 0.7f;
                float thickness = WallThickness + bandLevel * 4.0f;

                float x1 = cx - halfW, y1 = cy - halfH, x2 = cx + halfW, y2 = cy + halfH;

                int topBand = bandIdx;
                ds.DrawLine(x1, y1, x2, y1, HslToRgb(Mod(((float)topBand / AudioData::BandCount + _time * 0.03f), 1.0f), 0.7f + _smoothBands[topBand] * 0.3f, (0.2f + _smoothBands[topBand] * 0.5f) * fog), thickness, strokeStyle);

                int rightBand = Mod((bandIdx + 7), AudioData::BandCount);
                ds.DrawLine(x2, y1, x2, y2, HslToRgb(Mod(((float)rightBand / AudioData::BandCount + _time * 0.03f), 1.0f), 0.7f + _smoothBands[rightBand] * 0.3f, (0.2f + _smoothBands[rightBand] * 0.5f) * fog), thickness, strokeStyle);

                int bottomBand = Mod((bandIdx + 13), AudioData::BandCount);
                ds.DrawLine(x2, y2, x1, y2, HslToRgb(Mod(((float)bottomBand / AudioData::BandCount + _time * 0.03f), 1.0f), 0.7f + _smoothBands[bottomBand] * 0.3f, (0.2f + _smoothBands[bottomBand] * 0.5f) * fog), thickness, strokeStyle);

                int leftBand = Mod((bandIdx + 20), AudioData::BandCount);
                ds.DrawLine(x1, y2, x1, y1, HslToRgb(Mod(((float)leftBand / AudioData::BandCount + _time * 0.03f), 1.0f), 0.7f + _smoothBands[leftBand] * 0.3f, (0.2f + _smoothBands[leftBand] * 0.5f) * fog), thickness, strokeStyle);

                if (bandLevel > 0.3f && depthNorm < 0.6f)
                {
                    float dotSize = 1.5f + bandLevel * 2.0f;
                    float dotAlpha = fog * bandLevel;
                    byte da = (byte)Math::Min(255, (int)(255 * dotAlpha));
                    auto dotColor = HslToRgb(Mod(((float)bandIdx / AudioData::BandCount + _time * 0.03f), 1.0f), 1.0f, 0.7f);
                    auto c = Color::FromArgb(da, dotColor.R, dotColor.G, dotColor.B);
                    ds.FillCircle(x1, y1, dotSize, c);
                    ds.FillCircle(x2, y1, dotSize, c);
                    ds.FillCircle(x2, y2, dotSize, c);
                    ds.FillCircle(x1, y2, dotSize, c);
                }
            }

            float centerSize = 4.0f + _smoothBeat * 6.0f;
            float centerHue = Mod((_time * 0.15f), 1.0f);
            ds.FillEllipse(cx, cy, centerSize, centerSize, HslToRgb(centerHue, 1.0f, 0.8f + _smoothBeat * 0.2f));
            ds.FillEllipse(cx, cy, centerSize * 0.3f, centerSize * 0.3f, Colors::White);

            constexpr int BarCount = 14;
            float minDim = Math::Min(_width, _height);
            for (int ring = RingCount; ring >= 1; ring--)
            {
                float ringDepthNorm = (float)ring / RingCount;
                float ringDepth = ringDepthNorm + (Mod(scroll, (1.0f / RingCount)));
                if (ringDepth <= 0.001f || ringDepth > 1.5f) continue;
                float ringScale = Math::Min(1.0f / (ringDepth * 4.0f + 0.1f), 2.0f);
                int ringBandIdx = Mod(ring, AudioData::BandCount);
                float ringBandLevel = _smoothBands[ringBandIdx];
                float ringHalfW = cx * ringScale * warp, ringHalfH = cy * ringScale * warp;
                float ringFog = 1.0f - ringDepthNorm * 0.7f;

                float rx1 = cx - ringHalfW, rx2 = cx + ringHalfW, ry2 = cy + ringHalfH;
                float bottomWidth = rx2 - rx1;
                float barWidth = bottomWidth / BarCount;
                float maxBarHeight = minDim * 0.26f;

                for (int b = 0; b < BarCount; b++)
                {
                    int barBand = Mod((ringBandIdx + b * 2), AudioData::BandCount);
                    float barLevel = _smoothBands[barBand];
                    float barH = barLevel * maxBarHeight * ringFog;
                    if (barH < 0.5f) continue;

                    float barX = rx1 + b * barWidth + barWidth * 0.15f;
                    float barW = barWidth * 0.7f;
                    float barY = ry2 - barH;

                    float hue = Mod(((float)barBand / AudioData::BandCount + _time * 0.03f), 1.0f);
                    Color barColor = HslToRgb(hue, 0.7f + barLevel * 0.3f, (0.3f + barLevel * 0.4f) * ringFog);

                    byte glowAlpha = (byte)Math::Min(255, (int)(30 * ringFog));
                    auto glowColor = Color::FromArgb(glowAlpha, barColor.R, barColor.G, barColor.B);
                    ds.FillRectangle(barX - barW, barY, barW * 3.0f, barH, glowColor);

                    byte barAlpha = (byte)Math::Min(255, (int)(ringFog * 200));
                    auto sharpColor = Color::FromArgb(barAlpha, barColor.R, barColor.G, barColor.B);
                    ds.FillRectangle(barX, barY, barW, barH, sharpColor);
                }
            }
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.BloomAmount = 0.001f;
            pipeline.BloomBlur = 0.08f;
            pipeline.BloomThreshold = 0.07f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(AudioData::BandCount);
float _smoothBeat{}, _smoothBass{}, _smoothMid{}, _smoothTreble{};
};
}

std::unique_ptr<IAudioVisualizer> MakeMirrorTunnel()
{
    return std::make_unique<MirrorTunnelVisualizer>();
}
}
