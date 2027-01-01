// Made from PostProcessPipeline.cs in X-Files by scripts/port-xfiles-visualizers.py.
// Change the script or the original, not this file.
#pragma once

#include "../AudioVisualizer.h"

#include <functional>

namespace XAmp::Visuals
{
class PostProcessPipeline
{
public:
void Initialize(CanvasDevice device, float dpi = 96.0f)
{
            _device = device;
            _dpi = dpi > 0.0f ? dpi : 96.0f;
        }

void Resize(float width, float height, float dpi = 0.0f)
{

            _width = width;
            _height = height;
            if (dpi > 0.0f) _dpi = dpi;
        }

void Draw(CanvasDrawingSession mainDs, std::function<void(CanvasDrawingSession)> drawContent, float bassLevel, float beatLevel)
{
            if (_device == nullptr || _width <= 0 || _height <= 0) return;

            if (mainDs.Dpi > 0.0f) _dpi = mainDs.Dpi;

            _bassLevel = bassLevel;
            _beatLevel = beatLevel;
            _time += 0.016f;
            _cumulativeSlideX = Mod((_cumulativeSlideX + SlideX * 0.5f), Math::Max(1.0f, _width));
            _cumulativeSlideY = Mod((_cumulativeSlideY + SlideY * 0.5f), Math::Max(1.0f, _height));
            bool useFeedback = FeedbackOpacity > 0.001f;
            EnsureBuffers(useFeedback);

            { auto sceneDs = _sceneBuffer.CreateDrawingSession();
                sceneDs.Clear(Color::FromArgb(255, 2, 2, 5));

                {
                    bool hasTransform = Math::Abs(Rotation) > 0.0001f || Math::Abs(SlideX) > 0.0001f || Math::Abs(SlideY) > 0.0001f;
                    if (hasTransform)
                    {
                        auto prevTransform = sceneDs.Transform;
                        auto center = Vector2(_width * 0.5f, _height * 0.5f);
                        Matrix3x2 contentMat = Matrix3x2::CreateRotation(Rotation * _time * 0.3f, center)
                                             * Matrix3x2::CreateTranslation(SlideX * 0.5f, SlideY * 0.5f);
                        sceneDs.Transform = contentMat;
                        drawContent(sceneDs);
                        sceneDs.Transform = prevTransform;
                    }
                    else
                    {
                        drawContent(sceneDs);
                    }
                }

                if (useFeedback && _feedbackBuffer != nullptr)
                {
                    float opacity = Math::Min(0.90f, FeedbackOpacity + _bassLevel * 0.06f - FeedbackDecay * 0.1f);
                    opacity = Math::Max(0.0f, opacity);
                    if (opacity > 0.001f)
                    {
                        float zoom = FeedbackZoom + _beatLevel * 0.008f;
                        auto center = Vector2(_width * 0.5f, _height * 0.5f);

                        Matrix3x2 slideMat = Matrix3x2::CreateTranslation(_cumulativeSlideX, _cumulativeSlideY + FeedbackOffsetY);
                        Matrix3x2 rotMat = Matrix3x2::CreateRotation(Rotation * _time, center);
                        Matrix3x2 zoomMat = Matrix3x2::CreateScale(zoom, center);
                        Matrix3x2 feedbackMatrix = slideMat * rotMat * zoomMat;

                        auto prevTransform = sceneDs.Transform;
                        sceneDs.Transform = feedbackMatrix;
                        sceneDs.DrawImage(_feedbackBuffer, Vector2::Zero, _feedbackBuffer.Bounds,
                            opacity, CanvasImageInterpolation::Linear, CanvasComposite::Add);
                        sceneDs.Transform = prevTransform;
                    }
                }
            }

            if (useFeedback && _feedbackBuffer != nullptr)
            {
                { auto copyDs = _feedbackBuffer.CreateDrawingSession();
                    copyDs.DrawImage(_sceneBuffer);
                }
            }

            if (BloomEnabled && BloomAmount > 0.0f)
                ApplyBloom();

            if (ChromaticAberration > 0.5f)
                ApplyChromaticAberration();

            if (NightTintEnabled && NightTintStrength > 0.0f)
                ApplyNightTint();

            if (WaterRippleEnabled && WaterTopFraction > 0.01f && WaterTopFraction < 0.99f)
                ApplyWaterRipple();

            mainDs.DrawImage(_sceneBuffer);

            if (ScanlinesEnabled && ScanlineIntensity > 0.0f)
                ApplyScanlines(mainDs);

            if (NoiseGrainEnabled && NoiseGrainAmount > 0.0f)
                ApplyNoiseGrain(mainDs);

            if (VignetteEnabled && VignetteAmount > 0.0f)
                DrawVignette(mainDs);
        }

void ApplyBloom()
{
            float blurAmount = Math::Max(1.8f, (BloomBlur + _beatLevel * 10.0f) * 0.72f);
            float intensity = Math::Min(1.0f, BloomAmount * 1.45f * (0.75f + _beatLevel * 0.45f));

            EnsureQuarterBloomBuffers();

            auto halfBounds = Rect(0, 0, _bloomQuarter.Size.Width, _bloomQuarter.Size.Height);
            auto fullBounds = Rect(0, 0, _width, _height);

            { auto downDs = _bloomQuarter.CreateDrawingSession();
                downDs.Clear(Colors::Transparent);
                if (BloomThreshold > 0.01f)
                {
                    if (_bloomBright == nullptr)
                        _bloomBright = [&] { auto _o = BrightnessEffect{}; _o.WhitePoint = Vector2(1.0f, 1.0f); return _o; }();
                    _bloomBright.Source = _sceneBuffer;
                    _bloomBright.BlackPoint = Vector2(BloomThreshold * 0.75f, 0.0f);
                    downDs.DrawImage(_bloomBright, halfBounds, fullBounds);
                }
                else
                {
                    downDs.DrawImage(_sceneBuffer, halfBounds, fullBounds);
                }
            }

            if (_bloomBlur == nullptr)
            {
                _bloomBlur = [&] { auto _o = GaussianBlurEffect{}; _o.BorderMode = EffectBorderMode::Soft; _o.Optimization = EffectOptimization::Speed; return _o; }();
            }
            _bloomBlur.Source = _bloomQuarter;
            _bloomBlur.BlurAmount = blurAmount;
            { auto blurDs = _bloomQuarterBlur.CreateDrawingSession();
                blurDs.Clear(Colors::Transparent);
                blurDs.DrawImage(_bloomBlur);
            }

            { auto sceneDs = _sceneBuffer.CreateDrawingSession();
                sceneDs.DrawImage(_bloomQuarterBlur, fullBounds, halfBounds,
                    intensity, CanvasImageInterpolation::Linear, CanvasComposite::Add);
            }
        }

void ApplyChromaticAberration()
{
            float offset = ChromaticAberration;
            EnsureTempBuffer();

            if (_caRedEffect == nullptr)
            {
                _caRedEffect = [&] { auto _o = ColorMatrixEffect{}; _o.ColorMatrix = Matrix5x4{ .M11 = 1, .M12 = 0, .M13 = 0, .M14 = 0, .M21 = 0, .M22 = 1, .M23 = 0, .M24 = 0, .M31 = 0, .M32 = 0, .M33 = 0, .M34 = 0, .M41 = 0, .M42 = 0, .M43 = 0, .M44 = 1, .M51 = 0, .M52 = 0, .M53 = 0, .M54 = 0 }; return _o; }();
            }
            _caRedEffect.Source = _sceneBuffer;
            { auto redDs = _tempBuffer.CreateDrawingSession();
                redDs.Clear(Colors::Transparent);
                redDs.Transform = Matrix3x2::CreateTranslation(-offset, 0);
                redDs.DrawImage(_caRedEffect);
            }

            if (_caBlueEffect == nullptr)
            {
                _caBlueEffect = [&] { auto _o = ColorMatrixEffect{}; _o.ColorMatrix = Matrix5x4{ .M11 = 0, .M12 = 0, .M13 = 0, .M14 = 0, .M21 = 0, .M22 = 0, .M23 = 0, .M24 = 0, .M31 = 0, .M32 = 0, .M33 = 1, .M34 = 0, .M41 = 0, .M42 = 0, .M43 = 0, .M44 = 1, .M51 = 0, .M52 = 0, .M53 = 0, .M54 = 0 }; return _o; }();
            }
            _caBlueEffect.Source = _sceneBuffer;
            { auto blueDs = _tempBuffer.CreateDrawingSession();
                blueDs.Transform = Matrix3x2::CreateTranslation(offset, 0);
                blueDs.DrawImage(_caBlueEffect,
                    Rect(0, 0, _width, _height),
                    Rect(0, 0, _width, _height),
                    1.0f, CanvasImageInterpolation::Linear, CanvasComposite::Add);
            }

            { auto copyDs = _sceneBuffer.CreateDrawingSession();
                copyDs.DrawImage(_tempBuffer);
            }
        }

void ApplyNightTint()
{
            float s = NightTintStrength;
            auto m = Matrix5x4{ .M11 = 1.0f - (1.0f - 0.86f) * s, .M22 = 1.0f - (1.0f - 0.90f) * s, .M33 = 1.0f - (1.0f - 0.95f) * s, .M44 = 1.0f, .M51 = 0.03f * s, .M52 = 0.05f * s, .M53 = 0.10f * s };

            EnsureTempBuffer();

            if (_nightTintEffect == nullptr)
                _nightTintEffect = ColorMatrixEffect();
            _nightTintEffect.Source = _sceneBuffer;
            _nightTintEffect.ColorMatrix = m;
            { auto tintDs = _tempBuffer.CreateDrawingSession();
                tintDs.Clear(Colors::Transparent);
                tintDs.DrawImage(_nightTintEffect);
            }

            { auto copyDs = _sceneBuffer.CreateDrawingSession();
                copyDs.DrawImage(_tempBuffer);
            }
        }

void ApplyWaterRipple()
{
            float amp = WaterRippleAmount * (0.5f + _bassLevel * 1.2f) * (1.0f + _beatLevel * 0.3f);
            if (amp < 0.05f) return;

            float waterY = _height * WaterTopFraction;
            auto waterRect = Rect(0, waterY, _width, _height - waterY);

            _rippleScrollX += WaterRippleSpeed * 0.016f;
            _rippleScrollY += WaterRippleSpeed * 0.4f * 0.016f;

            EnsureTempBuffer();
            EnsureRippleBackupBuffer();

            if (_rippleTurb == nullptr)
            {
                _rippleTurb = [&] { auto _o = TurbulenceEffect{}; _o.Frequency = Vector2(0.020f, 0.045f); _o.Octaves = 2; _o.Seed = 1337; return _o; }();
                _rippleScroll = [&] { auto _o = Transform2DEffect{}; _o.Source = _rippleTurb; return _o; }();
                _rippleBorder = [&] { auto _o = BorderEffect{}; _o.Source = _rippleScroll; _o.ExtendX = CanvasEdgeBehavior::Wrap; _o.ExtendY = CanvasEdgeBehavior::Wrap; return _o; }();
                _rippleDisplace = [&] { auto _o = DisplacementMapEffect{}; _o.Displacement = _rippleBorder; _o.XChannelSelect = EffectChannelSelect::Red; _o.YChannelSelect = EffectChannelSelect::Green; return _o; }();
            }
            _rippleTurb.Size = Vector2(_width, _height);
            _rippleScroll.TransformMatrix = Matrix3x2::CreateTranslation(
                -(Mod(_rippleScrollX, _width)),
                -(Mod(_rippleScrollY, _height)));
            _rippleDisplace.Source = _sceneBuffer;
            _rippleDisplace.Amount = amp;

            { auto dispDs = _tempBuffer.CreateDrawingSession();
                dispDs.Clear(Colors::Transparent);
                dispDs.DrawImage(_rippleDisplace);
            }

            { auto saveDs = _rippleBackup.CreateDrawingSession();
                saveDs.DrawImage(_sceneBuffer);
            }

            { auto compDs = _sceneBuffer.CreateDrawingSession();
                compDs.DrawImage(_rippleBackup);
                { auto layer = compDs.CreateLayer(1.0f, waterRect);
                    compDs.DrawImage(_tempBuffer);
                }
            }
        }

void ApplyScanlines(CanvasDrawingSession ds)
{
            float lineSpacing = Math::Max(2.0f, _height / Math::Max(1.0f, ScanlineCount));
            EnsureScanlineBrush(lineSpacing);
            _scanlineBrush.Opacity = Math::Min(1.0f, Math::Max(0.0f, ScanlineIntensity));
            ds.FillRectangle(0, 0, _width, _height, _scanlineBrush);
        }

void ApplyNoiseGrain(CanvasDrawingSession ds)
{

            EnsureNoiseBrush();
            float ox = Mod((_time * 173.7f), 128.0f);
            float oy = Mod((_time * 241.3f), 128.0f);
            _noiseBrush.Transform = Matrix3x2::CreateTranslation(ox, oy);
            _noiseBrush.Opacity = Math::Min(1.0f, Math::Max(0.0f, NoiseGrainAmount));
            ds.FillRectangle(0, 0, _width, _height, _noiseBrush);
        }

void EnsureNoiseBrush()
{
            if (_noiseBrush != nullptr) return;

            constexpr int TileSize = 128;
            Arr<byte> pixels = Arr<byte>(TileSize * TileSize * 4);
            auto rng = Random(0x5F3759DF);
            for (int i = 0; i < pixels.Length; i += 4)
            {
                
                if (rng.Next(4) == 0)
                {
                    byte v = (byte)rng.Next(90, 210);
                    byte a = (byte)rng.Next(30, 140);
                    byte pv = (byte)(v * a / 255);
                    pixels[i] = pv;
                    pixels[i + 1] = pv;
                    pixels[i + 2] = pv;
                    pixels[i + 3] = a;
                }
            }

            _noiseTile = CanvasBitmap::CreateFromBytes(
                _device, pixels, TileSize, TileSize, DirectXPixelFormat::B8G8R8A8UIntNormalized, _dpi);
            _noiseBrush = [&] { auto _o = CanvasImageBrush(_device, _noiseTile); _o.ExtendX = CanvasEdgeBehavior::Wrap; _o.ExtendY = CanvasEdgeBehavior::Wrap; _o.Interpolation = CanvasImageInterpolation::NearestNeighbor; return _o; }();
        }

void EnsureScanlineBrush(float lineSpacing)
{
            int tileH = Math::Max(2, (int)Math::Round(lineSpacing));
            if (_scanlineBrush != nullptr && Math::Abs(_scanlineCachedSpacing - tileH) < 0.01f &&
                _scanlineTile != nullptr && Math::Abs(_scanlineTile.Dpi - _dpi) < 0.1f)
            {
                return;
            }

            _scanlineBrush.Dispose();
            _scanlineTile.Dispose();
            _scanlineTile = CanvasRenderTarget(_device, 4, tileH, _dpi);
            { auto sds = _scanlineTile.CreateDrawingSession();
                sds.Clear(Colors::Transparent);
                sds.FillRectangle(0, 0, 4, 1, Colors::Black);
            }
            _scanlineBrush = [&] { auto _o = CanvasImageBrush(_device, _scanlineTile); _o.ExtendX = CanvasEdgeBehavior::Wrap; _o.ExtendY = CanvasEdgeBehavior::Wrap; _o.Interpolation = CanvasImageInterpolation::NearestNeighbor; return _o; }();
            _scanlineCachedSpacing = tileH;
        }

void DrawVignette(CanvasDrawingSession ds)
{
            float amount = Math::Min(1.0f, Math::Max(0.0f, VignetteAmount + (1.0f - _bassLevel) * 0.1f));
            EnsureVignetteBrush();
            _vignetteBrush.Opacity = amount;
            ds.FillRectangle(0, 0, _width, _height, _vignetteBrush);
        }

void EnsureVignetteBrush()
{
            if (_vignetteBrush != nullptr &&
                Math::Abs(_vignetteCachedW - _width) < 0.5f &&
                Math::Abs(_vignetteCachedH - _height) < 0.5f)
            {
                return;
            }

            _vignetteBrush.Dispose();
            float cx = _width * 0.5f;
            float cy = _height * 0.5f;
            float radius = (float)Math::Sqrt(cx * cx + cy * cy);

            auto stops = Arr<CanvasGradientStop>{
                CanvasGradientStop{ .Position = 0.0f, .Color = Color::FromArgb(0, 0, 0, 0) },
                CanvasGradientStop{ .Position = 0.5f, .Color = Color::FromArgb(0, 0, 0, 0) },
                CanvasGradientStop{ .Position = 1.0f, .Color = Color::FromArgb(255, 0, 0, 0) }
            };

            _vignetteBrush = [&] { auto _o = CanvasRadialGradientBrush(
                _device, stops, CanvasEdgeBehavior::Clamp, CanvasAlphaMode::Premultiplied); _o.Center = Vector2(cx, cy); _o.RadiusX = radius * 1.2f; _o.RadiusY = radius * 1.2f; return _o; }();
            _vignetteCachedW = _width;
            _vignetteCachedH = _height;
        }

bool TargetMatches(CanvasRenderTarget rt, float w, float h)
{
            return rt != nullptr &&
                   Math::Abs(rt.Size.Width - w) < 0.5f &&
                   Math::Abs(rt.Size.Height - h) < 0.5f &&
                   Math::Abs(rt.Dpi - _dpi) < 0.1f;
        }

void EnsureBuffers(bool needFeedback)
{
            if (!TargetMatches(_sceneBuffer, _width, _height))
            {
                _sceneBuffer.Dispose();
                _sceneBuffer = CanvasRenderTarget(_device, _width, _height, _dpi);
            }
            if (needFeedback && !TargetMatches(_feedbackBuffer, _width, _height))
            {
                _feedbackBuffer.Dispose();
                _feedbackBuffer = CanvasRenderTarget(_device, _width, _height, _dpi);
            }
        }

void EnsureQuarterBloomBuffers()
{
            float hw = Math::Max(1.0f, (float)Math::Floor(_width * 0.5f));
            float hh = Math::Max(1.0f, (float)Math::Floor(_height * 0.5f));
            if (!TargetMatches(_bloomQuarter, hw, hh))
            {
                _bloomQuarter.Dispose();
                _bloomQuarter = CanvasRenderTarget(_device, hw, hh, _dpi);
            }
            if (!TargetMatches(_bloomQuarterBlur, hw, hh))
            {
                _bloomQuarterBlur.Dispose();
                _bloomQuarterBlur = CanvasRenderTarget(_device, hw, hh, _dpi);
            }
        }

void EnsureTempBuffer()
{
            if (!TargetMatches(_tempBuffer, _width, _height))
            {
                _tempBuffer.Dispose();
                _tempBuffer = CanvasRenderTarget(_device, _width, _height, _dpi);
            }
        }

void EnsureRippleBackupBuffer()
{
            if (!TargetMatches(_rippleBackup, _width, _height))
            {
                _rippleBackup.Dispose();
                _rippleBackup = CanvasRenderTarget(_device, _width, _height, _dpi);
            }
        }

void Dispose()
{
            if (_disposed) return;
            _disposed = true;
            _feedbackBuffer.Dispose(); _sceneBuffer.Dispose();
            _bloomQuarter.Dispose(); _bloomQuarterBlur.Dispose();
            _tempBuffer.Dispose(); _rippleBackup.Dispose();
            _noiseBrush.Dispose(); _noiseTile.Dispose();
            _scanlineBrush.Dispose(); _scanlineTile.Dispose();
            _vignetteBrush.Dispose();
            _bloomBright.Dispose(); _bloomBlur.Dispose();
            _caRedEffect.Dispose(); _caBlueEffect.Dispose();
            _nightTintEffect.Dispose();
            _rippleDisplace.Dispose(); _rippleBorder.Dispose();
            _rippleScroll.Dispose(); _rippleTurb.Dispose();
            _feedbackBuffer = nullptr; _sceneBuffer = nullptr;
            _bloomQuarter = nullptr; _bloomQuarterBlur = nullptr;
            _tempBuffer = nullptr; _rippleBackup = nullptr;
            _noiseBrush = nullptr; _noiseTile = nullptr;
            _scanlineBrush = nullptr; _scanlineTile = nullptr;
            _vignetteBrush = nullptr;
            _bloomBright = nullptr; _bloomBlur = nullptr;
            _caRedEffect = nullptr; _caBlueEffect = nullptr;
            _nightTintEffect = nullptr;
            _rippleDisplace = nullptr; _rippleBorder = nullptr;
            _rippleScroll = nullptr; _rippleTurb = nullptr;
            _device = nullptr;
        }

CanvasDevice _device{};
CanvasRenderTarget _feedbackBuffer{};
CanvasRenderTarget _sceneBuffer{};
CanvasRenderTarget _bloomQuarter{};
CanvasRenderTarget _bloomQuarterBlur{};
CanvasRenderTarget _tempBuffer{};
CanvasRenderTarget _rippleBackup{};
CanvasBitmap _noiseTile{};
CanvasImageBrush _noiseBrush{};
CanvasRenderTarget _scanlineTile{};
CanvasImageBrush _scanlineBrush{};
float _scanlineCachedSpacing{};
CanvasRadialGradientBrush _vignetteBrush{};
float _vignetteCachedW{};
float _vignetteCachedH{};
BrightnessEffect _bloomBright{nullptr};
GaussianBlurEffect _bloomBlur{nullptr};
ColorMatrixEffect _caRedEffect{nullptr};
ColorMatrixEffect _caBlueEffect{nullptr};
ColorMatrixEffect _nightTintEffect{nullptr};
TurbulenceEffect _rippleTurb{nullptr};
Transform2DEffect _rippleScroll{nullptr};
BorderEffect _rippleBorder{nullptr};
DisplacementMapEffect _rippleDisplace{nullptr};
float _width{}, _height{};
float _dpi = 96.0f;
bool _disposed{};
float _time{};
float _bassLevel{};
float _beatLevel{};
float FeedbackOpacity{0.55f};
float FeedbackZoom{1.0008f};
float FeedbackDecay{0.0f};
float FeedbackOffsetY{0.0f};
bool BloomEnabled{true};
float BloomAmount{0.12f};
float BloomBlur{4.0f};
float BloomThreshold{0.05f};
bool VignetteEnabled{true};
float VignetteAmount{0.2f};
float SlideX{0.0f};
float SlideY{0.0f};
float Rotation{0.0f};
float _cumulativeSlideX{};
float _cumulativeSlideY{};
float ChromaticAberration{0.0f};
bool ScanlinesEnabled{false};
float ScanlineIntensity{0.15f};
float ScanlineCount{300.0f};
bool NoiseGrainEnabled{false};
float NoiseGrainAmount{0.06f};
bool NightTintEnabled{false};
float NightTintStrength{0.5f};
bool WaterRippleEnabled{false};
float WaterTopFraction{0.0f};
float WaterRippleAmount{3.0f};
float WaterRippleSpeed{6.0f};
float _rippleScrollX{};
float _rippleScrollY{};
};
}
