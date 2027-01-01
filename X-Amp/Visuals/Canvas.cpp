#include "Canvas.h"

#include <d2d1_3.h>
#include <d2d1effects_2.h>
#include <d3d11_1.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <map>

namespace XAmp::Visuals
{
namespace
{
using Microsoft::WRL::ComPtr;

struct CanvasGlobals
{
    ComPtr<ID3D11Device> d3d;
    ComPtr<ID3D11DeviceContext> d3dContext;
    ComPtr<ID2D1Factory1> factory;
    ComPtr<ID2D1Device> device;
    ComPtr<ID2D1DeviceContext> maker;
    ComPtr<IDWriteFactory> write;
    std::array<ComPtr<ID2D1StrokeStyle>, 3> strokes;
    // Contexts that are not drawing at the moment, kept because making one is slow.
    std::vector<ComPtr<ID2D1DeviceContext>> idle;
    std::map<string, ComPtr<IDWriteTextFormat>> formats;
};

CanvasGlobals& G()
{
    static CanvasGlobals globals;
    return globals;
}

D2D1_COLOR_F ToD2D(Color c)
{
    return { c.R / 255.0f, c.G / 255.0f, c.B / 255.0f, c.A / 255.0f };
}
D2D1_POINT_2F ToD2D(Vector2 v) { return { v.X, v.Y }; }
D2D1_MATRIX_3X2_F ToD2D(const Matrix3x2& m) { return D2D1::Matrix3x2F(m.M11, m.M12, m.M21, m.M22, m.M31, m.M32); }
D2D1_RECT_F ToD2D(const Rect& r)
{
    return { static_cast<float>(r.X), static_cast<float>(r.Y), static_cast<float>(r.X + r.Width), static_cast<float>(r.Y + r.Height) };
}
D2D1_EXTEND_MODE ToD2D(CanvasEdgeBehavior e)
{
    return e == CanvasEdgeBehavior::Wrap ? D2D1_EXTEND_MODE_WRAP
        : e == CanvasEdgeBehavior::Mirror ? D2D1_EXTEND_MODE_MIRROR : D2D1_EXTEND_MODE_CLAMP;
}
D2D1_INTERPOLATION_MODE ToD2D(CanvasImageInterpolation i)
{
    return i == CanvasImageInterpolation::NearestNeighbor ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR
        : i == CanvasImageInterpolation::Cubic ? D2D1_INTERPOLATION_MODE_CUBIC : D2D1_INTERPOLATION_MODE_LINEAR;
}

ID2D1StrokeStyle* StrokeFor(CanvasStrokeStyle s)
{
    auto& style = G().strokes[static_cast<std::size_t>(s.StartCap)];
    if (s.StartCap == CanvasCapStyle::Flat)
        return nullptr;
    if (!style)
    {
        const auto cap = s.StartCap == CanvasCapStyle::Round ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_SQUARE;
        G().factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(cap, cap), nullptr, 0, &style);
    }
    return style.Get();
}
}

struct ImageImpl
{
    virtual ~ImageImpl() = default;
    virtual ID2D1Image* Image() = 0;
    virtual ID2D1Bitmap1* Bitmap() { return nullptr; }
};

struct BitmapImpl final : ImageImpl
{
    ComPtr<ID2D1Bitmap1> bitmap;
    ID2D1Image* Image() override { return bitmap.Get(); }
    ID2D1Bitmap1* Bitmap() override { return bitmap.Get(); }
};

