// Made from ClassicVUMeterVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class ClassicVUMeterVisualizer final : public IAudioVisualizer
{
public:
static constexpr int ColumnCount = 44;
static constexpr int SegmentCount = 14;
static constexpr float AudioSmooth = 0.30f;
static constexpr float Gravity = 1.8f;

static Color GetClassicLEDColor(float ratio, bool active)
{
            if (active)
            {
                
                if (ratio < 0.60f) return Color::FromArgb(255, 40, 190, 90);   
                if (ratio < 0.85f) return Color::FromArgb(255, 230, 170, 30);  
                return Color::FromArgb(255, 220, 50, 45);                      
            }
            else
            {
                
                if (ratio < 0.60f) return Color::FromArgb(255, 18, 38, 25);
                if (ratio < 0.85f) return Color::FromArgb(255, 40, 32, 15);
                return Color::FromArgb(255, 40, 18, 18);
            }
        }

void Initialize(CanvasDevice device) override
{
            _device = device;
            _labelFormat = [&] { auto _o = CanvasTextFormat{}; _o.FontSize = 14.0f; _o.HorizontalAlignment = CanvasHorizontalAlignment::Center; _o.VerticalAlignment = CanvasVerticalAlignment::Center; _o.FontWeight = FontWeights::SemiBold; return _o; }();
            _smallFormat = CanvasTextFormat{ .FontSize = 10.0f, .HorizontalAlignment = CanvasHorizontalAlignment::Center, .VerticalAlignment = CanvasVerticalAlignment::Center };
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            if (data.BandLevels == nullptr || data.BandLevels.Length == 0) return;
            _time = data.Time;
            float dt = (float)elapsed.TotalSeconds;

            for (int i = 0; i < ColumnCount; i++)
            {
                int srcIdx = (int)((float)i / ColumnCount * data.BandLevels.Length);
                float target = data.BandLevels[Math::Min(srcIdx, data.BandLevels.Length - 1)];
                _smoothBands[i] += (target - _smoothBands[i]) * AudioSmooth;

                if (_smoothBands[i] >= _peakHeights[i])
                {
                    _peakHeights[i] = _smoothBands[i];
                    _peakVelocities[i] = 0.0f; 
                }
                else
                {
                    
                    _peakVelocities[i] += Gravity * dt;
                    _peakHeights[i] -= _peakVelocities[i] * dt;
                    if (_peakHeights[i] < 0.0f) _peakHeights[i] = 0.0f;
                }
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            ds.Clear(Color::FromArgb(255, 14, 15, 18));

            float panelX = _width * 0.02f;
            float panelW = _width * 0.96f;
            float panelY = _height * 0.02f;
            float panelH = _height * 0.96f;

            DrawPanel(ds, panelX, panelY, panelW, panelH);

            float bankGap = _height * 0.04f;
            float labelH = _height * 0.08f;
            float bankH = (panelH - bankGap - labelH * 2.0f) * 0.5f;
            if (bankH <= 10.0f) return;

            DrawBank(ds, panelX + 12.0f, panelY + labelH, panelW - 24.0f, bankH);
            DrawBank(ds, panelX + 12.0f, panelY + labelH + bankH + bankGap, panelW - 24.0f, bankH);
        }

void DrawPanel(CanvasDrawingSession ds, float x, float y, float w, float h)
{
            
            ds.DrawRectangle(x, y, w, h, Color::FromArgb(255, 35, 38, 44), 2.0f);
            ds.FillRectangle(x + 2.0f, y + 2.0f, w - 4.0f, h - 4.0f, Color::FromArgb(255, 20, 22, 26));

            Color silkColor = Color::FromArgb(255, 130, 135, 145);
            float channelLabelY = y + _height * 0.045f;

            ds.WriteText("CH L", x + 16.0f, channelLabelY, silkColor, _labelFormat);
            ds.WriteText("CH R", x + 16.0f, channelLabelY + _height * 0.48f, silkColor, _labelFormat);

            ds.WriteText("dB", x + w - 24.0f, channelLabelY, silkColor, _smallFormat);
            ds.WriteText("dB", x + w - 24.0f, channelLabelY + _height * 0.48f, silkColor, _smallFormat);
        }

void DrawBank(CanvasDrawingSession ds, float bx, float by, float bw, float bh)
{
            float gap = 2.0f;
            float colW = (bw - (ColumnCount - 1) * gap) / ColumnCount;
            float segGap = 2.0f;
            float segH = (bh - (SegmentCount - 1) * segGap) / SegmentCount;

            for (int i = 0; i < ColumnCount; i++)
            {
                float x = bx + i * (colW + gap);
                float level = Math::Clamp(_smoothBands[i], 0.0f, 1.0f);
                int litSegments = (int)(level * SegmentCount);

                float peak = Math::Clamp(_peakHeights[i], 0.0f, 1.0f);
                int peakSeg = (int)(peak * SegmentCount);
                if (peakSeg >= SegmentCount) peakSeg = SegmentCount - 1;

                for (int s = 0; s < SegmentCount; s++)
                {
                    float y = by + bh - (s * (segH + segGap)) - segH;
                    float ratio = (float)(s + 1) / SegmentCount;

                    bool isLit = s < litSegments;
                    bool isPeak = (s == peakSeg && peakSeg > 0);

                    Color segColor = GetClassicLEDColor(ratio, isLit || isPeak);

                    ds.FillRectangle(x, y, colW, segH, segColor);
                }
            }
        }

void Resize(float width, float height) override
{
            _width = width;
            _height = height;
        }

void Dispose() override
{
            _labelFormat.Dispose();
            _labelFormat = nullptr;
            _smallFormat.Dispose();
            _smallFormat = nullptr;
            _device = nullptr;
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            
            pipeline.BloomAmount = 0.0f;
            pipeline.BloomBlur = 0.0f;
            pipeline.BloomThreshold = 1.0f;
        }

CanvasDevice _device{};
CanvasTextFormat _labelFormat{};
CanvasTextFormat _smallFormat{};
float _width{}, _height{}, _time{};
Arr<float> _smoothBands = Arr<float>(ColumnCount);
Arr<float> _peakHeights = Arr<float>(ColumnCount);
Arr<float> _peakVelocities = Arr<float>(ColumnCount);
};
}

std::unique_ptr<IAudioVisualizer> MakeClassicVUMeter()
{
    return std::make_unique<ClassicVUMeterVisualizer>();
}
}
