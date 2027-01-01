// Made from AnalogVUMeterVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class AnalogVUMeterVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.35f;
static constexpr float SpringK = 220.0f;
static constexpr float Damping = 12.0f;
static constexpr float InputGain = 0.85f;

static void SimulateNeedle(float& pos, float& vel, float target, float dt)
{
            float force = SpringK * (target - pos) - Damping * vel;
            vel += force * dt;
            pos += vel * dt;

            if (pos < -0.05f) { pos = -0.05f; vel = Math::Max(0, vel * -0.2f); }
            if (pos > 1.08f) { pos = 1.08f; vel = Math::Min(0, vel * -0.2f); }
        }

void Initialize(CanvasDevice device) override
{
            _device = device;

            _labelFormat = [&] { auto _o = CanvasTextFormat{}; _o.FontSize = 16.0f; _o.HorizontalAlignment = CanvasHorizontalAlignment::Center; _o.VerticalAlignment = CanvasVerticalAlignment::Center; _o.FontWeight = FontWeights::Bold; return _o; }();

            _roundCapStroke = [&] { auto _o = CanvasStrokeStyle{}; _o.StartCap = CanvasCapStyle::Round; _o.EndCap = CanvasCapStyle::Round; return _o; }();
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;
            float dt = Math::Min((float)elapsed.TotalSeconds, 0.05f);

            float bass = 0, mid = 0, treble = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;
            for (int i = 20; i < 26; i++) treble += data.BandLevels[i]; treble /= 6.0f;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothTreble += (treble - _smoothTreble) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;

            SimulateNeedle(_needleBass, _velBass, Math::Min(1.1f, _smoothBass * InputGain), dt);
            SimulateNeedle(_needleMid, _velMid, Math::Min(1.1f, _smoothMid * InputGain), dt);
            SimulateNeedle(_needleTreble, _velTreble, Math::Min(1.1f, _smoothTreble * InputGain), dt);
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            ds.Clear(Color::FromArgb(255, 14, 11, 9));

            float meterW = _width * 0.29f;
            float meterH = meterW * 0.72f;
            float spacing = _width * 0.025f;
            float totalW = meterW * 3 + spacing * 2;
            float startX = (_width - totalW) * 0.5f;
            float meterY = (_height - meterH) * 0.48f;

            _labelFormat.FontSize = meterW * 0.075f;

            DrawOneMeter(ds, startX, meterY, meterW, meterH, _needleBass, "LOW / BASS");
            DrawOneMeter(ds, startX + meterW + spacing, meterY, meterW, meterH, _needleMid, "MID");
            DrawOneMeter(ds, startX + (meterW + spacing) * 2, meterY, meterW, meterH, _needleTreble, "HIGH / TREBLE");

            DrawIncandescentGlow(ds);
        }