struct EffectImpl final : ImageImpl
{
    explicit EffectImpl(REFCLSID id)
    {
        if (G().maker)
            G().maker->CreateEffect(id, &effect);
    }
    void SetInput(UINT32 i, const CanvasImage& image)
    {
        sources[i] = image.Impl();
        if (!effect)
            return;
        // An effect taken as an input follows its source, as it is wired to that and not to what it gives now.
        if (auto* from = dynamic_cast<EffectImpl*>(image.Impl().get()))
            effect->SetInputEffect(i, from->effect.Get());
        else if (ID2D1Bitmap1* bitmap = image.Impl() ? image.Impl()->Bitmap() : nullptr)
        {
            // Effects count a bitmap's pixels and not its DPI; Win2D makes up for that in the same way.
            float dpi = 96.0f;
            bitmap->GetDpi(&dpi, &dpi);
            ComPtr<ID2D1Effect>& fitted = fits[i];
            if (!fitted && FAILED(G().maker->CreateEffect(CLSID_D2D1DpiCompensation, &fitted)))
            {
                effect->SetInput(i, bitmap);
                return;
            }
            fitted->SetInput(0, bitmap);
            fitted->SetValue(D2D1_DPICOMPENSATION_PROP_INTERPOLATION_MODE, D2D1_DPICOMPENSATION_INTERPOLATION_MODE_LINEAR);
            fitted->SetValue(D2D1_DPICOMPENSATION_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
            fitted->SetValue(D2D1_DPICOMPENSATION_PROP_INPUT_DPI, D2D1_VECTOR_2F{ dpi, dpi });
            effect->SetInputEffect(i, fitted.Get());
        }
        else
            effect->SetInput(i, nullptr);
    }
    template <class T>
    void Set(UINT32 index, const T& v)
    {
        if (effect)
            effect->SetValue(index, v);
    }
    ID2D1Image* Image() override
    {
        output.Reset();
        if (effect)
            effect->GetOutput(&output);
        return output.Get();
    }
    ComPtr<ID2D1Effect> effect;
    ComPtr<ID2D1Image> output;
    std::array<std::shared_ptr<ImageImpl>, 2> sources;
    std::array<ComPtr<ID2D1Effect>, 2> fits;
};

enum class BrushKind { Solid, Linear, Radial, Image };
struct BrushImpl
{
    BrushKind kind = BrushKind::Solid;
    ComPtr<ID2D1Brush> brush;
    std::shared_ptr<ImageImpl> image;
    float opacity = 1.0f;
    Matrix3x2 transform;

    template <class T>
    T* As() const { return static_cast<T*>(brush.Get()); }
};

struct GeometryImpl
{
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
};

struct SessionImpl
{
    ComPtr<ID2D1DeviceContext> dc;
    ComPtr<ID2D1SolidColorBrush> solid;
    std::shared_ptr<ImageImpl> target;
    bool antialiased = true;

    ID2D1SolidColorBrush* Solid(Color c) const
    {
        solid->SetColor(ToD2D(c));
        return solid.Get();
    }
    ~SessionImpl()
    {
        dc->EndDraw();
        dc->SetTarget(nullptr);
        G().idle.push_back(dc);
    }
};

bool OpenCanvas(ID3D11Device* device, std::string& error)
{
    CloseCanvas();
    auto& g = G();
    const auto fail = [&](const char* what, HRESULT hr)
    {
        char text[128]{};
        std::snprintf(text, sizeof(text), "%s failed (0x%08X)", what, static_cast<unsigned>(hr));
        error = text;
        CloseCanvas();
        return false;
    };

    g.d3d = device;
    device->GetImmediateContext(&g.d3dContext);
    HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(g.factory.GetAddressOf()));
    if (FAILED(hr))
        return fail("D2D1CreateFactory", hr);
    ComPtr<IDXGIDevice> dxgi;
    hr = device->QueryInterface(IID_PPV_ARGS(&dxgi));
    if (FAILED(hr))
        return fail("IDXGIDevice", hr);
    hr = g.factory->CreateDevice(dxgi.Get(), &g.device);
    if (FAILED(hr))
        return fail("ID2D1Factory1::CreateDevice", hr);
    hr = g.device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g.maker);
    if (FAILED(hr))
        return fail("CreateDeviceContext", hr);
    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g.write.GetAddressOf()));
    if (FAILED(hr))
        return fail("DWriteCreateFactory", hr);
    return true;
}

void CloseCanvas()
{
    G() = {};
}

ID3D11Device* CanvasD3D() { return G().d3d.Get(); }
ID3D11DeviceContext* CanvasD3DContext() { return G().d3dContext.Get(); }

// Brushes

void CanvasBrush::PutOpacity(float v) const
{
    m_impl->opacity = v;
    m_impl->brush->SetOpacity(v);
}
float CanvasBrush::GetOpacity() const { return m_impl->opacity; }
void CanvasBrush::PutTransform(const Matrix3x2& v) const
{
    m_impl->transform = v;
    m_impl->brush->SetTransform(ToD2D(v));
}
Matrix3x2 CanvasBrush::GetTransform() const { return m_impl->transform; }

CanvasSolidColorBrush::CanvasSolidColorBrush(const CanvasDevice&, XAmp::Visuals::Color color)
{
    m_impl = std::make_shared<BrushImpl>();
    ComPtr<ID2D1SolidColorBrush> made;
    G().maker->CreateSolidColorBrush(ToD2D(color), &made);
    m_impl->brush = made;
}
void CanvasSolidColorBrush::PutColor(XAmp::Visuals::Color c) const { m_impl->As<ID2D1SolidColorBrush>()->SetColor(ToD2D(c)); }

