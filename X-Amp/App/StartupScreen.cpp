#include "StartupScreen.h"

#include <d3d11.h>
#include <algorithm>
#include <iterator>

namespace XAmp
{
StartupScreen::StartupScreen(const winrt::Windows::UI::Core::CoreWindow& window)
{
    winrt::com_ptr<ID3D11Device> device;
    constexpr D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, featureLevels, static_cast<UINT>(std::size(featureLevels)),
        D3D11_SDK_VERSION, device.put(), nullptr, nullptr));

    winrt::com_ptr<IDXGIAdapter> adapter;
    winrt::check_hresult(device.as<IDXGIDevice>()->GetAdapter(adapter.put()));
    winrt::com_ptr<IDXGIFactory2> factory;
    winrt::check_hresult(adapter->GetParent(__uuidof(IDXGIFactory2), factory.put_void()));

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    winrt::check_hresult(factory->CreateSwapChainForCoreWindow(device.get(),
        reinterpret_cast<IUnknown*>(winrt::get_abi(window)), &desc, nullptr, m_swapChain.put()));
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_d2d.put()));
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(m_fonts.put())));
}

void StartupScreen::Resize(UINT width, UINT height)
{
    m_target = nullptr;
    winrt::check_hresult(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0));
    winrt::com_ptr<IDXGISurface> surface;
    winrt::check_hresult(m_swapChain->GetBuffer(0, __uuidof(IDXGISurface), surface.put_void()));
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
    winrt::check_hresult(m_d2d->CreateDxgiSurfaceRenderTarget(surface.get(), properties, m_target.put()));
    m_width = width;
    m_height = height;
}

HRESULT StartupScreen::Draw(UINT width, UINT height)
{
    if (!m_target || width != m_width || height != m_height)
        Resize(width, height);

    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float scale = std::min(w / 1280.0f, h / 720.0f);
    winrt::com_ptr<ID2D1SolidColorBrush> brush;
    winrt::check_hresult(m_target->CreateSolidColorBrush(D2D1::ColorF(0xC5FF53), brush.put()));

    const auto drawText = [&](const wchar_t* text, UINT length, float size, float y, UINT32 color)
    {
        winrt::com_ptr<IDWriteTextFormat> format;
        winrt::check_hresult(m_fonts->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * scale, L"en-us", format.put()));
        winrt::check_hresult(format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER));
        brush->SetColor(D2D1::ColorF(color));
        m_target->DrawText(text, length, format.get(), D2D1::RectF(w * 0.1f, y, w * 0.9f, h), brush.get());
    };

    constexpr wchar_t brand[] = L"X-AMP";
    constexpr wchar_t greeting[] = L"Hello, world!";
    m_target->BeginDraw();
    m_target->Clear(D2D1::ColorF(0x101820));
    drawText(brand, std::size(brand) - 1, 32.0f, h / 2.0f - 76.0f * scale, 0xC5FF53);
    drawText(greeting, std::size(greeting) - 1, 72.0f, h / 2.0f - 34.0f * scale, 0xF5FAFF);
    const HRESULT result = m_target->EndDraw();
    return FAILED(result) ? result : m_swapChain->Present(1, 0);
}
}