void DrawOneMeter(CanvasDrawingSession ds, float x, float y, float w, float h, float needlePos, string label)
{
            float cornerR = w * 0.04f;

            ds.FillRoundedRectangle(x, y, w, h, cornerR, cornerR, Color::FromArgb(255, 28, 24, 20));
            ds.DrawRoundedRectangle(x, y, w, h, cornerR, cornerR, Color::FromArgb(255, 55, 48, 40), 2.0f);

            float inset = w * 0.05f;
            float faceX = x + inset, faceY = y + inset;
            float faceW = w - inset * 2, faceH = h - inset * 2;

            Color faceColor = Color::FromArgb(255, 245, 228, 170);
            ds.FillRoundedRectangle(faceX, faceY, faceW, faceH, cornerR, cornerR, faceColor);

            float pivotX = x + w * 0.5f;
            float pivotY = y + h * 0.78f;
            float needleLen = h * 0.62f;

            float minAngle = -126.0f;
            float maxAngle = -54.0f;
            float currentAngle = minAngle + Math::Clamp(needlePos, 0.0f, 1.1f) * (maxAngle - minAngle);
            float rad = currentAngle * MathF::PI / 180.0f;

            float tipX = pivotX + MathF::Cos(rad) * needleLen;
            float tipY = pivotY + MathF::Sin(rad) * needleLen;

            DrawScaleArc(ds, pivotX, pivotY, needleLen * 0.82f);

            if (needlePos > 0.85f)
            {
                float factor = (needlePos - 0.85f) / 0.25f;
                byte alpha = (byte)Math::Clamp((int)(factor * 35 * (0.6f + _smoothBeat * 0.4f)), 0, 255);
                ds.FillRoundedRectangle(faceX, faceY, faceW, faceH, cornerR, cornerR, Color::FromArgb(alpha, 255, 30, 10));
            }

            Color needleBase = Color::FromArgb(255, 25, 25, 25);
            ds.DrawLine(pivotX, pivotY, tipX, tipY, needleBase, 3.0f, _roundCapStroke);

            float redStartT = 0.6f;
            float redStartX = pivotX + (tipX - pivotX) * redStartT;
            float redStartY = pivotY + (tipY - pivotY) * redStartT;
            ds.DrawLine(redStartX, redStartY, tipX, tipY, Color::FromArgb(255, 220, 30, 15), 2.0f, _roundCapStroke);

            float pivotR = w * 0.045f;
            ds.FillCircle(pivotX, y + h * 0.78f, pivotR, Color::FromArgb(255, 35, 32, 30));
            ds.DrawCircle(pivotX, y + h * 0.78f, pivotR, Color::FromArgb(255, 70, 65, 60), 1.0f);

            float labelY = y + h * 0.60f;
            ds.WriteText(label, pivotX, labelY, Color::FromArgb(220, 60, 50, 40), _labelFormat);
        }

void DrawScaleArc(CanvasDrawingSession ds, float cx, float cy, float radius)
{
            int tickCount = 18;
            float minAngle = -132.0f;
            float maxAngle = -48.0f;

            for (int i = 0; i <= tickCount; i++)
            {
                float t = (float)i / tickCount;
                float angleDeg = minAngle + t * (maxAngle - minAngle);
                float angleRad = angleDeg * MathF::PI / 180.0f;

                bool isRedZone = t > 0.72f;
                float innerR = radius * (Mod(i, 3) == 0 ? 0.86f : 0.90f);
                float outerR = radius;

                float x1 = cx + MathF::Cos(angleRad) * innerR;
                float y1 = cy + MathF::Sin(angleRad) * innerR;
                float x2 = cx + MathF::Cos(angleRad) * outerR;
                float y2 = cy + MathF::Sin(angleRad) * outerR;

                Color tickColor = isRedZone
                    ? Color::FromArgb(220, 210, 30, 20)
                    : Color::FromArgb(180, 40, 35, 30);

                float strokeW = (Mod(i, 3) == 0) ? 2.0f : 1.0f;
                ds.DrawLine(x1, y1, x2, y2, tickColor, strokeW, _roundCapStroke);
            }
        }

void DrawIncandescentGlow(CanvasDrawingSession ds)
{
            
            float glow = 0.4f + _smoothBeat * 0.3f;
            byte a = (byte)Math::Clamp((int)(12 * glow), 0, 255);
            Color warmGlow = Color::FromArgb(a, 255, 180, 80);

            ds.FillEllipse(_width * 0.5f, _height * 0.5f, _width * 0.48f, _height * 0.42f, warmGlow);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{
            _labelFormat.Dispose();
            _roundCapStroke.Dispose();
            _device = nullptr;
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            pipeline.FeedbackOpacity = 0.0f;
            pipeline.FeedbackZoom = 1.0f;
            pipeline.FeedbackDecay = 0.0f;
            pipeline.BloomEnabled = false;
            pipeline.BloomAmount = 0.0f;
            pipeline.BloomBlur = 0.0f;
            pipeline.BloomThreshold = 0.65f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
float _needleBass{}, _needleMid{}, _needleTreble{};
float _velBass{}, _velMid{}, _velTreble{};
float _smoothBass{}, _smoothMid{}, _smoothTreble{}, _smoothBeat{};
CanvasTextFormat _labelFormat{};
CanvasStrokeStyle _roundCapStroke{};
};
}

std::unique_ptr<IAudioVisualizer> MakeAnalogVUMeter()
{
    return std::make_unique<AnalogVUMeterVisualizer>();
}
}