static ComPtr<ID2D1GradientStopCollection1> StopsOf(const Arr<CanvasGradientStop>& stops, CanvasEdgeBehavior edge, CanvasAlphaMode alpha)
{
    std::vector<D2D1_GRADIENT_STOP> out;
    out.reserve(static_cast<std::size_t>(stops.Length));
    for (const CanvasGradientStop& s : stops)
        out.push_back({ s.Position, ToD2D(s.Color) });
    ComPtr<ID2D1GradientStopCollection1> made;
    G().maker->CreateGradientStopCollection(out.data(), static_cast<UINT32>(out.size()),
        D2D1_COLOR_SPACE_SRGB, D2D1_COLOR_SPACE_SRGB, D2D1_BUFFER_PRECISION_8BPC_UNORM, ToD2D(edge),
        alpha == CanvasAlphaMode::Straight ? D2D1_COLOR_INTERPOLATION_MODE_STRAIGHT : D2D1_COLOR_INTERPOLATION_MODE_PREMULTIPLIED,
        &made);
    return made;
}

CanvasLinearGradientBrush::CanvasLinearGradientBrush(const CanvasDevice&, const Arr<CanvasGradientStop>& stops, CanvasEdgeBehavior edge, CanvasAlphaMode alpha)
{
    m_impl = std::make_shared<BrushImpl>();
    m_impl->kind = BrushKind::Linear;
    ComPtr<ID2D1LinearGradientBrush> made;
    G().maker->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({ 0, 0 }, { 0, 0 }), StopsOf(stops, edge, alpha).Get(), &made);
    m_impl->brush = made;
}
CanvasLinearGradientBrush::CanvasLinearGradientBrush(const CanvasDevice& d, Color from, Color to)
    : CanvasLinearGradientBrush(d, Arr<CanvasGradientStop>{ { 0.0f, from }, { 1.0f, to } })
{
}
void CanvasLinearGradientBrush::PutStart(Vector2 v) const { m_impl->As<ID2D1LinearGradientBrush>()->SetStartPoint(ToD2D(v)); }
void CanvasLinearGradientBrush::PutEnd(Vector2 v) const { m_impl->As<ID2D1LinearGradientBrush>()->SetEndPoint(ToD2D(v)); }

CanvasRadialGradientBrush::CanvasRadialGradientBrush(const CanvasDevice&, const Arr<CanvasGradientStop>& stops, CanvasEdgeBehavior edge, CanvasAlphaMode alpha)
{
    m_impl = std::make_shared<BrushImpl>();
    m_impl->kind = BrushKind::Radial;
    ComPtr<ID2D1RadialGradientBrush> made;
    G().maker->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({ 0, 0 }, { 0, 0 }, 0, 0), StopsOf(stops, edge, alpha).Get(), &made);
    m_impl->brush = made;
}
CanvasRadialGradientBrush::CanvasRadialGradientBrush(const CanvasDevice& d, Color from, Color to)
    : CanvasRadialGradientBrush(d, Arr<CanvasGradientStop>{ { 0.0f, from }, { 1.0f, to } })
{
}
void CanvasRadialGradientBrush::PutCenter(Vector2 v) const { m_impl->As<ID2D1RadialGradientBrush>()->SetCenter(ToD2D(v)); }
void CanvasRadialGradientBrush::PutOrigin(Vector2 v) const { m_impl->As<ID2D1RadialGradientBrush>()->SetGradientOriginOffset(ToD2D(v)); }
void CanvasRadialGradientBrush::PutRadiusX(float v) const { m_impl->As<ID2D1RadialGradientBrush>()->SetRadiusX(v); }
void CanvasRadialGradientBrush::PutRadiusY(float v) const { m_impl->As<ID2D1RadialGradientBrush>()->SetRadiusY(v); }

CanvasImageBrush::CanvasImageBrush(const CanvasDevice&, const CanvasBitmap& image)
{
    m_impl = std::make_shared<BrushImpl>();
    m_impl->kind = BrushKind::Image;
    m_impl->image = image.Impl();
    ComPtr<ID2D1BitmapBrush1> made;
    G().maker->CreateBitmapBrush(image.Impl()->Bitmap(), &made);
    m_impl->brush = made;
}
void CanvasImageBrush::PutExtendX(CanvasEdgeBehavior v) const { m_impl->As<ID2D1BitmapBrush1>()->SetExtendModeX(ToD2D(v)); }
void CanvasImageBrush::PutExtendY(CanvasEdgeBehavior v) const { m_impl->As<ID2D1BitmapBrush1>()->SetExtendModeY(ToD2D(v)); }
void CanvasImageBrush::PutInterpolation(CanvasImageInterpolation v) const { m_impl->As<ID2D1BitmapBrush1>()->SetInterpolationMode1(ToD2D(v)); }

