#include "StartupScreen.h"
#include "Platform/Logger.h"

#include <Windows.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.UI.Core.h>

#include <cmath>
#include <memory>
#include <string>

namespace XAmp
{
namespace
{
namespace ApplicationModel = winrt::Windows::ApplicationModel;
namespace Core = winrt::Windows::ApplicationModel::Core;
namespace Display = winrt::Windows::Graphics::Display;
namespace UI = winrt::Windows::UI::Core;

void ReportFailure(std::string_view stage, std::string_view error)
{
    const std::string message = std::string(stage) + ": " + std::string(error);
    OutputDebugStringA(("X-Amp: " + message + "\n").c_str());
    Platform::Logger::Info("startup", message);
}

class App : public winrt::implements<App, Core::IFrameworkView>
{
public:
    void Initialize(const Core::CoreApplicationView& view)
    {
        view.Activated([this](const Core::CoreApplicationView& view, const ApplicationModel::Activation::IActivatedEventArgs& args) {
            OnActivated(view, args);
        });
        Core::CoreApplication::Suspending([this](const winrt::Windows::Foundation::IInspectable& sender, const ApplicationModel::SuspendingEventArgs& args) {
            OnSuspending(sender, args);
        });
        Core::CoreApplication::Resuming([this](const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args) {
            OnResuming(sender, args);
        });
    }

    void SetWindow(const UI::CoreWindow& window)
    {
        m_window = window;
        window.Closed([this](const UI::CoreWindow& window, const UI::CoreWindowEventArgs& args) {
            OnClosed(window, args);
        });
        window.SizeChanged([this](auto&&, auto&&) { m_needsDraw = true; });
        window.VisibilityChanged([this](auto&&, const UI::VisibilityChangedEventArgs& args) {
            m_visible = args.Visible();
            m_needsDraw = true;
        });
        m_display = Display::DisplayInformation::GetForCurrentView();
        m_dpiChanged = m_display.DpiChanged(winrt::auto_revoke, [this](auto&&, auto&&) {
            m_needsDraw = true;
        });
    }

    void Load(const winrt::hstring&)
    {
        try
        {
            Platform::Logger::Initialize();
            Platform::Logger::Info("app", "starting X-Amp");
        }
        catch (const winrt::hresult_error& error)
        {
            ReportFailure("initialize log", winrt::to_string(error.message()));
        }
        catch (const std::exception& error)
        {
            ReportFailure("initialize log", error.what());
        }
    }

    void Run()
    {
        const char* stage = "create startup screen";
        try
        {
            auto screen = std::make_unique<StartupScreen>(m_window);
            stage = "present startup screen";
            bool firstFrame = true;
            const auto dispatcher = m_window.Dispatcher();
            while (!m_closed)
            {
                if (m_needsDraw && m_visible)
                {
                    m_needsDraw = false;
                    const auto bounds = m_window.Bounds();
                    const float density = m_display.LogicalDpi() / 96.0f;
                    const auto width = std::lround(bounds.Width * density);
                    const auto height = std::lround(bounds.Height * density);
                    if (width > 0 && height > 0)
                    {
                        HRESULT result = screen->Draw(static_cast<UINT>(width), static_cast<UINT>(height));
                        if (result == D2DERR_RECREATE_TARGET || result == DXGI_ERROR_DEVICE_REMOVED ||
                            result == DXGI_ERROR_DEVICE_RESET)
                        {
                            screen.reset();
                            screen = std::make_unique<StartupScreen>(m_window);
                            result = screen->Draw(static_cast<UINT>(width), static_cast<UINT>(height));
                        }
                        winrt::check_hresult(result);
                        if (firstFrame && result == S_OK)
                        {
                            Platform::Logger::Info("startup", "presented Hello, world!");
                            firstFrame = false;
                        }
                    }
                }
                dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessOneAndAllPending);
            }
        }
        catch (const winrt::hresult_error& error)
        {
            ReportFailure(stage, winrt::to_string(error.message()));
        }
        catch (const std::exception& error)
        {
            ReportFailure(stage, error.what());
        }
        Platform::Logger::Info("app", "run loop exited");
    }

    void Uninitialize()
    {
        Platform::Logger::Shutdown();
    }

private:
    void OnActivated(const Core::CoreApplicationView&, const ApplicationModel::Activation::IActivatedEventArgs&)
    {
        m_window.Activate();
    }

    void OnClosed(const UI::CoreWindow&, const UI::CoreWindowEventArgs&)
    {
        m_closed = true;
    }

    void OnSuspending(const winrt::Windows::Foundation::IInspectable&, const ApplicationModel::SuspendingEventArgs& args)
    {
        const auto deferral = args.SuspendingOperation().GetDeferral();
        Platform::Logger::Info("app", "suspending");
        Platform::Logger::Flush();
        deferral.Complete();
    }

    void OnResuming(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::Foundation::IInspectable&)
    {
        Platform::Logger::Info("app", "resuming");
    }

    UI::CoreWindow m_window{ nullptr };
    Display::DisplayInformation m_display{ nullptr };
    Display::DisplayInformation::DpiChanged_revoker m_dpiChanged;
    bool m_closed = false;
    bool m_visible = true;
    bool m_needsDraw = true;
};

class AppSource : public winrt::implements<AppSource, Core::IFrameworkViewSource>
{
public:
    Core::IFrameworkView CreateView()
    {
        return winrt::make<App>();
    }
};
}
}

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    try
    {
        // CoreApplication creates the view's UI thread; the entry thread uses the MTA.
        winrt::init_apartment();
        winrt::Windows::ApplicationModel::Core::CoreApplication::Run(winrt::make<XAmp::AppSource>());
    }
    catch (const winrt::hresult_error& error)
    {
        XAmp::ReportFailure("start CoreApplication", winrt::to_string(error.message()));
        return 1;
    }
    catch (const std::exception& error)
    {
        XAmp::ReportFailure("start CoreApplication", error.what());
        return 1;
    }
    return 0;
}
