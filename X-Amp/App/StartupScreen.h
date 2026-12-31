#pragma once

#include <d2d1.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <winrt/Windows.UI.Core.h>

namespace XAmp
{
class StartupScreen
{
public:
    explicit StartupScreen(const winrt::Windows::UI::Core::CoreWindow& window);
    HRESULT Draw(UINT width, UINT height);

private:
    void Resize(UINT width, UINT height);

    winrt::com_ptr<IDXGISwapChain1> m_swapChain;
    winrt::com_ptr<ID2D1Factory> m_d2d;
    winrt::com_ptr<ID2D1RenderTarget> m_target;
    winrt::com_ptr<IDWriteFactory> m_fonts;
    UINT m_width = 0;
    UINT m_height = 0;
};
}