// Images

void CanvasImage::Dispose() { m_impl.reset(); }

CanvasBitmap CanvasBitmap::CreateFromBytes(const CanvasDevice&, const Arr<byte>& bytes, int w, int h, DirectXPixelFormat, float dpi, CanvasAlphaMode alpha)
{
    auto made = std::make_shared<BitmapImpl>();
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, alpha == CanvasAlphaMode::Ignore ? D2D1_ALPHA_MODE_IGNORE : D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi, dpi);
    G().maker->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(w), static_cast<UINT32>(h)), bytes.Data(),
        static_cast<UINT32>(w) * 4u, props, &made->bitmap);
    CanvasBitmap out;
    out.m_impl = made;
    return out;
}
void CanvasBitmap::SetPixelBytes(const Arr<byte>& bytes) const
{
    ID2D1Bitmap1* b = m_impl->Bitmap();
    b->CopyFromMemory(nullptr, bytes.Data(), b->GetPixelSize().width * 4u);
}
Rect CanvasBitmap::GetBounds() const
{
    const auto s = GetSize();
    return { 0, 0, s.Width, s.Height };
}
Visuals::Size CanvasBitmap::GetSize() const
{
    const auto s = m_impl->Bitmap()->GetSize();
    return { s.width, s.height };
}
float CanvasBitmap::GetDpi() const
{
    float x = 96.0f;
    float y = 96.0f;
    m_impl->Bitmap()->GetDpi(&x, &y);
    return x;
}

CanvasRenderTarget::CanvasRenderTarget(const CanvasDevice&, float w, float h, float dpi, DirectXPixelFormat, CanvasAlphaMode)
{
    auto made = std::make_shared<BitmapImpl>();
    const auto pixels = [dpi](float dips) { return static_cast<UINT32>(std::max(1.0f, std::floor(dips * dpi / 96.0f + 0.5f))); };
    G().maker->CreateBitmap(D2D1::SizeU(pixels(w), pixels(h)), nullptr, 0,
        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi),
        &made->bitmap);
    m_impl = made;
    const auto session = CreateDrawingSession();
    session.Clear(Colors::Transparent);
}

CanvasRenderTarget CanvasRenderTarget::Wrap(ID3D11Texture2D* texture, float dpi)
{
    auto made = std::make_shared<BitmapImpl>();
    ComPtr<IDXGISurface> surface;
    texture->QueryInterface(IID_PPV_ARGS(&surface));
    G().maker->CreateBitmapFromDxgiSurface(surface.Get(),
        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi),
        &made->bitmap);
    CanvasRenderTarget out;
    if (made->bitmap)
        out.m_impl = made;
    return out;
}

CanvasDrawingSession CanvasRenderTarget::CreateDrawingSession() const
{
    auto s = std::make_shared<SessionImpl>();
    auto& g = G();
    if (g.idle.empty())
    {
        g.device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &s->dc);
    }
    else
    {
        s->dc = g.idle.back();
        g.idle.pop_back();
    }
    s->target = m_impl;
    s->dc->SetTarget(m_impl->Bitmap());
    const float dpi = GetDpi();
    s->dc->SetDpi(dpi, dpi);
    s->dc->SetTransform(D2D1::Matrix3x2F::Identity());
    s->dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    s->dc->CreateSolidColorBrush(D2D1::ColorF(0), &s->solid);
    s->dc->BeginDraw();
    return CanvasDrawingSession(std::move(s));
}

// Effects

#define XAMP_EFFECT(Type, Id) Type::Type() { m_impl = std::make_shared<EffectImpl>(Id); }
#define XAMP_SET(Type, Name, Arg, Index, Value) \
    void Type::Put##Name(const Arg& v) const { static_cast<EffectImpl*>(m_impl.get())->Set(Index, Value); }
#define XAMP_INPUT(Type, Name, Index) \
    void Type::Put##Name(const CanvasImage& v) const { static_cast<EffectImpl*>(m_impl.get())->SetInput(Index, v); }

XAMP_EFFECT(GaussianBlurEffect, CLSID_D2D1GaussianBlur)
XAMP_INPUT(GaussianBlurEffect, Source, 0)
XAMP_SET(GaussianBlurEffect, BlurAmount, float, D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, v)
XAMP_SET(GaussianBlurEffect, BorderMode, EffectBorderMode, D2D1_GAUSSIANBLUR_PROP_BORDER_MODE,
    (v == EffectBorderMode::Hard ? D2D1_BORDER_MODE_HARD : D2D1_BORDER_MODE_SOFT))
