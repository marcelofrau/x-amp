#pragma once

// Win2D's drawing surface as the X-Files visualizers use it, laid over the same Direct2D calls
// Win2D itself makes. Every class here is a handle: copies share one resource, as in C#.

#include "CsShim.h"

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct ID2D1Image;

namespace XAmp::Visuals
{
struct Vector2
{
    float X = 0.0f;
    float Y = 0.0f;
    Vector2() = default;
    Vector2(float x, float y) : X(x), Y(y) {}
    static const Vector2 Zero;
    friend Vector2 operator+(Vector2 a, Vector2 b) { return { a.X + b.X, a.Y + b.Y }; }
    friend Vector2 operator-(Vector2 a, Vector2 b) { return { a.X - b.X, a.Y - b.Y }; }
    friend Vector2 operator*(Vector2 a, float s) { return { a.X * s, a.Y * s }; }
    friend Vector2 operator*(float s, Vector2 a) { return { a.X * s, a.Y * s }; }
    static Vector2 Lerp(Vector2 a, Vector2 b, float t) { return a + (b - a) * t; }
    static float Distance(Vector2 a, Vector2 b) { return std::hypot(a.X - b.X, a.Y - b.Y); }
};
inline const Vector2 Vector2::Zero{};

struct Vector3
{
    float X = 0.0f;
    float Y = 0.0f;
    float Z = 0.0f;
    Vector3() = default;
    Vector3(float x, float y, float z) : X(x), Y(y), Z(z) {}
    friend Vector3 operator+(Vector3 a, Vector3 b) { return { a.X + b.X, a.Y + b.Y, a.Z + b.Z }; }
    friend Vector3 operator-(Vector3 a, Vector3 b) { return { a.X - b.X, a.Y - b.Y, a.Z - b.Z }; }
    friend Vector3 operator*(Vector3 a, float s) { return { a.X * s, a.Y * s, a.Z * s }; }
    friend Vector3 operator/(Vector3 a, float s) { return { a.X / s, a.Y / s, a.Z / s }; }
    friend Vector3 operator-(Vector3 a) { return { -a.X, -a.Y, -a.Z }; }
    Vector3& operator/=(float s) { return *this = *this / s; }
    static float Dot(Vector3 a, Vector3 b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
    static Vector3 Cross(Vector3 a, Vector3 b)
    {
        return { a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
    }
    [[nodiscard]] float Length() const { return std::sqrt(Dot(*this, *this)); }
    static Vector3 Normalize(Vector3 v) { return v / v.Length(); }
};

struct Matrix3x2
{
    float M11 = 1.0f, M12 = 0.0f, M21 = 0.0f, M22 = 1.0f, M31 = 0.0f, M32 = 0.0f;
    static const Matrix3x2 Identity;
    friend Matrix3x2 operator*(const Matrix3x2& a, const Matrix3x2& b)
    {
        return { a.M11 * b.M11 + a.M12 * b.M21, a.M11 * b.M12 + a.M12 * b.M22,
                 a.M21 * b.M11 + a.M22 * b.M21, a.M21 * b.M12 + a.M22 * b.M22,
                 a.M31 * b.M11 + a.M32 * b.M21 + b.M31, a.M31 * b.M12 + a.M32 * b.M22 + b.M32 };
    }
    static Matrix3x2 CreateTranslation(float x, float y) { return { 1, 0, 0, 1, x, y }; }
    static Matrix3x2 CreateTranslation(Vector2 v) { return CreateTranslation(v.X, v.Y); }
    static Matrix3x2 CreateScale(float x, float y) { return { x, 0, 0, y, 0, 0 }; }
    static Matrix3x2 CreateScale(float s) { return CreateScale(s, s); }
    static Matrix3x2 CreateScale(float s, Vector2 c) { return CreateScale(s, s, c); }
    static Matrix3x2 CreateScale(float x, float y, Vector2 c) { return { x, 0, 0, y, c.X * (1 - x), c.Y * (1 - y) }; }
    static Matrix3x2 CreateRotation(float r) { return CreateRotation(r, {}); }
    static Matrix3x2 CreateRotation(float r, Vector2 c)
    {
        const float k = std::cos(r);
        const float s = std::sin(r);
        return { k, s, -s, k, c.X * (1 - k) + c.Y * s, c.Y * (1 - k) - c.X * s };
    }
};
inline const Matrix3x2 Matrix3x2::Identity{};

struct Rect
{
    double X = 0.0;
    double Y = 0.0;
    double Width = 0.0;
    double Height = 0.0;
    Rect() = default;
    Rect(double x, double y, double w, double h) : X(x), Y(y), Width(w), Height(h) {}
    [[nodiscard]] double GetRight() const { return X + Width; }
    [[nodiscard]] double GetBottom() const { return Y + Height; }
    __declspec(property(get = GetRight)) double Right;
    __declspec(property(get = GetBottom)) double Bottom;
    __declspec(property(get = GetX)) double Left;
    __declspec(property(get = GetY)) double Top;
    [[nodiscard]] double GetX() const { return X; }
    [[nodiscard]] double GetY() const { return Y; }
};

struct Size
{
    double Width = 0.0;
    double Height = 0.0;
};

struct Color
{
    byte A = 0;
    byte R = 0;
    byte G = 0;
    byte B = 0;
    static Color FromArgb(int a, int r, int g, int b)
    {
        return { static_cast<byte>(a), static_cast<byte>(r), static_cast<byte>(g), static_cast<byte>(b) };
    }
    friend bool operator==(const Color&, const Color&) = default;
};
using ColorT = Color;

namespace Colors
{
inline constexpr Color Black{ 255, 0, 0, 0 };
inline constexpr Color White{ 255, 255, 255, 255 };
inline constexpr Color Transparent{ 0, 255, 255, 255 };
}

enum class CanvasEdgeBehavior { Clamp, Wrap, Mirror };
enum class CanvasAlphaMode { Premultiplied, Straight, Ignore };
enum class CanvasImageInterpolation { NearestNeighbor, Linear, Cubic };
enum class CanvasComposite { SourceOver, Add, Copy };
enum class CanvasBlend { SourceOver, Add, Copy };
enum class CanvasFigureLoop { Open, Closed };
enum class CanvasCapStyle { Flat, Square, Round };
enum class CanvasArcSize { Small, Large };
enum class CanvasSweepDirection { CounterClockwise, Clockwise };
enum class CanvasHorizontalAlignment { Left, Right, Center };
enum class CanvasVerticalAlignment { Top, Bottom, Center };
enum class EffectBorderMode { Soft, Hard };
enum class EffectOptimization { Speed, Balanced, Quality };
enum class EffectChannelSelect { Red, Green, Blue, Alpha };
enum class DirectXPixelFormat { B8G8R8A8UIntNormalized };

struct FontWeight { int Weight; };
namespace FontWeights
{
inline constexpr FontWeight Normal{ 400 };
inline constexpr FontWeight SemiBold{ 600 };
inline constexpr FontWeight Bold{ 700 };
}

// The device everything is made on. One at a time; created from a D3D11 device.
class CanvasDevice
{
public:
    CanvasDevice() = default;
    CanvasDevice(std::nullptr_t) {}
    explicit CanvasDevice(bool valid) : m_valid(valid) {}
    friend bool operator==(const CanvasDevice& d, std::nullptr_t) noexcept { return !d.m_valid; }

private:
    bool m_valid = false;
};

// Opens and closes the shared Direct2D device the canvas classes draw with.
bool OpenCanvas(ID3D11Device* device, std::string& error);
void CloseCanvas();
[[nodiscard]] ID3D11Device* CanvasD3D();
[[nodiscard]] ID3D11DeviceContext* CanvasD3DContext();

struct CanvasGradientStop
{
    float Position = 0.0f;
    ColorT Color{};
};

struct BrushImpl;
class CanvasBrush
{
public:
    CanvasBrush() = default;
    CanvasBrush(std::nullptr_t) {}
    void Dispose() { m_impl.reset(); }
    friend bool operator==(const CanvasBrush& b, std::nullptr_t) noexcept { return !b.m_impl; }
    void PutOpacity(float v) const;
    [[nodiscard]] float GetOpacity() const;
    void PutTransform(const Matrix3x2& v) const;
    [[nodiscard]] Matrix3x2 GetTransform() const;
    __declspec(property(get = GetOpacity, put = PutOpacity)) float Opacity;
    __declspec(property(get = GetTransform, put = PutTransform)) Matrix3x2 Transform;
    [[nodiscard]] BrushImpl* Impl() const noexcept { return m_impl.get(); }

protected:
    std::shared_ptr<BrushImpl> m_impl;
};

class CanvasSolidColorBrush : public CanvasBrush
{
public:
    using CanvasBrush::CanvasBrush;
    CanvasSolidColorBrush(const CanvasDevice&, XAmp::Visuals::Color color);
    void PutColor(XAmp::Visuals::Color c) const;
    __declspec(property(put = PutColor)) XAmp::Visuals::Color Color;
};

class CanvasLinearGradientBrush : public CanvasBrush
{
public:
    using CanvasBrush::CanvasBrush;
    CanvasLinearGradientBrush(const CanvasDevice&, const Arr<CanvasGradientStop>& stops,
        CanvasEdgeBehavior edge = CanvasEdgeBehavior::Clamp, CanvasAlphaMode alpha = CanvasAlphaMode::Premultiplied);
    CanvasLinearGradientBrush(const CanvasDevice& d, Color from, Color to);
    void PutStart(Vector2 v) const;
    void PutEnd(Vector2 v) const;
    __declspec(property(put = PutStart)) Vector2 StartPoint;
    __declspec(property(put = PutEnd)) Vector2 EndPoint;
};

class CanvasRadialGradientBrush : public CanvasBrush
{
public:
    using CanvasBrush::CanvasBrush;
    CanvasRadialGradientBrush(const CanvasDevice&, const Arr<CanvasGradientStop>& stops,
        CanvasEdgeBehavior edge = CanvasEdgeBehavior::Clamp, CanvasAlphaMode alpha = CanvasAlphaMode::Premultiplied);
    CanvasRadialGradientBrush(const CanvasDevice& d, Color from, Color to);
    void PutCenter(Vector2 v) const;
    void PutOrigin(Vector2 v) const;
    void PutRadiusX(float v) const;
    void PutRadiusY(float v) const;
    __declspec(property(put = PutCenter)) Vector2 Center;
    __declspec(property(put = PutOrigin)) Vector2 OriginOffset;
    __declspec(property(put = PutRadiusX)) float RadiusX;
    __declspec(property(put = PutRadiusY)) float RadiusY;
};

struct ImageImpl;
class CanvasImage
{
public:
    CanvasImage() = default;
    CanvasImage(std::nullptr_t) {}
    void Dispose();
    friend bool operator==(const CanvasImage& b, std::nullptr_t) noexcept { return !b.m_impl; }
    [[nodiscard]] const std::shared_ptr<ImageImpl>& Impl() const noexcept { return m_impl; }

protected:
    std::shared_ptr<ImageImpl> m_impl;
};

class CanvasBitmap : public CanvasImage
{
public:
    using CanvasImage::CanvasImage;
    static CanvasBitmap CreateFromBytes(const CanvasDevice&, const Arr<byte>& bytes, int w, int h,
        DirectXPixelFormat = DirectXPixelFormat::B8G8R8A8UIntNormalized, float dpi = 96.0f,
        CanvasAlphaMode alpha = CanvasAlphaMode::Premultiplied);
    void SetPixelBytes(const Arr<byte>& bytes) const;
    [[nodiscard]] Rect GetBounds() const;
    [[nodiscard]] Visuals::Size GetSize() const;
    [[nodiscard]] float GetDpi() const;
    __declspec(property(get = GetBounds)) Rect Bounds;
    __declspec(property(get = GetSize)) Visuals::Size Size;
    __declspec(property(get = GetDpi)) float Dpi;
};

class CanvasDrawingSession;
class CanvasRenderTarget : public CanvasBitmap
{
public:
    using CanvasBitmap::CanvasBitmap;
    CanvasRenderTarget(const CanvasDevice&, float w, float h, float dpi,
        DirectXPixelFormat = DirectXPixelFormat::B8G8R8A8UIntNormalized,
        CanvasAlphaMode = CanvasAlphaMode::Premultiplied);
    // Draws into a texture made elsewhere, which must be a BGRA render target.
    static CanvasRenderTarget Wrap(ID3D11Texture2D* texture, float dpi);
    [[nodiscard]] CanvasDrawingSession CreateDrawingSession() const;
};

class CanvasImageBrush : public CanvasBrush
{
public:
    using CanvasBrush::CanvasBrush;
    CanvasImageBrush(const CanvasDevice&, const CanvasBitmap& image);
    void PutExtendX(CanvasEdgeBehavior v) const;
    void PutExtendY(CanvasEdgeBehavior v) const;
    void PutInterpolation(CanvasImageInterpolation v) const;
    __declspec(property(put = PutExtendX)) CanvasEdgeBehavior ExtendX;
    __declspec(property(put = PutExtendY)) CanvasEdgeBehavior ExtendY;
    __declspec(property(put = PutInterpolation)) CanvasImageInterpolation Interpolation;
};

struct Matrix5x4
{
    float M11 = 0, M12 = 0, M13 = 0, M14 = 0;
    float M21 = 0, M22 = 0, M23 = 0, M24 = 0;
    float M31 = 0, M32 = 0, M33 = 0, M34 = 0;
    float M41 = 0, M42 = 0, M43 = 0, M44 = 0;
    float M51 = 0, M52 = 0, M53 = 0, M54 = 0;
};

#define XAMP_EFFECT_PROPERTY(Type, Name)        \
    void Put##Name(const Type& v) const;        \
    __declspec(property(put = Put##Name)) Type Name

class GaussianBlurEffect : public CanvasImage
{
public:
    GaussianBlurEffect();
    GaussianBlurEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(float, BlurAmount);
    XAMP_EFFECT_PROPERTY(EffectBorderMode, BorderMode);
    XAMP_EFFECT_PROPERTY(EffectOptimization, Optimization);
};

class BrightnessEffect : public CanvasImage
{
public:
    BrightnessEffect();
    BrightnessEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(Vector2, WhitePoint);
    XAMP_EFFECT_PROPERTY(Vector2, BlackPoint);
};

class ColorMatrixEffect : public CanvasImage
{
public:
    ColorMatrixEffect();
    ColorMatrixEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(Matrix5x4, ColorMatrix);
};

class TurbulenceEffect : public CanvasImage
{
public:
    TurbulenceEffect();
    TurbulenceEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(Vector2, Frequency);
    XAMP_EFFECT_PROPERTY(Vector2, Size);
    XAMP_EFFECT_PROPERTY(int, Octaves);
    XAMP_EFFECT_PROPERTY(int, Seed);
};

class Transform2DEffect : public CanvasImage
{
public:
    Transform2DEffect();
    Transform2DEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(Matrix3x2, TransformMatrix);
};

class BorderEffect : public CanvasImage
{
public:
    BorderEffect();
    BorderEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(CanvasEdgeBehavior, ExtendX);
    XAMP_EFFECT_PROPERTY(CanvasEdgeBehavior, ExtendY);
};

class DisplacementMapEffect : public CanvasImage
{
public:
    DisplacementMapEffect();
    DisplacementMapEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source);
    XAMP_EFFECT_PROPERTY(CanvasImage, Displacement);
    XAMP_EFFECT_PROPERTY(float, Amount);
    XAMP_EFFECT_PROPERTY(EffectChannelSelect, XChannelSelect);
    XAMP_EFFECT_PROPERTY(EffectChannelSelect, YChannelSelect);
};

class ArithmeticCompositeEffect : public CanvasImage
{
public:
    ArithmeticCompositeEffect();
    ArithmeticCompositeEffect(std::nullptr_t) {}
    XAMP_EFFECT_PROPERTY(CanvasImage, Source1);
    XAMP_EFFECT_PROPERTY(CanvasImage, Source2);
    XAMP_EFFECT_PROPERTY(float, MultiplyAmount);
    XAMP_EFFECT_PROPERTY(float, Source1Amount);
    XAMP_EFFECT_PROPERTY(float, Source2Amount);
    XAMP_EFFECT_PROPERTY(float, Offset);
    XAMP_EFFECT_PROPERTY(bool, ClampOutput);
};
#undef XAMP_EFFECT_PROPERTY

struct CanvasStrokeStyle
{
    CanvasCapStyle StartCap = CanvasCapStyle::Flat;
    CanvasCapStyle EndCap = CanvasCapStyle::Flat;
    void Dispose() {}
};

namespace AudioVisualizerBase
{
inline constexpr CanvasStrokeStyle RoundCapStroke{ CanvasCapStyle::Round, CanvasCapStyle::Round };
inline constexpr CanvasStrokeStyle SquareCapStroke{ CanvasCapStyle::Square, CanvasCapStyle::Square };
}

struct CanvasTextFormat
{
    string FontFamily = "Segoe UI";
    float FontSize = 0.0f; // zero until one is made, and then Win2D's 20 unless it says
    XAmp::Visuals::FontWeight FontWeight{ 400 };
    CanvasHorizontalAlignment HorizontalAlignment = CanvasHorizontalAlignment::Left;
    CanvasVerticalAlignment VerticalAlignment = CanvasVerticalAlignment::Top;
    void Dispose() {}
    CanvasTextFormat& operator=(std::nullptr_t) { return *this = CanvasTextFormat{}; }
    friend bool operator==(const CanvasTextFormat& f, std::nullptr_t) noexcept { return f.FontSize == 0.0f; }
};

struct GeometryImpl;
class CanvasPathBuilder
{
public:
    template <class Creator>
    explicit CanvasPathBuilder(const Creator&) : CanvasPathBuilder() {}
    void BeginFigure(float x, float y);
    void BeginFigure(Vector2 v) { BeginFigure(v.X, v.Y); }
    void AddLine(float x, float y);
    void AddLine(Vector2 v) { AddLine(v.X, v.Y); }
    void AddCubicBezier(Vector2 a, Vector2 b, Vector2 end);
    void AddQuadraticBezier(Vector2 a, Vector2 end);
    void AddArc(Vector2 end, float rx, float ry, float angle, CanvasSweepDirection sweep, CanvasArcSize size);
    void EndFigure(CanvasFigureLoop loop);
    void Dispose() { m_impl.reset(); }
    [[nodiscard]] const std::shared_ptr<GeometryImpl>& Impl() const noexcept { return m_impl; }

private:
    CanvasPathBuilder();
    std::shared_ptr<GeometryImpl> m_impl;
};

class CanvasGeometry
{
public:
    CanvasGeometry() = default;
    CanvasGeometry(std::nullptr_t) {}
    static CanvasGeometry CreatePath(const CanvasPathBuilder& builder);
    template <class Creator>
    static CanvasGeometry CreatePolygon(const Creator&, const Arr<Vector2>& points) { return Polygon(points); }
    void Dispose() { m_impl.reset(); }
    friend bool operator==(const CanvasGeometry& g, std::nullptr_t) noexcept { return !g.m_impl; }
    [[nodiscard]] GeometryImpl* Impl() const noexcept { return m_impl.get(); }

private:
    static CanvasGeometry Polygon(const Arr<Vector2>& points);
    std::shared_ptr<GeometryImpl> m_impl;
};

struct SessionImpl;
class CanvasActiveLayer
{
public:
    explicit CanvasActiveLayer(SessionImpl* session) : m_session(session) {}
    ~CanvasActiveLayer();
    CanvasActiveLayer(const CanvasActiveLayer&) = delete;
    CanvasActiveLayer& operator=(const CanvasActiveLayer&) = delete;

private:
    SessionImpl* m_session;
};

class CanvasDrawingSession
{
public:
    explicit CanvasDrawingSession(std::shared_ptr<SessionImpl> impl) : m_impl(std::move(impl)) {}

    void Clear(Color c) const;
    void DrawLine(float x0, float y0, float x1, float y1, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const;
    void DrawLine(Vector2 a, Vector2 b, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const
    {
        DrawLine(a.X, a.Y, b.X, b.Y, c, width, s);
    }
    void DrawLine(float x0, float y0, float x1, float y1, const CanvasBrush& b, float width = 1.0f, CanvasStrokeStyle s = {}) const;
    void DrawLine(Vector2 p, Vector2 q, const CanvasBrush& b, float width = 1.0f, CanvasStrokeStyle s = {}) const
    {
        DrawLine(p.X, p.Y, q.X, q.Y, b, width, s);
    }

    void FillRectangle(float x, float y, float w, float h, Color c) const;
    void FillRectangle(float x, float y, float w, float h, const CanvasBrush& b) const;
    void FillRectangle(const Rect& r, Color c) const { FillRectangle(F(r.X), F(r.Y), F(r.Width), F(r.Height), c); }
    void FillRectangle(const Rect& r, const CanvasBrush& b) const { FillRectangle(F(r.X), F(r.Y), F(r.Width), F(r.Height), b); }
    void DrawRectangle(float x, float y, float w, float h, Color c, float width = 1.0f) const;
    void DrawRectangle(const Rect& r, Color c, float width = 1.0f) const { DrawRectangle(F(r.X), F(r.Y), F(r.Width), F(r.Height), c, width); }
    void FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry, Color c) const;
    void FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry, const CanvasBrush& b) const;
    void DrawRoundedRectangle(float x, float y, float w, float h, float rx, float ry, Color c, float width = 1.0f) const;

    void FillEllipse(float x, float y, float rx, float ry, Color c) const;
    void FillEllipse(float x, float y, float rx, float ry, const CanvasBrush& b) const;
    void FillEllipse(Vector2 p, float rx, float ry, Color c) const { FillEllipse(p.X, p.Y, rx, ry, c); }
    void FillEllipse(Vector2 p, float rx, float ry, const CanvasBrush& b) const { FillEllipse(p.X, p.Y, rx, ry, b); }
    void DrawEllipse(float x, float y, float rx, float ry, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const;
    void FillCircle(float x, float y, float r, Color c) const { FillEllipse(x, y, r, r, c); }
    void FillCircle(float x, float y, float r, const CanvasBrush& b) const { FillEllipse(x, y, r, r, b); }
    void FillCircle(Vector2 p, float r, Color c) const { FillEllipse(p.X, p.Y, r, r, c); }
    void FillCircle(Vector2 p, float r, const CanvasBrush& b) const { FillEllipse(p.X, p.Y, r, r, b); }
    void DrawCircle(float x, float y, float r, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const { DrawEllipse(x, y, r, r, c, width, s); }
    void DrawCircle(Vector2 p, float r, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const { DrawEllipse(p.X, p.Y, r, r, c, width, s); }

    void FillGeometry(const CanvasGeometry& g, Color c) const;
    void FillGeometry(const CanvasGeometry& g, const CanvasBrush& b) const;
    void DrawGeometry(const CanvasGeometry& g, Color c, float width = 1.0f, CanvasStrokeStyle s = {}) const;

    void DrawImage(const CanvasImage& image) const { DrawImage(image, Vector2{}); }
    void DrawImage(const CanvasImage& image, Vector2 at) const;
    void DrawImage(const CanvasImage& image, Vector2 at, const Rect& src, float opacity = 1.0f,
        CanvasImageInterpolation mode = CanvasImageInterpolation::Linear, CanvasComposite composite = CanvasComposite::SourceOver) const;
    void DrawImage(const CanvasImage& image, const Rect& dest, const Rect& src, float opacity = 1.0f,
        CanvasImageInterpolation mode = CanvasImageInterpolation::Linear, CanvasComposite composite = CanvasComposite::SourceOver) const;

    void WriteText(const string& text, float x, float y, Color c, const CanvasTextFormat& format) const;

    [[nodiscard]] CanvasActiveLayer CreateLayer(float opacity, const Rect& clip) const;
    [[nodiscard]] CanvasActiveLayer CreateLayer(float opacity, const CanvasGeometry& clip) const;

    void PutTransform(const Matrix3x2& m) const;
    [[nodiscard]] Matrix3x2 GetTransform() const;
    void PutBlend(CanvasBlend b) const;
    [[nodiscard]] CanvasBlend GetBlend() const;
    [[nodiscard]] float GetDpi() const;
    [[nodiscard]] CanvasDevice GetDevice() const { return CanvasDevice(true); }
    operator CanvasDevice() const { return CanvasDevice(true); }
    __declspec(property(get = GetTransform, put = PutTransform)) Matrix3x2 Transform;
    __declspec(property(get = GetBlend, put = PutBlend)) CanvasBlend Blend;
    __declspec(property(get = GetDpi)) float Dpi;
    __declspec(property(get = GetDevice)) CanvasDevice Device;

private:
    static float F(double v) { return static_cast<float>(v); }
    std::shared_ptr<SessionImpl> m_impl;
};
}
