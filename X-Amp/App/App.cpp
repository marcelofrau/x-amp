#include "Audio/AudioEngine.h"
#include "Core/Formats.h"
#include "Core/Version.h"
#include "Platform/D3D12Renderer.h"
#include "Platform/GamepadInput.h"
#include "Platform/Logger.h"
#include "UI/PlayerUi.h"

#include <imgui.h>

#include <Windows.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace XAmp
{
namespace
{
namespace ApplicationModel = winrt::Windows::ApplicationModel;
namespace Core = winrt::Windows::ApplicationModel::Core;
namespace Display = winrt::Windows::Graphics::Display;
namespace Profile = winrt::Windows::System::Profile;
namespace System = winrt::Windows::System;
namespace UI = winrt::Windows::UI::Core;

constexpr ImWchar kGlyphRanges[] = {
    0x0020, 0x024F,
    0x2000, 0x206F,
    0x2190, 0x21FF,
    0,
};

ImGuiKey MapVirtualKeyToImGui(System::VirtualKey key) noexcept
{
    switch (key)
    {
    case System::VirtualKey::Tab: return ImGuiKey_Tab;
    case System::VirtualKey::Left: return ImGuiKey_LeftArrow;
    case System::VirtualKey::Right: return ImGuiKey_RightArrow;
    case System::VirtualKey::Up: return ImGuiKey_UpArrow;
    case System::VirtualKey::Down: return ImGuiKey_DownArrow;
    case System::VirtualKey::Enter: return ImGuiKey_Enter;
    case System::VirtualKey::Escape: return ImGuiKey_Escape;
    case System::VirtualKey::Space: return ImGuiKey_Space;
    case System::VirtualKey::Back: return ImGuiKey_Backspace;
    default: return ImGuiKey_None;
    }
}

std::string VirtualKeyName(int vk)
{
    switch (static_cast<System::VirtualKey>(vk))
    {
    case System::VirtualKey::Up: return "Up";
    case System::VirtualKey::Down: return "Down";
    case System::VirtualKey::Left: return "Left";
    case System::VirtualKey::Right: return "Right";
    case System::VirtualKey::Enter: return "Enter";
    case System::VirtualKey::Space: return "Space";
    case System::VirtualKey::Escape: return "Esc";
    case System::VirtualKey::Tab: return "Tab";
    default:
        if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
        if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
        return "VK(" + std::to_string(vk) + ")";
    }
}

void ReportFatal(std::string_view stage, std::string_view error)
{
    const std::string message = std::string(stage) + ": " + std::string(error);
    OutputDebugStringA(("X-Amp FATAL: " + message + "\n").c_str());
    Platform::Logger::Error("app", message);
    Platform::Logger::Flush();
}

class App : public winrt::implements<App, Core::IFrameworkView>
{
public:
    void Initialize(const Core::CoreApplicationView& view)
    {
        view.Activated([this](const Core::CoreApplicationView& sender, const ApplicationModel::Activation::IActivatedEventArgs& args) {
            OnActivated(sender, args);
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
        m_display = Display::DisplayInformation::GetForCurrentView();

        m_dpiChanged = m_display.DpiChanged(winrt::auto_revoke, [this](auto&&, auto&&) {
            m_pendingResize = true;
        });

        window.SizeChanged([this](auto&&, auto&&) {
            m_pendingResize = true;
        });

        window.VisibilityChanged([this](auto&&, const UI::VisibilityChangedEventArgs& args) {
            m_visible = args.Visible();
            if (!m_visible)
            {
                m_gamepad.ClearHeld();
                m_heldKeys.clear();
            }
            Platform::Logger::Info("app", m_visible ? "window visible" : "window hidden");
        });

        window.Activated([this](auto&&, const UI::WindowActivatedEventArgs& args) {
            const bool active = args.WindowActivationState() != UI::CoreWindowActivationState::Deactivated;
            m_focused = active;
            m_gamepad.ClearHeld();
            if (!active)
            {
                m_heldKeys.clear();
                m_pointerDown = false;
                if (ImGui::GetCurrentContext())
                    ImGui::GetIO().AddFocusEvent(false);
            }
            else if (ImGui::GetCurrentContext())
            {
                ImGui::GetIO().AddFocusEvent(true);
            }
        });

        window.Closed([this](auto&&, auto&&) {
            m_closed = true;
        });

        UI::SystemNavigationManager::GetForCurrentView().BackRequested(
            [this](auto&&, const UI::BackRequestedEventArgs& args) {
                args.Handled(true);
                m_pendingKeys.back = true;
            });

        window.KeyDown([this](auto&&, const UI::KeyEventArgs& args) {
            const auto vk = args.VirtualKey();
            const bool first = m_heldKeys.insert(static_cast<int>(vk)).second;
            if (ImGui::GetCurrentContext())
            {
                const ImGuiKey imKey = MapVirtualKeyToImGui(vk);
                if (imKey != ImGuiKey_None)
                    ImGui::GetIO().AddKeyEvent(imKey, true);
            }
            HandleKeyPress(vk, first);
        });

        window.KeyUp([this](auto&&, const UI::KeyEventArgs& args) {
            const auto vk = args.VirtualKey();
            m_heldKeys.erase(static_cast<int>(vk));
            if (ImGui::GetCurrentContext())
            {
                const ImGuiKey imKey = MapVirtualKeyToImGui(vk);
                if (imKey != ImGuiKey_None)
                    ImGui::GetIO().AddKeyEvent(imKey, false);
            }
        });

        window.PointerMoved([this](auto&&, const UI::PointerEventArgs& args) { UpdatePointer(args); });
        window.PointerPressed([this](auto&&, const UI::PointerEventArgs& args) { UpdatePointer(args); });
        window.PointerReleased([this](auto&&, const UI::PointerEventArgs& args) { UpdatePointer(args); });
        window.PointerWheelChanged([this](auto&&, const UI::PointerEventArgs& args) {
            UpdatePointer(args);
            m_pendingMouseWheel += static_cast<float>(args.CurrentPoint().Properties().MouseWheelDelta()) / 120.0f;
        });
        window.PointerExited([this](auto&&, auto&&) {
            m_pointerActive = false;
            m_pointerDown = false;
        });
    }

    void Load(const winrt::hstring&)
    {
        try
        {
            Platform::Logger::Initialize();
            m_deviceFamily = QueryDeviceFamily();
            Platform::Logger::Info(
                "app",
                std::string("starting ") + XAmp::Core::kAppName + " v" + XAmp::Core::kAppVersionString +
                " device_family=" + m_deviceFamily +
                " arch=x64 formats=" + std::to_string(XAmp::Core::AllFormats().size()) +
                " local_folder=\"" + Platform::Logger::LocalFolderPath().string() + "\"");
        }
        catch (const winrt::hresult_error& error)
        {
            ReportFatal("initialize log", winrt::to_string(error.message()));
        }
        catch (const std::exception& error)
        {
            ReportFatal("initialize log", error.what());
        }
    }

    void Run()
    {
        const char* stage = "initialize imgui";
        try
        {
            IMGUI_CHECKVERSION();
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.LogFilename = nullptr;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

            LoadFontDataFromPackage();

            stage = "initialize audio";
            m_audio.Start();
            m_playerUi.Initialize();

            stage = "initialize d3d12";
            const auto [width, height] = QueryPixelSize();
            m_uiScale = ComputeUiScale(width, height);
            RebuildFonts(m_uiScale);
            ApplyActiveTheme();

            m_renderer.Initialize(m_window, width, height);
            ApplyActiveTheme();

            stage = "initialize gamepad";
            m_gamepad.Initialize();
            LogDisplayInfo(width, height);

            m_lastFrame = std::chrono::steady_clock::now();
            bool firstFrameLogged = false;

            stage = "frame loop";
            const auto dispatcher = m_window.Dispatcher();
            while (!m_closed)
            {
                if (!m_visible)
                {
                    dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessOneAndAllPending);
                    m_lastFrame = std::chrono::steady_clock::now();
                    continue;
                }

                dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessAllIfPresent);
                if (m_closed)
                    break;

                if (m_pendingResize)
                {
                    m_pendingResize = false;
                    HandleResize();
                }

                const HRESULT hr = RenderOneFrame();
                if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
                {
                    Platform::Logger::Warn("d3d12", "device lost or reset detected; recreating renderer");
                    RecoverRenderer();
                    continue;
                }
                winrt::check_hresult(hr);

                if (!firstFrameLogged)
                {
                    Platform::Logger::Info("startup", "first ImGui frame presented");
                    firstFrameLogged = true;
                }
            }
        }
        catch (const winrt::hresult_error& error)
        {
            ReportFatal(stage, winrt::to_string(error.message()));
        }
        catch (const std::exception& error)
        {
            ReportFatal(stage, error.what());
        }

        ShutdownRuntime();
        Platform::Logger::Info("app", "run loop exited");
    }

    void Uninitialize()
    {
        ShutdownRuntime();
        Platform::Logger::Shutdown();
    }

private:
    static std::string QueryDeviceFamily()
    {
        try
        {
            return winrt::to_string(Profile::AnalyticsInfo::VersionInfo().DeviceFamily());
        }
        catch (...)
        {
            return "Unknown";
        }
    }

    float QueryPixelScale() const
    {
        if (!m_display)
            return 1.0f;
        double scale = m_display.RawPixelsPerViewPixel();
        if (!std::isfinite(scale) || scale <= 0.0)
            scale = m_display.LogicalDpi() / 96.0;
        if (!std::isfinite(scale) || scale <= 0.0)
            scale = 1.0;
        return static_cast<float>(scale);
    }

    std::pair<std::uint32_t, std::uint32_t> QueryPixelSize() const
    {
        const auto bounds = m_window.Bounds();
        const float scale = QueryPixelScale();
        return {
            std::max(1u, static_cast<std::uint32_t>(std::lround(bounds.Width * scale))),
            std::max(1u, static_cast<std::uint32_t>(std::lround(bounds.Height * scale))),
        };
    }

    static float ComputeUiScale(std::uint32_t width, std::uint32_t height) noexcept
    {
        const float s = std::min(
            static_cast<float>(width) / 1920.0f,
            static_cast<float>(height) / 1080.0f);
        return std::clamp(s, 0.55f, 2.5f);
    }

    void HandleKeyPress(System::VirtualKey vk, bool firstPress)
    {
        switch (vk)
        {
        case System::VirtualKey::Up:    m_pendingKeys.up = true; break;
        case System::VirtualKey::Down:  m_pendingKeys.down = true; break;
        case System::VirtualKey::Left:  m_pendingKeys.left = true; break;
        case System::VirtualKey::Right: m_pendingKeys.right = true; break;
        case System::VirtualKey::Enter: if (firstPress) m_pendingKeys.accept = true; break;
        case System::VirtualKey::Escape:
        case System::VirtualKey::Back:  if (firstPress) m_pendingKeys.back = true; break;
        case System::VirtualKey::Space:
        case System::VirtualKey::C:     if (firstPress) m_pendingKeys.playPause = true; break;
        case System::VirtualKey::S:     if (firstPress) m_pendingKeys.stopPlayback = true; break;
        case System::VirtualKey::Z:     if (firstPress) m_pendingKeys.prevTrack = true; break;
        case System::VirtualKey::B:     if (firstPress) m_pendingKeys.nextTrack = true; break;
        case System::VirtualKey::M:     if (firstPress) m_pendingKeys.mute = true; break;
        case System::VirtualKey::T:     if (firstPress) m_pendingKeys.cycleTheme = true; break;
        case System::VirtualKey::V:     if (firstPress) m_pendingKeys.cycleVis = true; break;
        case System::VirtualKey::Number1: if (firstPress) m_pendingKeys.selectVis = 0; break;
        case System::VirtualKey::Number2: if (firstPress) m_pendingKeys.selectVis = 1; break;
        case System::VirtualKey::Number3: if (firstPress) m_pendingKeys.selectVis = 2; break;
        case System::VirtualKey::Number4: if (firstPress) m_pendingKeys.selectVis = 3; break;
        case System::VirtualKey::F:
        case System::VirtualKey::F11:   if (firstPress) m_pendingKeys.toggleFullscreen = true; break;
        case System::VirtualKey::E:     if (firstPress) m_pendingKeys.toggleEqOverlay = true; break;
        case System::VirtualKey::P:     if (firstPress) m_pendingKeys.cycleEqPreset = true; break;
        case System::VirtualKey::O:     if (firstPress) m_pendingKeys.openBrowser = true; break;
        case System::VirtualKey::F4:    if (firstPress) m_pendingKeys.openPrefs = true; break;
        case System::VirtualKey::Tab:   if (firstPress) m_pendingKeys.cycleFocus = true; break;
        case System::VirtualKey::F12:   if (firstPress) m_pendingKeys.toggleDiagnostics = true; break;
        case System::VirtualKey::X:     if (firstPress) m_pendingKeys.addSelected = true; break;
        case System::VirtualKey::Y:     if (firstPress) m_pendingKeys.openActions = true; break;
        default: break;
        }
    }

    void LogDisplayInfo(std::uint32_t width, std::uint32_t height) const
    {
        const float dpi = m_display ? m_display.LogicalDpi() : 96.0f;
        Platform::Logger::Info(
            "display",
            "size=" + std::to_string(width) + "x" + std::to_string(height) +
            " dpi=" + std::to_string(static_cast<int>(std::lround(dpi))) +
            " pixel_scale=" + std::to_string(QueryPixelScale()) +
            " ui_scale=" + std::to_string(m_uiScale));
    }

    void LoadFontDataFromPackage()
    {
        const auto loadFile = [](const std::filesystem::path& path, std::vector<unsigned char>& dst, const char* label) {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            if (!input)
                return false;
            const std::streamsize size = input.tellg();
            if (size <= 0)
                return false;
            dst.resize(static_cast<std::size_t>(size));
            input.seekg(0, std::ios::beg);
            if (!input.read(reinterpret_cast<char*>(dst.data()), size))
            {
                dst.clear();
                return false;
            }
            Platform::Logger::Info("ui", std::string("loaded packaged font ") + label + " (" + std::to_string(dst.size()) + " bytes)");
            return true;
        };

        try
        {
            const auto fontsDir = std::filesystem::path(
                ApplicationModel::Package::Current().InstalledLocation().Path().c_str()) / "Assets" / "fonts";

            if (!loadFile(fontsDir / "ChakraPetch-SemiBold.ttf", m_fontBytes, "ChakraPetch-SemiBold.ttf"))
                loadFile(fontsDir / "Lato-Medium.ttf", m_fontBytes, "Lato-Medium.ttf");

            loadFile(fontsDir / "ChakraPetch-Bold.ttf", m_boldFontBytes, "ChakraPetch-Bold.ttf");
        }
        catch (...)
        {
            m_fontBytes.clear();
            m_boldFontBytes.clear();
        }
    }

    void RebuildFonts(float uiScale)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->Clear();
        const float fontPx = std::max(15.0f, std::round(22.5f * uiScale));
        if (!m_fontBytes.empty())
        {
            ImFontConfig cfg;
            cfg.FontDataOwnedByAtlas = false;
            cfg.OversampleH = 3;
            cfg.OversampleV = 2;
            ImFont* font = io.Fonts->AddFontFromMemoryTTF(
                m_fontBytes.data(),
                static_cast<int>(m_fontBytes.size()),
                fontPx,
                &cfg,
                kGlyphRanges);
            if (font)
            {
                io.FontDefault = font;
                if (!m_boldFontBytes.empty())
                {
                    ImFontConfig boldCfg = cfg;
                    io.Fonts->AddFontFromMemoryTTF(
                        m_boldFontBytes.data(),
                        static_cast<int>(m_boldFontBytes.size()),
                        fontPx,
                        &boldCfg,
                        kGlyphRanges);
                }
                return;
            }
        }
        io.FontDefault = io.Fonts->AddFontDefault();
    }

    void ApplyActiveTheme()
    {
        const auto& theme = m_playerUi.ActiveTheme();
        const auto bg = theme.bgOuter.ToImVec4(1.0f);
        m_renderer.SetClearColor(bg.x, bg.y, bg.z, 1.0f);
        XAmp::UI::ApplyThemeToImGui(theme, m_uiScale);
    }

    void HandleResize()
    {
        if (!m_renderer.IsInitialized())
            return;

        const auto [width, height] = QueryPixelSize();
        m_renderer.Resize(width, height);

        const float newScale = ComputeUiScale(width, height);
        if (std::abs(newScale - m_uiScale) >= 0.05f)
        {
            m_uiScale = newScale;
            m_renderer.InvalidateImGuiDeviceObjects();
            RebuildFonts(m_uiScale);
            ApplyActiveTheme();
            m_renderer.CreateImGuiDeviceObjects();
            LogDisplayInfo(width, height);
        }
    }

    void RecoverRenderer()
    {
        m_renderer.Shutdown();
        const auto [width, height] = QueryPixelSize();
        m_uiScale = ComputeUiScale(width, height);
        RebuildFonts(m_uiScale);
        m_renderer.Initialize(m_window, width, height);
        ApplyActiveTheme();
    }

    void UpdatePointer(const UI::PointerEventArgs& args)
    {
        const auto point = args.CurrentPoint();
        const float scale = QueryPixelScale();
        m_pointerX = point.Position().X * scale;
        m_pointerY = point.Position().Y * scale;
        m_pointerActive = true;
        m_pointerDown = point.Properties().IsLeftButtonPressed();
    }

    std::string BuildKeyboardSummary() const
    {
        std::string out;
        for (int vk : m_heldKeys)
        {
            if (!out.empty()) out += " + ";
            out += VirtualKeyName(vk);
        }
        return out;
    }

    HRESULT RenderOneFrame()
    {
        const auto now = std::chrono::steady_clock::now();
        const float deltaSec = std::clamp(
            std::chrono::duration<float>(now - m_lastFrame).count(),
            1.0f / 1000.0f,
            0.1f);
        m_lastFrame = now;

        m_smoothedFrameMs = m_smoothedFrameMs <= 0.0f
            ? (deltaSec * 1000.0f)
            : (m_smoothedFrameMs * 0.9f + (deltaSec * 1000.0f) * 0.1f);

        const XAmp::Core::GamepadFrameState pad = m_gamepad.Poll(deltaSec);
        Platform::GamepadInput::SubmitToImGui(pad);

        ImGuiIO& io = ImGui::GetIO();
        if (m_pointerActive)
            io.AddMousePosEvent(m_pointerX, m_pointerY);
        else
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        io.AddMouseButtonEvent(0, m_pointerDown);
        const float wheel = std::exchange(m_pendingMouseWheel, 0.0f);
        if (wheel != 0.0f)
            io.AddMouseWheelEvent(0.0f, wheel);

        if (m_playerUi.ConsumeThemeChanged())
            ApplyActiveTheme();

        m_renderer.BeginFrame(deltaSec);

        // Zero-copy swap of any newly decoded RGBA video frame into the D3D12 streaming texture
        if (m_audio.SwapLatestVideoFrame(m_lastVideoSeq, m_videoFrame))
        {
            m_lastVideoSeq = m_videoFrame.seq;
            if (m_videoFrame.width > 0 && m_videoFrame.height > 0 && !m_videoFrame.rgba.empty())
            {
                (void)m_renderer.UpdateVideoFrame(
                    m_videoFrame.rgba.data(),
                    m_videoFrame.width,
                    m_videoFrame.height,
                    m_videoFrame.width * 4u);
            }
            else
            {
                m_renderer.ClearVideoTexture();
            }
        }

        XAmp::UI::VideoSurfaceInfo videoSurface{};
        videoSurface.textureId = m_renderer.VideoTextureId();
        videoSurface.width = m_renderer.VideoWidth();
        videoSurface.height = m_renderer.VideoHeight();

        XAmp::UI::M0OverlayContext diagCtx;
        diagCtx.deviceFamily = m_deviceFamily;
        diagCtx.adapterName = m_renderer.AdapterName();
        diagCtx.featureLevel = m_renderer.FeatureLevelName();
        diagCtx.logPath = Platform::Logger::LogFilePath().string();
        diagCtx.hotplugToast = m_gamepad.ActiveToast();
        diagCtx.keyboardSummary = BuildKeyboardSummary();
        diagCtx.width = m_renderer.Width();
        diagCtx.height = m_renderer.Height();
        diagCtx.dpi = m_display ? m_display.LogicalDpi() : 96.0f;
        diagCtx.uiScale = m_uiScale;
        diagCtx.frameMs = m_smoothedFrameMs;
        diagCtx.fps = m_smoothedFrameMs > 0.001f ? (1000.0f / m_smoothedFrameMs) : 0.0f;
        diagCtx.pointerX = m_pointerX;
        diagCtx.pointerY = m_pointerY;
        diagCtx.pointerActive = m_pointerActive;
        diagCtx.pointerDown = m_pointerDown;
        diagCtx.windowFocused = m_focused;
        diagCtx.suspendCount = m_suspendCount;
        diagCtx.resumeCount = m_resumeCount;
        diagCtx.hotplugCount = m_gamepad.HotplugEventCount();

        const auto keys = std::exchange(m_pendingKeys, XAmp::UI::KeyActions{});
        m_playerUi.UpdateAndRender(
            diagCtx,
            pad,
            keys,
            videoSurface,
            deltaSec,
            m_renderer.Width(),
            m_renderer.Height(),
            m_uiScale);

        if (m_playerUi.ConsumeThemeChanged())
            ApplyActiveTheme();

        return m_renderer.EndFrame();
    }

    void ShutdownRuntime()
    {
        m_playerUi.FlushPersistenceSync();
        m_audio.Shutdown();
        m_gamepad.Shutdown();
        m_renderer.Shutdown();
        if (ImGui::GetCurrentContext())
            ImGui::DestroyContext();
    }

    void OnActivated(const Core::CoreApplicationView&, const ApplicationModel::Activation::IActivatedEventArgs&)
    {
        m_window.Activate();
    }

    void OnSuspending(const winrt::Windows::Foundation::IInspectable&, const ApplicationModel::SuspendingEventArgs& args)
    {
        const auto deferral = args.SuspendingOperation().GetDeferral();
        ++m_suspendCount;
        m_gamepad.ClearHeld();
        m_heldKeys.clear();
        m_pointerDown = false;
        m_playerUi.OnSuspend();
        m_renderer.WaitForGpu();
        Platform::Logger::Info("app", "suspending (count=" + std::to_string(m_suspendCount) + ")");
        Platform::Logger::Flush();
        deferral.Complete();
    }

    void OnResuming(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::Foundation::IInspectable&)
    {
        ++m_resumeCount;
        m_gamepad.ClearHeld();
        m_heldKeys.clear();
        m_lastFrame = std::chrono::steady_clock::now();
        m_pendingResize = true;
        m_playerUi.OnResume();
        Platform::Logger::Info("app", "resuming (count=" + std::to_string(m_resumeCount) + ")");
    }

    UI::CoreWindow m_window{ nullptr };
    Display::DisplayInformation m_display{ nullptr };
    Display::DisplayInformation::DpiChanged_revoker m_dpiChanged;
    Platform::D3D12Renderer m_renderer;
    Platform::GamepadInput m_gamepad;
    Audio::AudioEngine m_audio;
    Audio::VideoFrameSnapshot m_videoFrame{};
    std::uint64_t m_lastVideoSeq = 0;
    XAmp::UI::PlayerUi m_playerUi{ m_audio };
    XAmp::UI::KeyActions m_pendingKeys{};
    std::vector<unsigned char> m_fontBytes;
    std::vector<unsigned char> m_boldFontBytes;
    std::set<int> m_heldKeys;
    std::string m_deviceFamily = "Unknown";
    std::chrono::steady_clock::time_point m_lastFrame{};
    float m_uiScale = 1.0f;
    float m_smoothedFrameMs = 0.0f;
    float m_pointerX = -1.0f;
    float m_pointerY = -1.0f;
    float m_pendingMouseWheel = 0.0f;
    std::uint32_t m_suspendCount = 0;
    std::uint32_t m_resumeCount = 0;
    bool m_pointerActive = false;
    bool m_pointerDown = false;
    bool m_focused = true;
    bool m_visible = true;
    bool m_closed = false;
    bool m_pendingResize = false;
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
        winrt::init_apartment();
        winrt::Windows::ApplicationModel::Core::CoreApplication::Run(winrt::make<XAmp::AppSource>());
    }
    catch (const winrt::hresult_error& error)
    {
        XAmp::ReportFatal("start CoreApplication", winrt::to_string(error.message()));
        return 1;
    }
    catch (const std::exception& error)
    {
        XAmp::ReportFatal("start CoreApplication", error.what());
        return 1;
    }
    return 0;
}