XAMP_SET(GaussianBlurEffect, Optimization, EffectOptimization, D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
    static_cast<D2D1_GAUSSIANBLUR_OPTIMIZATION>(static_cast<int>(v)))

XAMP_EFFECT(BrightnessEffect, CLSID_D2D1Brightness)
XAMP_INPUT(BrightnessEffect, Source, 0)
XAMP_SET(BrightnessEffect, WhitePoint, Vector2, D2D1_BRIGHTNESS_PROP_WHITE_POINT, (D2D1_VECTOR_2F{ v.X, v.Y }))
XAMP_SET(BrightnessEffect, BlackPoint, Vector2, D2D1_BRIGHTNESS_PROP_BLACK_POINT, (D2D1_VECTOR_2F{ v.X, v.Y }))

XAMP_EFFECT(ColorMatrixEffect, CLSID_D2D1ColorMatrix)
XAMP_INPUT(ColorMatrixEffect, Source, 0)
XAMP_SET(ColorMatrixEffect, ColorMatrix, Matrix5x4, D2D1_COLORMATRIX_PROP_COLOR_MATRIX,
    (D2D1::Matrix5x4F(v.M11, v.M12, v.M13, v.M14, v.M21, v.M22, v.M23, v.M24, v.M31, v.M32, v.M33, v.M34,
        v.M41, v.M42, v.M43, v.M44, v.M51, v.M52, v.M53, v.M54)))

XAMP_EFFECT(TurbulenceEffect, CLSID_D2D1Turbulence)
XAMP_SET(TurbulenceEffect, Frequency, Vector2, D2D1_TURBULENCE_PROP_BASE_FREQUENCY, (D2D1_VECTOR_2F{ v.X, v.Y }))
XAMP_SET(TurbulenceEffect, Size, Vector2, D2D1_TURBULENCE_PROP_SIZE, (D2D1_VECTOR_2F{ v.X, v.Y }))
XAMP_SET(TurbulenceEffect, Octaves, int, D2D1_TURBULENCE_PROP_NUM_OCTAVES, static_cast<UINT32>(v))
XAMP_SET(TurbulenceEffect, Seed, int, D2D1_TURBULENCE_PROP_SEED, static_cast<UINT32>(v))

XAMP_EFFECT(Transform2DEffect, CLSID_D2D12DAffineTransform)
XAMP_INPUT(Transform2DEffect, Source, 0)
XAMP_SET(Transform2DEffect, TransformMatrix, Matrix3x2, D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX, ToD2D(v))

XAMP_EFFECT(BorderEffect, CLSID_D2D1Border)
XAMP_INPUT(BorderEffect, Source, 0)
XAMP_SET(BorderEffect, ExtendX, CanvasEdgeBehavior, D2D1_BORDER_PROP_EDGE_MODE_X, static_cast<D2D1_BORDER_EDGE_MODE>(static_cast<int>(v)))
XAMP_SET(BorderEffect, ExtendY, CanvasEdgeBehavior, D2D1_BORDER_PROP_EDGE_MODE_Y, static_cast<D2D1_BORDER_EDGE_MODE>(static_cast<int>(v)))

XAMP_EFFECT(DisplacementMapEffect, CLSID_D2D1DisplacementMap)
XAMP_INPUT(DisplacementMapEffect, Source, 0)
XAMP_INPUT(DisplacementMapEffect, Displacement, 1)
XAMP_SET(DisplacementMapEffect, Amount, float, D2D1_DISPLACEMENTMAP_PROP_SCALE, v)
XAMP_SET(DisplacementMapEffect, XChannelSelect, EffectChannelSelect, D2D1_DISPLACEMENTMAP_PROP_X_CHANNEL_SELECT,
    static_cast<D2D1_CHANNEL_SELECTOR>(static_cast<int>(v)))
XAMP_SET(DisplacementMapEffect, YChannelSelect, EffectChannelSelect, D2D1_DISPLACEMENTMAP_PROP_Y_CHANNEL_SELECT,
    static_cast<D2D1_CHANNEL_SELECTOR>(static_cast<int>(v)))

