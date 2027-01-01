// Made from RetroOscilloscopeVisualizer.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#include "PostProcessPipeline.h"
#include "Registry.h"

namespace XAmp::Visuals
{
namespace
{
class RetroOscilloscopeVisualizer final : public IAudioVisualizer
{
public:
static constexpr float AudioSmooth = 0.25f;
static constexpr int GhostFrames = 5;

void Initialize(CanvasDevice device) override
{
            _device = device;
            for (int i = 0; i < GhostFrames; i++)
            {
                _ghostHistory[i] = Arr<float>(2048);
                _ghostCounts[i] = 0;
            }
        }

void Update(AudioData data, TimeSpan elapsed) override
{
            _time = data.Time;

            float bass = 0, mid = 0;
            for (int i = 0; i < 6; i++) bass += data.BandLevels[i]; bass /= 6.0f;
            for (int i = 10; i < 16; i++) mid += data.BandLevels[i]; mid /= 6.0f;

            _smoothBass += (bass - _smoothBass) * AudioSmooth;
            _smoothMid += (mid - _smoothMid) * AudioSmooth;
            _smoothBeat += (data.Beat - _smoothBeat) * 0.4f;

            if (data.Waveform != nullptr && data.WaveformCount > 0)
            {
                _currentWaveformCount = Math::Min(data.WaveformCount, 2048);
                Array::Copy(data.Waveform, _currentWaveform, _currentWaveformCount);

                _ghostCounts[_ghostIndex] = _currentWaveformCount;
                Array::Copy(_currentWaveform, _ghostHistory[_ghostIndex], _currentWaveformCount);
                _ghostIndex = Mod((_ghostIndex + 1), GhostFrames);
            }
        }

void Draw(CanvasDrawingSession ds) override
{
            if (_device == nullptr || _width == 0 || _height == 0) return;

            ds.Clear(Color::FromArgb(255, 1, 6, 2));

            DrawGrid(ds);
            DrawGhostTraces(ds);
            DrawWaveform(ds);
            DrawLissajous(ds);
            DrawPhosphorGlow(ds);
            DrawVignette(ds);
        }

void Resize(float width, float height) override
{ _width = width; _height = height; }

void Dispose() override
{ _device = nullptr; }

void DrawGrid(CanvasDrawingSession ds)
{
            Color gridColor = Color::FromArgb(25, 40, 220, 40);
            Color subGridColor = Color::FromArgb(12, 40, 220, 40);

            float stepX = _width / 10.0f;
            for (int i = 1; i < 10; i++)
            {
                float x = i * stepX;
                ds.DrawLine(x, 0, x, _height, gridColor, 1.0f);
            }

            float stepY = _height / 8.0f;
            for (int i = 1; i < 8; i++)
            {
                float y = i * stepY;
                ds.DrawLine(0, y, _width, y, gridColor, 1.0f);
            }

            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            Color centerColor = Color::FromArgb(60, 50, 255, 50);

            ds.DrawLine(cx, 0, cx, _height, centerColor, 1.5f);
            ds.DrawLine(0, cy, _width, cy, centerColor, 1.5f);

            for (float x = 0; x < _width; x += stepX * 0.2f)
                ds.DrawLine(x, cy - 3.0f, x, cy + 3.0f, subGridColor, 1.0f);

            for (float y = 0; y < _height; y += stepY * 0.2f)
                ds.DrawLine(cx - 3.0f, y, cx + 3.0f, y, subGridColor, 1.0f);
        }

void DrawGhostTraces(CanvasDrawingSession ds)
{
            Color phosphorGreen = Color::FromArgb(255, 30, 200, 30);
            float cy = _height * 0.38f;
            float amplitude = _height * 0.32f;

            for (int g = 0; g < GhostFrames; g++)
            {
                int gi = Mod((_ghostIndex + g), GhostFrames);
                Arr<float> wave = _ghostHistory[gi];
                int count = _ghostCounts[gi];
                if (wave == nullptr || count <= 1) continue;

                float age = (float)(GhostFrames - g) / GhostFrames;
                byte alpha = (byte)Math::Clamp(40 * (1.0f - age), 0, 255);
                if (alpha < 4) continue;

                { auto builder = CanvasPathBuilder(ds);
                    int step = Math::Max(1, count / 400);
                    builder.BeginFigure(0, cy + wave[0] * amplitude);

                    for (int i = step; i < count; i += step)
                    {
                        float x = (float)i / count * _width;
                        float y = cy + wave[i] * amplitude;
                        builder.AddLine(x, y);
                    }

                    builder.EndFigure(CanvasFigureLoop::Open);

                    { auto geo = CanvasGeometry::CreatePath(builder);
                        ds.DrawGeometry(geo, Color::FromArgb(alpha, phosphorGreen.R, phosphorGreen.G, phosphorGreen.B), 1.2f);
                    }
                }
            }
        }

void DrawWaveform(CanvasDrawingSession ds)
{
            if (_currentWaveform == nullptr || _currentWaveformCount <= 1) return;

            float cy = _height * 0.38f;
            float amplitude = _height * 0.32f;

            Color phosphorGreen = Color::FromArgb(255, 180, 255, 180); 
            Color glowGreen = Color::FromArgb(120, 30, 240, 30);      

            { auto builder = CanvasPathBuilder(ds);
                int step = Math::Max(1, _currentWaveformCount / 600);
                builder.BeginFigure(0, cy + _currentWaveform[0] * amplitude);

                for (int i = step; i < _currentWaveformCount; i += step)
                {
                    float x = (float)i / _currentWaveformCount * _width;
                    float y = cy + _currentWaveform[i] * amplitude;
                    builder.AddLine(x, y);
                }

                builder.EndFigure(CanvasFigureLoop::Open);

                { auto geo = CanvasGeometry::CreatePath(builder);
                    
                    ds.DrawGeometry(geo, glowGreen, 4.5f);
                    
                    ds.DrawGeometry(geo, phosphorGreen, 1.8f);
                }
            }
        }

void DrawLissajous(CanvasDrawingSession ds)
{
            if (_currentWaveform == nullptr || _currentWaveformCount <= 1) return;

            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float radius = Math::Min(_width, _height) * 0.14f * (0.6f + _smoothBass * 0.6f);

            Color lissaColor = Color::FromArgb((byte)(40 + _smoothBeat * 50), 50, 255, 50);

            { auto builder = CanvasPathBuilder(ds);
                int pointCount = 180;
                float freqMul = 1.0f + _smoothMid * 2.5f;
                float phase = _time * 0.8f;

                for (int i = 0; i <= pointCount; i++)
                {
                    float t = (float)i / pointCount * (float)(Math::PI * 2);
                    float lx = cx + MathF::Sin(t * freqMul + phase) * radius;
                    float ly = cy + MathF::Cos(t * 2.0f + phase * 0.6f) * radius;

                    if (i == 0) builder.BeginFigure(lx, ly);
                    else builder.AddLine(lx, ly);
                }

                builder.EndFigure(CanvasFigureLoop::Open);

                { auto geo = CanvasGeometry::CreatePath(builder);
                    ds.DrawGeometry(geo, lissaColor, 1.2f);
                }
            }
        }

void DrawPhosphorGlow(CanvasDrawingSession ds)
{
            float intensity = 0.3f + _smoothBeat * 0.4f;
            byte a = (byte)Math::Clamp(15 * intensity, 0, 255);
            Color glow = Color::FromArgb(a, 40, 220, 40);

            ds.FillEllipse(_width * 0.5f, _height * 0.5f, _width * 0.45f, _height * 0.40f, glow);
        }

void DrawVignette(CanvasDrawingSession ds)
{
            
            float w = _width, h = _height;
            float borderX = w * 0.08f;
            float borderY = h * 0.08f;

            Color vignetteColor = Color::FromArgb(140, 0, 0, 0);

            ds.FillRectangle(0, 0, borderX, h, vignetteColor);
            ds.FillRectangle(w - borderX, 0, borderX, h, vignetteColor);
            ds.FillRectangle(0, 0, w, borderY, vignetteColor);
            ds.FillRectangle(0, h - borderY, w, borderY, vignetteColor);
        }

void ConfigurePipeline(PostProcessPipeline& pipeline) override
{
            
            pipeline.FeedbackOpacity = 0.60f;    
            pipeline.FeedbackZoom = 1.001f;     
            pipeline.FeedbackDecay = 0.04f;
            pipeline.BloomAmount = 0.12f;       
            pipeline.BloomBlur = 5.0f;
            pipeline.BloomThreshold = 0.35f;
        }

CanvasDevice _device{};
float _width{}, _height{}, _time{};
Arr<float> _currentWaveform = Arr<float>(2048);
int _currentWaveformCount{};
float _smoothBass{}, _smoothMid{}, _smoothBeat{};
Arr<Arr<float>> _ghostHistory = Arr<Arr<float>>(GhostFrames);
Arr<int> _ghostCounts = Arr<int>(GhostFrames);
int _ghostIndex{};
};
}

std::unique_ptr<IAudioVisualizer> MakeRetroOscilloscope()
{
    return std::make_unique<RetroOscilloscopeVisualizer>();
}
}