ArithmeticCompositeEffect::ArithmeticCompositeEffect()
{
    m_impl = std::make_shared<EffectImpl>(CLSID_D2D1ArithmeticComposite);
}
XAMP_INPUT(ArithmeticCompositeEffect, Source1, 0)
XAMP_INPUT(ArithmeticCompositeEffect, Source2, 1)
static void SetCoefficient(ImageImpl* impl, int which, float v)
{
    auto* e = static_cast<EffectImpl*>(impl);
    if (!e->effect)
        return;
    auto c = e->effect->GetValue<D2D1_VECTOR_4F>(D2D1_ARITHMETICCOMPOSITE_PROP_COEFFICIENTS);
    (&c.x)[which] = v;
    e->effect->SetValue(D2D1_ARITHMETICCOMPOSITE_PROP_COEFFICIENTS, c);
}
void ArithmeticCompositeEffect::PutMultiplyAmount(const float& v) const { SetCoefficient(m_impl.get(), 0, v); }
void ArithmeticCompositeEffect::PutSource1Amount(const float& v) const { SetCoefficient(m_impl.get(), 1, v); }
void ArithmeticCompositeEffect::PutSource2Amount(const float& v) const { SetCoefficient(m_impl.get(), 2, v); }
void ArithmeticCompositeEffect::PutOffset(const float& v) const { SetCoefficient(m_impl.get(), 3, v); }
XAMP_SET(ArithmeticCompositeEffect, ClampOutput, bool, D2D1_ARITHMETICCOMPOSITE_PROP_CLAMP_OUTPUT, static_cast<BOOL>(v))
#undef XAMP_EFFECT
#undef XAMP_SET
#undef XAMP_INPUT

// Geometry

CanvasPathBuilder::CanvasPathBuilder() : m_impl(std::make_shared<GeometryImpl>())
{
    G().factory->CreatePathGeometry(&m_impl->path);
    m_impl->path->Open(&m_impl->sink);
}
void CanvasPathBuilder::BeginFigure(float x, float y) { m_impl->sink->BeginFigure({ x, y }, D2D1_FIGURE_BEGIN_FILLED); }
void CanvasPathBuilder::AddLine(float x, float y) { m_impl->sink->AddLine({ x, y }); }
void CanvasPathBuilder::AddCubicBezier(Vector2 a, Vector2 b, Vector2 end) { m_impl->sink->AddBezier({ ToD2D(a), ToD2D(b), ToD2D(end) }); }
void CanvasPathBuilder::AddQuadraticBezier(Vector2 a, Vector2 end) { m_impl->sink->AddQuadraticBezier({ ToD2D(a), ToD2D(end) }); }
void CanvasPathBuilder::AddArc(Vector2 end, float rx, float ry, float angle, CanvasSweepDirection sweep, CanvasArcSize size)
{
    m_impl->sink->AddArc({ ToD2D(end), { rx, ry }, angle * 57.29577951f,
        sweep == CanvasSweepDirection::Clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
        size == CanvasArcSize::Large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL });
}
void CanvasPathBuilder::EndFigure(CanvasFigureLoop loop)
{
    m_impl->sink->EndFigure(loop == CanvasFigureLoop::Closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
}

CanvasGeometry CanvasGeometry::CreatePath(const CanvasPathBuilder& builder)
{
    CanvasGeometry out;
    builder.Impl()->sink->Close();
    builder.Impl()->sink.Reset();
    out.m_impl = builder.Impl();
    return out;
}
CanvasGeometry CanvasGeometry::Polygon(const Arr<Vector2>& points)
{
    CanvasPathBuilder builder(0);
    if (points.Length > 0)
    {
        builder.BeginFigure(points[0]);
        for (int i = 1; i < points.Length; ++i)
            builder.AddLine(points[i]);
        builder.EndFigure(CanvasFigureLoop::Closed);
    }
    return CreatePath(builder);
}

// Drawing

CanvasActiveLayer::~CanvasActiveLayer() { m_session->dc->PopLayer(); }

void CanvasDrawingSession::Clear(Color c) const
{
    const float a = c.A / 255.0f;
    // Direct2D premultiplies what it is given, so a clear to transparent is plain zero.
    m_impl->dc->Clear(a == 0.0f ? D2D1_COLOR_F{ 0, 0, 0, 0 } : ToD2D(c));
}
void CanvasDrawingSession::DrawLine(float x0, float y0, float x1, float y1, Color c, float width, CanvasStrokeStyle s) const
{
    m_impl->dc->DrawLine({ x0, y0 }, { x1, y1 }, m_impl->Solid(c), width, StrokeFor(s));
}
void CanvasDrawingSession::DrawLine(float x0, float y0, float x1, float y1, const CanvasBrush& b, float width, CanvasStrokeStyle s) const
{
    m_impl->dc->DrawLine({ x0, y0 }, { x1, y1 }, b.Impl()->brush.Get(), width, StrokeFor(s));
}
void CanvasDrawingSession::FillRectangle(float x, float y, float w, float h, Color c) const
{
    m_impl->dc->FillRectangle({ x, y, x + w, y + h }, m_impl->Solid(c));
}
void CanvasDrawingSession::FillRectangle(float x, float y, float w, float h, const CanvasBrush& b) const
{
    m_impl->dc->FillRectangle({ x, y, x + w, y + h }, b.Impl()->brush.Get());
}
void CanvasDrawingSession::DrawRectangle(float x, float y, float w, float h, Color c, float width) const
{
    m_impl->dc->DrawRectangle({ x, y, x + w, y + h }, m_impl->Solid(c), width);
}
void CanvasDrawingSession::FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry, Color c) const
{
    m_impl->dc->FillRoundedRectangle({ { x, y, x + w, y + h }, rx, ry }, m_impl->Solid(c));
}
void CanvasDrawingSession::FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry, const CanvasBrush& b) const
{
    m_impl->dc->FillRoundedRectangle({ { x, y, x + w, y + h }, rx, ry }, b.Impl()->brush.Get());
}
void CanvasDrawingSession::DrawRoundedRectangle(float x, float y, float w, float h, float rx, float ry, Color c, float width) const
{
    m_impl->dc->DrawRoundedRectangle({ { x, y, x + w, y + h }, rx, ry }, m_impl->Solid(c), width);
}
void CanvasDrawingSession::FillEllipse(float x, float y, float rx, float ry, Color c) const
{
    m_impl->dc->FillEllipse({ { x, y }, rx, ry }, m_impl->Solid(c));
}
void CanvasDrawingSession::FillEllipse(float x, float y, float rx, float ry, const CanvasBrush& b) const
{
    m_impl->dc->FillEllipse({ { x, y }, rx, ry }, b.Impl()->brush.Get());
}
void CanvasDrawingSession::DrawEllipse(float x, float y, float rx, float ry, Color c, float width, CanvasStrokeStyle s) const
{
    m_impl->dc->DrawEllipse({ { x, y }, rx, ry }, m_impl->Solid(c), width, StrokeFor(s));
}
void CanvasDrawingSession::FillGeometry(const CanvasGeometry& g, Color c) const
{
    m_impl->dc->FillGeometry(g.Impl()->path.Get(), m_impl->Solid(c));
}
void CanvasDrawingSession::FillGeometry(const CanvasGeometry& g, const CanvasBrush& b) const
{
    m_impl->dc->FillGeometry(g.Impl()->path.Get(), b.Impl()->brush.Get());
}
void CanvasDrawingSession::DrawGeometry(const CanvasGeometry& g, Color c, float width, CanvasStrokeStyle s) const
{
    m_impl->dc->DrawGeometry(g.Impl()->path.Get(), m_impl->Solid(c), width, StrokeFor(s));
}

void CanvasDrawingSession::DrawImage(const CanvasImage& image, Vector2 at) const
{
    if (!image.Impl())
        return;
    if (ID2D1Bitmap1* b = image.Impl()->Bitmap())
    {
        const auto s = b->GetSize();
        const D2D1_RECT_F dest{ at.X, at.Y, at.X + s.width, at.Y + s.height };
        m_impl->dc->DrawBitmap(b, &dest, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, nullptr, nullptr);
        return;
    }
    if (ID2D1Image* i = image.Impl()->Image())
        m_impl->dc->DrawImage(i, D2D1_POINT_2F{ at.X, at.Y }, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_OVER);
}
void CanvasDrawingSession::DrawImage(const CanvasImage& image, Vector2 at, const Rect& src, float opacity, CanvasImageInterpolation mode, CanvasComposite composite) const
{
    DrawImage(image, Rect(at.X, at.Y, src.Width, src.Height), src, opacity, mode, composite);
}
void CanvasDrawingSession::DrawImage(const CanvasImage& image, const Rect& dest, const Rect& src, float opacity, CanvasImageInterpolation mode, CanvasComposite composite) const
{
    if (!image.Impl() || dest.Width == 0.0 || dest.Height == 0.0 || src.Width == 0.0 || src.Height == 0.0)
        return;
    auto* dc = m_impl->dc.Get();
    const D2D1_RECT_F from = ToD2D(src);
    const auto before = dc->GetPrimitiveBlend();
    if (composite == CanvasComposite::Add)
        dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);
    if (ID2D1Bitmap1* b = image.Impl()->Bitmap())
    {
        const D2D1_RECT_F to = ToD2D(dest);
        dc->DrawBitmap(b, &to, opacity, ToD2D(mode), &from, nullptr);
    }
    else if (ID2D1Image* i = image.Impl()->Image())
    {
        // An effect has no size of its own to stretch: it is drawn through a brush that stretches it.
        ComPtr<ID2D1ImageBrush> brush;
        dc->CreateImageBrush(i, D2D1::ImageBrushProperties(from, D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, ToD2D(mode)),
            D2D1::BrushProperties(opacity), &brush);
        const auto sx = static_cast<float>(dest.Width / src.Width);
        const auto sy = static_cast<float>(dest.Height / src.Height);
        brush->SetTransform(D2D1::Matrix3x2F(sx, 0, 0, sy, static_cast<float>(dest.X), static_cast<float>(dest.Y)));
        dc->FillRectangle(ToD2D(dest), brush.Get());
    }
    dc->SetPrimitiveBlend(before);
}

void CanvasDrawingSession::WriteText(const string& text, float x, float y, Color c, const CanvasTextFormat& f) const
{
    auto& g = G();
    const string key = f.FontFamily + "|" + std::to_string(f.FontSize) + "|" + std::to_string(f.FontWeight.Weight) + "|" +
        std::to_string(static_cast<int>(f.HorizontalAlignment)) + std::to_string(static_cast<int>(f.VerticalAlignment));
    auto& format = g.formats[key];
    if (!format)
    {
        const std::wstring family(f.FontFamily.begin(), f.FontFamily.end());
        g.write->CreateTextFormat(family.c_str(), nullptr, static_cast<DWRITE_FONT_WEIGHT>(f.FontWeight.Weight),
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, f.FontSize, L"en-us", &format);
        if (!format)
            return;
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        format->SetTextAlignment(f.HorizontalAlignment == CanvasHorizontalAlignment::Center ? DWRITE_TEXT_ALIGNMENT_CENTER
            : f.HorizontalAlignment == CanvasHorizontalAlignment::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        format->SetParagraphAlignment(f.VerticalAlignment == CanvasVerticalAlignment::Center ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
            : f.VerticalAlignment == CanvasVerticalAlignment::Bottom ? DWRITE_PARAGRAPH_ALIGNMENT_FAR : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    }
    const std::wstring wide(text.begin(), text.end());
    m_impl->dc->DrawText(wide.c_str(), static_cast<UINT32>(wide.size()), format.Get(), D2D1_RECT_F{ x, y, x, y }, m_impl->Solid(c));
}

CanvasActiveLayer CanvasDrawingSession::CreateLayer(float opacity, const Rect& clip) const
{
    m_impl->dc->PushLayer(D2D1::LayerParameters1(ToD2D(clip), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
        D2D1::IdentityMatrix(), opacity), nullptr);
    return CanvasActiveLayer(m_impl.get());
}
CanvasActiveLayer CanvasDrawingSession::CreateLayer(float opacity, const CanvasGeometry& clip) const
{
    m_impl->dc->PushLayer(D2D1::LayerParameters1(D2D1::InfiniteRect(), clip.Impl()->path.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
        D2D1::IdentityMatrix(), opacity), nullptr);
    return CanvasActiveLayer(m_impl.get());
}

void CanvasDrawingSession::PutTransform(const Matrix3x2& m) const { m_impl->dc->SetTransform(ToD2D(m)); }
Matrix3x2 CanvasDrawingSession::GetTransform() const
{
    D2D1_MATRIX_3X2_F m{};
    m_impl->dc->GetTransform(&m);
    return { m._11, m._12, m._21, m._22, m._31, m._32 };
}
void CanvasDrawingSession::PutBlend(CanvasBlend b) const
{
    m_impl->dc->SetPrimitiveBlend(b == CanvasBlend::Add ? D2D1_PRIMITIVE_BLEND_ADD
        : b == CanvasBlend::Copy ? D2D1_PRIMITIVE_BLEND_COPY : D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
}
CanvasBlend CanvasDrawingSession::GetBlend() const
{
    const auto b = m_impl->dc->GetPrimitiveBlend();
    return b == D2D1_PRIMITIVE_BLEND_ADD ? CanvasBlend::Add : b == D2D1_PRIMITIVE_BLEND_COPY ? CanvasBlend::Copy : CanvasBlend::SourceOver;
}
float CanvasDrawingSession::GetDpi() const
{
    float x = 96.0f;
    float y = 96.0f;
    m_impl->dc->GetDpi(&x, &y);
    return x;
}
}
