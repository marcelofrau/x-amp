#include "Audio/AudioEngine.h"
#include "Core/Formats.h"
#include "Core/PerfMetrics.h"
#include "Core/ProbeHelpers.h"
#include "Core/ReleaseVersion.h"
#include "Core/Version.h"
#include "Platform/D3D12Renderer.h"
#include "Platform/GamepadInput.h"
#include "Platform/Logger.h"
#include "Platform/ProbeServer.h"
#include "Platform/Win32FileSystem.h"
#include "UI/EmblemScene.h"
#include "UI/PlayerUi.h"
#include "UI/Visualizers.h"

#include <imgui.h>

#include <Windows.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.Display.h>
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Headers.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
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
namespace Media = winrt::Windows::Media;
namespace System = winrt::Windows::System;
namespace UI = winrt::Windows::UI::Core;

winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> CheckPublishedUpdateAsync()
{
    const auto cancellation = co_await winrt::get_cancellation_token();
    cancellation.enable_propagation();
    co_await winrt::resume_background();
    winrt::Windows::Web::Http::HttpClient client;
    client.DefaultRequestHeaders().TryAppendWithoutValidation(L"User-Agent", L"X-Amp-update-check");
    client.DefaultRequestHeaders().TryAppendWithoutValidation(L"Accept", L"application/vnd.github+json");
    const auto json = co_await client.GetStringAsync(winrt::Windows::Foundation::Uri(
        L"https://api.github.com/repos/marcelofrau/x-amp/releases?per_page=30"));
    const auto releases = winrt::Windows::Data::Json::JsonArray::Parse(json);
    std::array<std::uint32_t, 4> newest{
        XAmp::Core::kVersionMajor, XAmp::Core::kVersionMinor,
        XAmp::Core::kVersionPatch, XAmp::Core::kVersionBuild };
    winrt::hstring newestTag;
    for (const auto& value : releases)
    {
        if (value.ValueType() != winrt::Windows::Data::Json::JsonValueType::Object)
            continue;
        const auto release = value.GetObject();
        if (release.GetNamedBoolean(L"draft", true))
            continue;
        const auto tag = release.GetNamedString(L"tag_name", L"");
        const auto parsed = XAmp::Core::ParseReleaseVersion(winrt::to_string(tag));
        if (parsed && *parsed > newest)
        {
            newest = *parsed;
            newestTag = tag;
        }
    }
    co_return newestTag;
}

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
                ReleaseDisplayKeepAwake();
            }
            Platform::Logger::Info("app", m_visible ? "window visible" : "window hidden");
            LogLifecycleSnapshot(m_visible ? "window_visible" : "window_hidden");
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
            LogLifecycleSnapshot(active ? "window_focused" : "window_unfocused");
        });

        window.Closed([this](auto&&, auto&&) {
            m_closed = true;
        });

        UI::SystemNavigationManager::GetForCurrentView().BackRequested(
            [this](auto&&, const UI::BackRequestedEventArgs& args) {
                args.Handled(true);
                m_backRequestAge = 0.0f;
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
            RegisterLifecycleDiagnostics();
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
            // ImGui navigation stays off: PlayerUi routes pad and keyboard itself, and with both active
            // a single A press also clicked the focused widget (e.g. toggling a playlist row twice).

            LoadFontDataFromPackage();

            stage = "initialize audio";
            m_audio.Start();
            try
            {
                const auto skinsDir = std::filesystem::path(
                    ApplicationModel::Package::Current().InstalledLocation().Path().c_str()) / "Assets" / "skins";
                m_playerUi.SetPackagedSkinsDir(skinsDir.string());
            }
            catch (...)
            {
            }
            m_playerUi.Initialize();
            m_updateCheck = CheckPublishedUpdateAsync();
            m_updateCheckDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
            InitializeExperimentalMediaControls();

            stage = "initialize d3d12";
            const auto [width, height] = QueryPixelSize();
            m_uiScale = ComputeUiScale(width, height);
            RebuildFonts(m_uiScale);
            ApplyActiveTheme();

            m_renderer.Initialize(m_window, width, height);
            XAmp::UI::SetVisualPainter(
                [this](std::string_view id, int w, int h, const XAmp::Core::Dsp::Analyzer& sound, float dt)
                { return m_renderer.ShowVisual(id, w, h, sound, dt); });
            ApplyActiveTheme();
            (void)m_playerUi.ConsumeSkinAtlasDirty();
            SyncActiveSkinAtlas();

            stage = "initialize gamepad";
            m_gamepad.Initialize();
            LogDisplayInfo(width, height);

            stage = "initialize probe";
            m_startTime = std::chrono::steady_clock::now();
            m_lastPerfHeartbeat = m_startTime;
            LogSystemResources();
            LogLifecycleSnapshot("startup_ready");
            StartProbeServer();

            m_lastFrame = std::chrono::steady_clock::now();
            bool firstFrameLogged = false;

            stage = "frame loop";
            const auto dispatcher = m_window.Dispatcher();
            while (!m_closed)
            {
                if (!m_visible)
                {
                    if (!m_backgroundTrimStarted)
                    {
                        m_backgroundTrimStarted = true;
                        m_backgroundTrimPending = m_renderer.BeginBackgroundTrim();
                        m_backgroundTrimDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
                    }
                    if (m_backgroundTrimPending)
                    {
                        dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessAllIfPresent);
                        if (!m_visible && m_renderer.TryBackgroundTrim())
                        {
                            m_backgroundTrimmed = true;
                            m_backgroundTrimPending = false;
                            LogLifecycleSnapshot("background_graphics_trimmed");
                        }
                        if (std::chrono::steady_clock::now() >= m_backgroundTrimDeadline)
                        {
                            m_backgroundTrimPending = false;
                            Platform::Logger::Warn("d3d12", "background trim skipped: GPU fence not ready");
                        }
                        if (!m_visible && m_backgroundTrimPending)
                            std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                    else
                        dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessOneAndAllPending);
                    m_lastFrame = std::chrono::steady_clock::now();
                    continue;
                }

                dispatcher.ProcessEvents(UI::CoreProcessEventsOption::ProcessAllIfPresent);
                if (m_closed)
                    break;
                if (!m_visible)
                    continue;

                if (m_backgroundTrimmed)
                {
                    SyncActiveSkinAtlas();
                    m_emblemPicturesLoaded = false;
                    m_restoreVideoFrame = true;
                    m_backgroundTrimmed = false;
                    LogLifecycleSnapshot("foreground_graphics_restored");
                }
                m_backgroundTrimStarted = false;
                m_backgroundTrimPending = false;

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
    void PollUpdateCheck()
    {
        if (!m_updateCheck)
            return;
        const auto status = m_updateCheck.Status();
        if (status == winrt::Windows::Foundation::AsyncStatus::Started)
        {
            if (std::chrono::steady_clock::now() >= m_updateCheckDeadline)
            {
                m_updateCheck.Cancel();
                m_updateCheck = nullptr;
                Platform::Logger::Info("update", "release check timed out");
            }
            return;
        }
        try
        {
            const auto tag = m_updateCheck.GetResults();
            if (!tag.empty())
            {
                m_playerUi.SetAvailableUpdate(winrt::to_string(tag));
                Platform::Logger::Info("update", "new release available: " + winrt::to_string(tag));
            }
            else
                Platform::Logger::Info("update", "no newer release found");
        }
        catch (const winrt::hresult_error& error)
        {
            Platform::Logger::Info("update", "release check unavailable: " + winrt::to_string(error.message()));
        }
        m_updateCheck = nullptr;
    }

    void InitializeExperimentalMediaControls()
    {
        try
        {
            m_mediaControls = Media::SystemMediaTransportControls::GetForCurrentView();
            m_mediaControls.IsPlayEnabled(true);
            m_mediaControls.IsPauseEnabled(true);
            m_mediaControls.IsEnabled(true);
            m_mediaControls.PlaybackStatus(Media::MediaPlaybackStatus::Stopped);
            const auto weak = get_weak();
            m_mediaButtonPressed = m_mediaControls.ButtonPressed(winrt::auto_revoke,
                [weak](const Media::SystemMediaTransportControls& sender,
                    const Media::SystemMediaTransportControlsButtonPressedEventArgs& args) {
                    if (const auto self = weak.get())
                    {
                        try
                        {
                            if (args.Button() == Media::SystemMediaTransportControlsButton::Play)
                            {
                                self->m_audio.Play();
                                sender.PlaybackStatus(Media::MediaPlaybackStatus::Playing);
                                Platform::Logger::Info("smtc", "event=play_queued experimental=1");
                            }
                            else if (args.Button() == Media::SystemMediaTransportControlsButton::Pause)
                            {
                                self->m_audio.Pause();
                                sender.PlaybackStatus(Media::MediaPlaybackStatus::Paused);
                                Platform::Logger::Info("smtc", "event=pause_queued experimental=1");
                            }
                        }
                        catch (...)
                        {
                            Platform::Logger::Warn("smtc", "event=button_handler_failed experimental=1");
                        }
                    }
                });
            Platform::Logger::Info("smtc", "event=initialized controls=play,pause experimental=1");
        }
        catch (const winrt::hresult_error& error)
        {
            Platform::Logger::Warn("smtc",
                "event=initialization_failed experimental=1 error=" + winrt::to_string(error.message()));
        }
    }

    void UpdateExperimentalMediaControls()
    {
        if (!m_mediaControls)
            return;
        const auto state = m_audio.Snapshot().state;
        if (m_mediaStateKnown && state == m_mediaLastState)
            return;
        try
        {
            const auto status = state == Audio::PlaybackState::Playing ? Media::MediaPlaybackStatus::Playing :
                state == Audio::PlaybackState::Paused ? Media::MediaPlaybackStatus::Paused :
                Media::MediaPlaybackStatus::Stopped;
            m_mediaControls.PlaybackStatus(status);
            m_mediaLastState = state;
            m_mediaStateKnown = true;
            Platform::Logger::Info("smtc",
                std::string("event=playback_status state=") + PlaybackStateName(state) + " experimental=1");
        }
        catch (const winrt::hresult_error& error)
        {
            Platform::Logger::Warn("smtc",
                "event=status_update_failed experimental=1 error=" + winrt::to_string(error.message()));
        }
    }

    static const char* PlaybackStateName(Audio::PlaybackState state) noexcept
    {
        switch (state)
        {
        case Audio::PlaybackState::Stopped: return "stopped";
        case Audio::PlaybackState::Playing: return "playing";
        case Audio::PlaybackState::Paused: return "paused";
        case Audio::PlaybackState::Error: return "error";
        }
        return "unknown";
    }

    void LogLifecycleSnapshot(const char* event) const noexcept
    {
        try
        {
            const auto used = System::MemoryManager::AppMemoryUsage();
            const auto limit = System::MemoryManager::AppMemoryUsageLimit();
            const auto snap = m_audio.Snapshot();
            Platform::Logger::Info("lifecycle",
                std::string("event=") + event +
                " memory_bytes=" + std::to_string(used) +
                " limit_bytes=" + std::to_string(limit) +
                " playback_snapshot=" + PlaybackStateName(snap.state) +
                " has_video=" + (snap.hasVideo ? "1" : "0"));
        }
        catch (...)
        {
            try { Platform::Logger::Warn("lifecycle", std::string("event=") + event + " snapshot_unavailable=1"); }
            catch (...) {}
        }
    }

    void RegisterLifecycleDiagnostics()
    {
        try
        {
            m_enteredBackground = Core::CoreApplication::EnteredBackground(winrt::auto_revoke,
                [this](auto&&, auto&&) { LogLifecycleSnapshot("entered_background"); });
            m_leavingBackground = Core::CoreApplication::LeavingBackground(winrt::auto_revoke,
                [this](auto&&, auto&&) { LogLifecycleSnapshot("leaving_background"); });
            m_memoryLimitChanging = System::MemoryManager::AppMemoryUsageLimitChanging(winrt::auto_revoke,
                [](auto&&, const System::AppMemoryUsageLimitChangingEventArgs& args) {
                    try
                    {
                        Platform::Logger::Info("lifecycle",
                            "event=memory_limit_changing memory_bytes=" +
                            std::to_string(System::MemoryManager::AppMemoryUsage()) +
                            " old_limit_bytes=" + std::to_string(args.OldLimit()) +
                            " new_limit_bytes=" + std::to_string(args.NewLimit()));
                    }
                    catch (...) {}
                });
            m_memoryUsageIncreased = System::MemoryManager::AppMemoryUsageIncreased(winrt::auto_revoke,
                [](auto&&, auto&&) {
                    try
                    {
                        Platform::Logger::Info("lifecycle",
                            "event=memory_usage_increased memory_bytes=" +
                            std::to_string(System::MemoryManager::AppMemoryUsage()) +
                            " limit_bytes=" + std::to_string(System::MemoryManager::AppMemoryUsageLimit()));
                    }
                    catch (...) {}
                });
            Platform::Logger::Info("lifecycle",
                std::string("event=diagnostics_registered debugger_attached=") +
                (IsDebuggerPresent() ? "1" : "0") + " xbox_app_type=not_detected");
        }
        catch (const winrt::hresult_error& error)
        {
            Platform::Logger::Warn("lifecycle",
                "event=diagnostics_registration_failed error=" + winrt::to_string(error.message()));
        }
        catch (...)
        {
            Platform::Logger::Warn("lifecycle", "event=diagnostics_registration_failed");
        }
    }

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
        case System::VirtualKey::G:     if (firstPress) m_pendingKeys.openVisPicker = true; break;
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

    void SyncActiveSkinAtlas()
    {
        if (!m_renderer.IsInitialized())
            return;
        if (const auto* skin = m_playerUi.ActiveWinampSkin(); skin && skin->IsValid())
        {
            const auto texId = m_renderer.UpdateSkinAtlas(
                skin->atlasRgba.data(),
                skin->atlasWidth,
                skin->atlasHeight);
            m_playerUi.SetSkinAtlasTextureId(texId);
        }
        else
        {
            m_renderer.ClearSkinAtlas();
            m_playerUi.SetSkinAtlasTextureId(0);
        }
    }

    // The pictures of the About screen and the Emblem visualizer are in memory only while shown.
    void SyncEmblemPictures()
    {
        const bool wanted = m_playerUi.EmblemShown();
        if (wanted == m_emblemPicturesLoaded)
            return;
        m_emblemPicturesLoaded = wanted;
        m_renderer.ClearPictures();
        if (!wanted)
        {
            XAmp::UI::SetEmblemPictures(0, 0);
            return;
        }
        const auto dir = std::filesystem::path(
            ApplicationModel::Package::Current().InstalledLocation().Path().c_str()) / "Assets" / "about";
        const auto backdrop = m_renderer.LoadPicture(0, dir / "backdrop.jpg");
        const auto sprites = m_renderer.LoadPicture(1, dir / "sprites.png");
        XAmp::UI::SetEmblemPictures(backdrop, sprites);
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
        SyncActiveSkinAtlas();
        m_emblemPicturesLoaded = false;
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

    std::string BuildStatusJsonForProbe() const
    {
        const auto snap = m_audio.Snapshot();
        const auto ui = m_playerUi.SnapshotProbeUiState();
        const auto& perf = XAmp::Core::PerfMetrics::Global();
        const auto rates = perf.SnapshotRates();
        const auto stream = perf.StreamInfoSnapshot();
        const auto& mode = perf.Mode();

        std::uint64_t memUsed = 0;
        std::uint64_t memLimit = 0;
        try
        {
            memUsed = System::MemoryManager::AppMemoryUsage();
            memLimit = System::MemoryManager::AppMemoryUsageLimit();
        }
        catch (...)
        {
        }

        const auto uptimeMs = static_cast<unsigned long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - m_startTime).count());

        const char* stateStr = "stopped";
        switch (snap.state)
        {
        case Audio::PlaybackState::Playing: stateStr = "playing"; break;
        case Audio::PlaybackState::Paused:  stateStr = "paused"; break;
        case Audio::PlaybackState::Stopped: stateStr = "stopped"; break;
        case Audio::PlaybackState::Error:   stateStr = "error"; break;
        }

#if defined(_DEBUG)
        const char* buildCfg = "Debug";
#else
        const char* buildCfg = "Release";
#endif

        char buf[1024]{};
        std::ostringstream oss;

        std::snprintf(
            buf,
            sizeof(buf),
            "{\"host\":{\"app\":\"%s\",\"version\":\"%s\",\"config\":\"%s\",\"device_family\":\"%s\","
            "\"port\":%u,\"uptime_ms\":%llu,\"mem_used_mb\":%.1f,\"mem_limit_mb\":%.1f,"
            "\"adapter\":\"%s\",\"feature_level\":\"%s\",\"backbuffer_w\":%u,\"backbuffer_h\":%u,"
            "\"ui_scale\":%.3f,\"local_folder\":\"%s\"},",
            XAmp::Core::JsonEscape(XAmp::Core::kAppName).c_str(),
            XAmp::Core::JsonEscape(XAmp::Core::kAppVersionString).c_str(),
            buildCfg,
            XAmp::Core::JsonEscape(m_deviceFamily).c_str(),
            static_cast<unsigned>(m_probeServer.BoundPort()),
            uptimeMs,
            static_cast<double>(memUsed) / (1024.0 * 1024.0),
            static_cast<double>(memLimit) / (1024.0 * 1024.0),
            XAmp::Core::JsonEscape(m_renderer.AdapterName()).c_str(),
            XAmp::Core::JsonEscape(m_renderer.FeatureLevelName()).c_str(),
            m_renderer.Width(),
            m_renderer.Height(),
            static_cast<double>(m_uiScale),
            XAmp::Core::JsonEscape(Platform::Logger::LocalFolderPath().string()).c_str());
        oss << buf;

        std::snprintf(
            buf,
            sizeof(buf),
            "\"playback\":{\"state\":\"%s\",\"is_demo\":%s,\"has_video\":%s,"
            "\"title\":\"%s\",\"artist\":\"%s\",\"path\":\"%s\","
            "\"codec\":\"%s\",\"video_codec\":\"%s\",\"sample_rate\":%u,\"bitrate_kbps\":%u,\"channels\":%u,"
            "\"video_width\":%u,\"video_height\":%u,\"position_sec\":%.3f,\"duration_sec\":%.3f,"
            "\"audio_track_count\":%zu,\"active_audio_stream\":%d,"
            "\"subtitle_track_count\":%zu,\"active_subtitle_stream\":%d,"
            "\"active_external_subtitle\":\"%s\",\"active_subtitle_text\":\"%s\",\"error\":\"%s\"},",
            stateStr,
            snap.isDemo ? "true" : "false",
            snap.hasVideo ? "true" : "false",
            XAmp::Core::JsonEscape(snap.title).c_str(),
            XAmp::Core::JsonEscape(snap.artist).c_str(),
            XAmp::Core::JsonEscape(snap.path).c_str(),
            XAmp::Core::JsonEscape(snap.codec).c_str(),
            XAmp::Core::JsonEscape(snap.videoCodec).c_str(),
            snap.sampleRate,
            snap.bitrateKbps,
            snap.channels,
            snap.videoWidth,
            snap.videoHeight,
            snap.positionSec,
            snap.durationSec,
            snap.audioTracks.size(),
            snap.activeAudioStreamIndex,
            snap.subtitleTracks.size(),
            snap.activeSubtitleStreamIndex,
            XAmp::Core::JsonEscape(snap.activeExternalSubtitlePath).c_str(),
            XAmp::Core::JsonEscape(snap.activeSubtitleText).c_str(),
            XAmp::Core::JsonEscape(snap.errorMessage).c_str());
        oss << buf;

        std::snprintf(
            buf,
            sizeof(buf),
            "\"ui\":{\"fullscreen\":%s,\"prefer_video\":%s,\"vis_mode\":%u,\"theme_idx\":%u,"
            "\"modal\":%u,\"playlist_count\":%zu,\"current_track_index\":%d},",
            ui.fullscreen ? "true" : "false",
            ui.preferVideo ? "true" : "false",
            static_cast<unsigned>(ui.visMode),
            static_cast<unsigned>(ui.themeIdx),
            static_cast<unsigned>(ui.modalKind),
            ui.playlistCount,
            ui.currentTrackIndex);
        oss << buf;

        std::snprintf(
            buf,
            sizeof(buf),
            "\"stream\":{\"codec\":\"%s\",\"src_pix_fmt\":\"%s\","
            "\"color_space\":\"%s\",\"color_primaries\":\"%s\",\"color_trc\":\"%s\",\"color_range\":\"%s\","
            "\"has_dovi\":%s,\"is_hdr_pq\":%s,"
            "\"src_width\":%d,\"src_height\":%d,"
            "\"out_width\":%d,\"out_height\":%d,\"stream_fps\":%.3f,\"thread_count\":%d,\"thread_type\":%d,"
            "\"hwaccel_active\":\"%s\",\"hwaccel_available\":\"%s\"},",
            XAmp::Core::JsonEscape(stream.codec).c_str(),
            XAmp::Core::JsonEscape(stream.srcPixFmt).c_str(),
            XAmp::Core::JsonEscape(stream.colorSpace).c_str(),
            XAmp::Core::JsonEscape(stream.colorPrimaries).c_str(),
            XAmp::Core::JsonEscape(stream.colorTrc).c_str(),
            XAmp::Core::JsonEscape(stream.colorRange).c_str(),
            stream.hasDolbyVision ? "true" : "false",
            stream.isHdrPq ? "true" : "false",
            stream.srcWidth,
            stream.srcHeight,
            stream.outWidth,
            stream.outHeight,
            stream.streamFps,
            stream.threadCount,
            stream.threadType,
            XAmp::Core::JsonEscape(stream.hwAccelActive).c_str(),
            XAmp::Core::JsonEscape(stream.hwAccelAvailable).c_str());
        oss << buf;

        std::snprintf(
            buf,
            sizeof(buf),
            "\"rates\":{\"ui_fps\":%.2f,\"video_decode_fps\":%.2f,\"video_convert_fps\":%.2f,"
            "\"video_upload_fps\":%.2f,\"avg_frame_ms\":%.3f,\"avg_decode_ms\":%.3f,"
            "\"avg_sws_ms\":%.3f,\"avg_upload_ms\":%.3f},",
            rates.uiFps,
            rates.videoDecodeFps,
            rates.videoConvertFps,
            rates.videoUploadFps,
            rates.avgFrameMs,
            rates.avgDecodeMs,
            rates.avgSwsMs,
            rates.avgUploadMs);
        oss << buf;

        std::snprintf(
            buf,
            sizeof(buf),
            "\"mode\":{\"skip_sws\":%s,\"skip_upload\":%s,\"vsync\":%s,"
            "\"max_video_height\":%d,\"skip_loop_filter\":%d,\"video_threads\":%d}}",
            mode.skipSwsScale.load(std::memory_order_relaxed) ? "true" : "false",
            mode.skipVideoUpload.load(std::memory_order_relaxed) ? "true" : "false",
            mode.vsyncEnabled.load(std::memory_order_relaxed) ? "true" : "false",
            mode.maxVideoHeight.load(std::memory_order_relaxed),
            mode.skipLoopFilter.load(std::memory_order_relaxed),
            mode.videoThreads.load(std::memory_order_relaxed));
        oss << buf;

        return oss.str();
    }

    static std::string BuildFilesJsonForProbe(std::string_view dirPath)
    {
        std::string err;
        const auto entries = dirPath.empty()
            ? Platform::Win32FileSystem::ListDrives()
            : Platform::Win32FileSystem::ListDirectory(dirPath, true, &err);

        std::string out = "{\"path\":\"" + XAmp::Core::JsonEscape(dirPath) +
                          "\",\"error\":\"" + XAmp::Core::JsonEscape(err) + "\",\"entries\":[";
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            const auto& e = entries[i];
            if (i > 0)
                out += ',';
            const bool isDir = (e.kind == XAmp::Core::BrowserEntryKind::Drive ||
                                e.kind == XAmp::Core::BrowserEntryKind::Dir ||
                                e.kind == XAmp::Core::BrowserEntryKind::Parent);
            const std::string fullPath = (e.kind == XAmp::Core::BrowserEntryKind::Drive || e.kind == XAmp::Core::BrowserEntryKind::Parent || dirPath.empty())
                ? e.pathToken
                : XAmp::Core::JoinWindowsPath(dirPath, e.pathToken);
            const bool isVideo = (!isDir && XAmp::Core::IsVideoFormat(fullPath));
            const bool decodable = (!isDir && XAmp::Core::IsDecodableFormat(fullPath));
            out += "{\"name\":\"" + XAmp::Core::JsonEscape(e.name) +
                   "\",\"path\":\"" + XAmp::Core::JsonEscape(fullPath) +
                   "\",\"is_dir\":" + (isDir ? "true" : "false") +
                   ",\"is_video\":" + (isVideo ? "true" : "false") +
                   ",\"decodable\":" + (decodable ? "true" : "false") + "}";
        }
        out += "]}";
        return out;
    }

    void LogSystemResources() const
    {
        std::uint64_t memUsed = 0;
        std::uint64_t memLimit = 0;
        try
        {
            memUsed = System::MemoryManager::AppMemoryUsage();
            memLimit = System::MemoryManager::AppMemoryUsageLimit();
        }
        catch (...)
        {
        }
        const unsigned hwThreads = std::thread::hardware_concurrency();
        char buf[256]{};
        std::snprintf(
            buf,
            sizeof(buf),
            "hw_threads=%u mem_used=%.1fMB mem_limit=%.1fMB (game_mode_likely=%s)",
            hwThreads,
            static_cast<double>(memUsed) / (1024.0 * 1024.0),
            static_cast<double>(memLimit) / (1024.0 * 1024.0),
            (memLimit > 2ull * 1024ull * 1024ull * 1024ull) ? "true" : "false");
        Platform::Logger::Info("system", buf);
    }

    void MaybeLogVideoPerfHeartbeat(const std::chrono::steady_clock::time_point now)
    {
        if (std::chrono::duration<double>(now - m_lastPerfHeartbeat).count() < 3.0)
            return;
        m_lastPerfHeartbeat = now;

        const auto snap = m_audio.Snapshot();
        if (!snap.hasVideo || snap.state != Audio::PlaybackState::Playing)
            return;

        const auto& perf = XAmp::Core::PerfMetrics::Global();
        const auto rates = perf.SnapshotRates();
        const auto stream = perf.StreamInfoSnapshot();
        char buf[512]{};
        std::snprintf(
            buf,
            sizeof(buf),
            "ui=%.1ffps dec=%.1ffps conv=%.1ffps up=%.1ffps | "
            "frame=%.1fms dec=%.1fms sws=%.1fms up=%.1fms | "
            "vq=%u aq=%u drop_q=%llu drop_late=%llu starv=%llu underrun=%llu skip_nonref=%d | "
            "stream=%s %s %dx%d->%dx%d@%.2ffps thr=%d",
            rates.uiFps,
            rates.videoDecodeFps,
            rates.videoConvertFps,
            rates.videoUploadFps,
            rates.avgFrameMs,
            rates.avgDecodeMs,
            rates.avgSwsMs,
            rates.avgUploadMs,
            perf.videoQueueDepth.load(std::memory_order_relaxed),
            perf.audioQueuedBuffers.load(std::memory_order_relaxed),
            static_cast<unsigned long long>(perf.videoFramesDroppedQueueFull.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(perf.videoFramesDroppedOverdue.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(perf.videoQueueStarved.load(std::memory_order_relaxed)),
            static_cast<unsigned long long>(perf.audioUnderruns.load(std::memory_order_relaxed)),
            perf.skipFrameNonRefActive.load(std::memory_order_relaxed) ? 1 : 0,
            stream.codec.c_str(),
            stream.srcPixFmt.c_str(),
            stream.srcWidth,
            stream.srcHeight,
            stream.outWidth,
            stream.outHeight,
            stream.streamFps,
            stream.threadCount);
        Platform::Logger::Info("perf", buf);
    }

    bool BuildVideoDumpBmpForProbe(std::vector<std::uint8_t>& outBmp) const
    {
        std::lock_guard lock(m_videoFrameMutex);
        const std::uint32_t w = m_videoFrame.width;
        const std::uint32_t h = m_videoFrame.height;
        if (w == 0 || h == 0 || m_videoFrame.rgba.size() < static_cast<std::size_t>(w) * h * 4u)
            return false;

        const std::uint32_t rowStride = ((w * 3u) + 3u) & ~3u;
        const std::uint32_t imgBytes = rowStride * h;
        const std::uint32_t fileBytes = 54u + imgBytes;
        outBmp.assign(fileBytes, 0);

        auto writeU16 = [&](std::size_t off, std::uint16_t v) {
            outBmp[off] = static_cast<std::uint8_t>(v & 0xFFu);
            outBmp[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
        };
        auto writeU32 = [&](std::size_t off, std::uint32_t v) {
            outBmp[off] = static_cast<std::uint8_t>(v & 0xFFu);
            outBmp[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
            outBmp[off + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
            outBmp[off + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
        };

        outBmp[0] = 'B';
        outBmp[1] = 'M';
        writeU32(2, fileBytes);
        writeU32(10, 54u);
        writeU32(14, 40u);
        writeU32(18, w);
        writeU32(22, h); // bottom-up DIB
        writeU16(26, 1u);
        writeU16(28, 24u);
        writeU32(34, imgBytes);

        const std::uint8_t* src = m_videoFrame.rgba.data();
        for (std::uint32_t y = 0; y < h; ++y)
        {
            const std::uint8_t* srcRow = src + static_cast<std::size_t>(h - 1u - y) * w * 4u;
            std::uint8_t* dstRow = outBmp.data() + 54u + static_cast<std::size_t>(y) * rowStride;
            for (std::uint32_t x = 0; x < w; ++x)
            {
                dstRow[x * 3u + 0u] = srcRow[x * 4u + 2u]; // B
                dstRow[x * 3u + 1u] = srcRow[x * 4u + 1u]; // G
                dstRow[x * 3u + 2u] = srcRow[x * 4u + 0u]; // R
            }
        }
        return true;
    }

    void StartProbeServer()
    {
        Platform::ProbeServerConfig cfg;
        cfg.localFolder = Platform::Logger::LocalFolderPath();
        cfg.logFilePath = Platform::Logger::LogFilePath();
        cfg.port = 8765;
        cfg.getStatusJson = [this]() { return BuildStatusJsonForProbe(); };
        cfg.getPerfJson = [](bool reset) { return XAmp::Core::PerfMetrics::Global().BuildPerfJson(reset); };
        cfg.getPlaylistJson = [this]() { return m_playerUi.BuildPlaylistJsonForProbe(); };
        cfg.getFilesJson = [](std::string_view dirPath) { return BuildFilesJsonForProbe(dirPath); };
        cfg.getVideoDumpBmp = [this](std::vector<std::uint8_t>& bmp) { return BuildVideoDumpBmpForProbe(bmp); };
        cfg.onControl = [this](std::string_view route, std::string_view query) -> Platform::ProbeControlResult {
            using Cmd = XAmp::UI::PlayerUi::ProbeCommand;
            using Kind = XAmp::UI::PlayerUi::ProbeCommandKind;

            if (route == "/play")
            {
                const std::string pathParam = XAmp::Core::UrlDecode(XAmp::Core::QueryParam(query, "path"));
                const std::string idxParam = XAmp::Core::QueryParam(query, "index");
                if (!pathParam.empty())
                {
                    if (!Platform::Win32FileSystem::FileExists(pathParam))
                        return { false, 404, "file not found: " + pathParam };
                    Cmd cmd;
                    cmd.kind = Kind::PlayPath;
                    cmd.text = pathParam;
                    m_playerUi.EnqueueProbeCommand(std::move(cmd));
                    Platform::Logger::Info("probe", "remote play path: " + pathParam);
                    return { true, 200, "queued play path" };
                }
                if (!idxParam.empty())
                {
                    const auto idx = static_cast<std::size_t>(std::max(0, std::atoi(idxParam.c_str())));
                    const auto st = m_playerUi.SnapshotProbeUiState();
                    if (idx >= st.playlistCount)
                        return { false, 400, "playlist index out of range" };
                    Cmd cmd;
                    cmd.kind = Kind::PlayIndex;
                    cmd.index = idx;
                    m_playerUi.EnqueueProbeCommand(std::move(cmd));
                    Platform::Logger::Info("probe", "remote play index: " + std::to_string(idx));
                    return { true, 200, "queued play index" };
                }
                m_playerUi.EnqueueProbeCommand({ .kind = Kind::Play });
                return { true, 200, "queued play" };
            }
            if (route == "/pause")
            {
                m_playerUi.EnqueueProbeCommand({ .kind = Kind::Pause });
                return { true, 200, "queued pause" };
            }
            if (route == "/stop")
            {
                m_playerUi.EnqueueProbeCommand({ .kind = Kind::Stop });
                return { true, 200, "queued stop" };
            }
            if (route == "/next")
            {
                m_playerUi.EnqueueProbeCommand({ .kind = Kind::Next });
                return { true, 200, "queued next" };
            }
            if (route == "/prev")
            {
                m_playerUi.EnqueueProbeCommand({ .kind = Kind::Prev });
                return { true, 200, "queued prev" };
            }
            if (route == "/seek")
            {
                const std::string secStr = XAmp::Core::QueryParam(query, "sec");
                if (secStr.empty())
                    return { false, 400, "missing sec parameter" };
                Cmd cmd;
                cmd.kind = Kind::Seek;
                cmd.seconds = std::strtod(secStr.c_str(), nullptr);
                m_playerUi.EnqueueProbeCommand(std::move(cmd));
                return { true, 200, "queued seek" };
            }
            if (route == "/fullscreen")
            {
                const std::string onStr = XAmp::Core::QueryParam(query, "on");
                Cmd cmd;
                cmd.kind = Kind::SetFullscreen;
                cmd.flag = onStr.empty() ? -1 : ((onStr == "1" || onStr == "true") ? 1 : 0);
                m_playerUi.EnqueueProbeCommand(std::move(cmd));
                return { true, 200, "queued fullscreen" };
            }
            if (route == "/message")
            {
                const std::string text = XAmp::Core::UrlDecode(XAmp::Core::QueryParam(query, "text")).substr(0, 200);
                if (text.empty())
                    return { false, 400, "missing text parameter" };
                Cmd cmd;
                cmd.kind = Kind::ShowMessage;
                cmd.text = text;
                m_playerUi.EnqueueProbeCommand(std::move(cmd));
                return { true, 200, "queued message" };
            }
            if (route == "/key")
            {
                const int vk = std::atoi(XAmp::Core::QueryParam(query, "vk").c_str());
                if (vk <= 0 || vk > 255)
                    return { false, 400, "missing or invalid vk parameter" };
                std::lock_guard lock(m_probeKeyMutex);
                m_probeKeys.push_back(vk);
                return { true, 200, "queued key" };
            }
            return { false, 400, "unknown control route" };
        };
        m_probeServer.Start(std::move(cfg));
    }

    HRESULT RenderOneFrame()
    {
        PollUpdateCheck();
        UpdateExperimentalMediaControls();
        const auto now = std::chrono::steady_clock::now();
        const double rawDeltaMs = std::chrono::duration<double, std::milli>(now - m_lastFrame).count();
        const float deltaSec = std::clamp(
            static_cast<float>(rawDeltaMs / 1000.0),
            1.0f / 1000.0f,
            0.1f);
        m_lastFrame = now;

        m_smoothedFrameMs = m_smoothedFrameMs <= 0.0f
            ? (deltaSec * 1000.0f)
            : (m_smoothedFrameMs * 0.9f + (deltaSec * 1000.0f) * 0.1f);

        XAmp::Core::RenderFrameSample perfSample{};
        perfSample.frameTotalMs = rawDeltaMs > 0.0 ? std::min(rawDeltaMs, 1000.0) : (deltaSec * 1000.0);

        UpdateDisplayKeepAwake(deltaSec);

        const XAmp::Core::GamepadFrameState pad = m_gamepad.Poll(deltaSec);
        Platform::GamepadInput::SubmitToImGui(pad);

        // On Xbox the B button also raises BackRequested, often on another frame. Wait briefly and honour
        // it only if B was not involved (media remote, mouse back button).
        if (XAmp::Core::HasButton(pad.held, XAmp::Core::GamepadButton::B) ||
            XAmp::Core::HasButton(pad.pressed, XAmp::Core::GamepadButton::B))
            m_sincePadB = 0.0f;
        else
            m_sincePadB += deltaSec;
        if (m_backRequestAge >= 0.0f)
        {
            m_backRequestAge += deltaSec;
            if (m_sincePadB < 0.4f)
                m_backRequestAge = -1.0f;
            else if (m_backRequestAge > 0.15f)
            {
                m_pendingKeys.back = true;
                m_backRequestAge = -1.0f;
            }
        }

        ImGuiIO& io = ImGui::GetIO();
        if (m_pointerActive)
            io.AddMousePosEvent(m_pointerX, m_pointerY);
        else
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        io.AddMouseButtonEvent(0, m_pointerDown);
        const float wheel = std::exchange(m_pendingMouseWheel, 0.0f);
        if (wheel != 0.0f)
            io.AddMouseWheelEvent(0.0f, wheel);

        if (m_playerUi.ConsumeSkinAtlasDirty())
            SyncActiveSkinAtlas();

        if (m_playerUi.ConsumeThemeChanged())
            ApplyActiveTheme();

        SyncEmblemPictures();

        m_renderer.BeginFrame(deltaSec);

        // Zero-copy swap of any newly decoded RGBA video frame into the D3D12 streaming texture
        const auto tSwap0 = std::chrono::steady_clock::now();
        bool gotVideoFrame = false;
        {
            std::lock_guard vfLock(m_videoFrameMutex);
            gotVideoFrame = m_audio.SwapLatestVideoFrame(m_lastVideoSeq, m_videoFrame);
            const auto tSwap1 = std::chrono::steady_clock::now();
            perfSample.videoSwapMs = std::chrono::duration<double, std::milli>(tSwap1 - tSwap0).count();

            if (gotVideoFrame || m_restoreVideoFrame)
            {
                m_restoreVideoFrame = false;
                m_lastVideoSeq = m_videoFrame.seq;
                if (m_videoFrame.width > 0 && m_videoFrame.height > 0 && !m_videoFrame.rgba.empty())
                {
                    auto& perf = XAmp::Core::PerfMetrics::Global();
                    if (!perf.Mode().skipVideoUpload.load(std::memory_order_relaxed))
                    {
                        const auto tUp0 = std::chrono::steady_clock::now();
                        (void)m_renderer.UpdateVideoFrame(
                            m_videoFrame.rgba.data(),
                            m_videoFrame.width,
                            m_videoFrame.height,
                            m_videoFrame.width * 4u);
                        const auto tUp1 = std::chrono::steady_clock::now();
                        perfSample.videoUploadMs = std::chrono::duration<double, std::milli>(tUp1 - tUp0).count();
                        perfSample.hadVideoUpload = true;
                        perf.videoFramesUploaded.fetch_add(1, std::memory_order_relaxed);
                    }
                }
                else
                {
                    m_renderer.ClearVideoTexture();
                }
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

        {
            std::lock_guard lock(m_probeKeyMutex);
            if (!m_probeKeys.empty())
            {
                HandleKeyPress(static_cast<System::VirtualKey>(m_probeKeys.front()), true);
                m_probeKeys.pop_front();
            }
        }
        const auto keys = std::exchange(m_pendingKeys, XAmp::UI::KeyActions{});
        const auto tUi0 = std::chrono::steady_clock::now();
        m_playerUi.UpdateAndRender(
            diagCtx,
            pad,
            keys,
            videoSurface,
            deltaSec,
            m_renderer.Width(),
            m_renderer.Height(),
            m_uiScale);
        const auto tUi1 = std::chrono::steady_clock::now();
        perfSample.uiMs = std::chrono::duration<double, std::milli>(tUi1 - tUi0).count();

        if (m_playerUi.ConsumeThemeChanged())
            ApplyActiveTheme();

        const HRESULT endHr = m_renderer.EndFrame();
        const auto renderTimings = m_renderer.LastRenderTimings();
        perfSample.renderWaitFenceMs = renderTimings.waitFenceMs;
        perfSample.renderRecordExecMs = renderTimings.recordExecMs;
        perfSample.presentMs = renderTimings.presentMs;
        XAmp::Core::PerfMetrics::Global().RecordRenderFrame(perfSample);
        MaybeLogVideoPerfHeartbeat(now);
        return endHr;
    }

    // Holds the screen on only while something plays; otherwise the console may dim and go to sleep.
    void UpdateDisplayKeepAwake(float deltaSec)
    {
        constexpr float kCheckSec = 1.0f;
        constexpr float kGraceSec = 10.0f; // So that a change of track does not let the screen go
        m_keepAwakeCheckSec += deltaSec;
        if (m_keepAwakeCheckSec < kCheckSec)
            return;
        const float passed = std::exchange(m_keepAwakeCheckSec, 0.0f);
        if (m_visible && m_audio.Snapshot().state == Audio::PlaybackState::Playing)
        {
            m_notPlayingSec = 0.0f;
            AcquireDisplayKeepAwake();
        }
        else if (m_displayKeepAwakeActive && (m_notPlayingSec += passed) >= kGraceSec)
        {
            ReleaseDisplayKeepAwake();
        }
    }

    void AcquireDisplayKeepAwake()
    {
        if (m_displayKeepAwakeActive)
            return;
        try
        {
            if (!m_displayRequest)
                m_displayRequest = winrt::Windows::System::Display::DisplayRequest();
            m_displayRequest.RequestActive();
            m_displayKeepAwakeActive = true;
            Platform::Logger::Info("display", "DisplayRequest active (Xbox screen dim/screensaver prevented)");
        }
        catch (...)
        {
            Platform::Logger::Warn("display", "DisplayRequest::RequestActive failed");
        }
    }

    void ReleaseDisplayKeepAwake()
    {
        if (!m_displayKeepAwakeActive || !m_displayRequest)
            return;
        try
        {
            m_displayRequest.RequestRelease();
            m_displayKeepAwakeActive = false;
            Platform::Logger::Info("display", "DisplayRequest released");
        }
        catch (...)
        {
            m_displayKeepAwakeActive = false;
        }
    }

    void ShutdownRuntime()
    {
        if (m_updateCheck)
        {
            m_updateCheck.Cancel();
            m_updateCheck = nullptr;
        }
        m_mediaButtonPressed.revoke();
        m_mediaControls = nullptr;
        m_enteredBackground.revoke();
        m_leavingBackground.revoke();
        m_memoryLimitChanging.revoke();
        m_memoryUsageIncreased.revoke();
        ReleaseDisplayKeepAwake();
        m_probeServer.Stop();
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
        LogLifecycleSnapshot("suspending");
        ++m_suspendCount;
        m_gamepad.ClearHeld();
        m_heldKeys.clear();
        m_pointerDown = false;
        m_playerUi.OnSuspend();
        m_renderer.WaitForGpu();
        ReleaseDisplayKeepAwake();
        Platform::Logger::Info("app", "suspending (count=" + std::to_string(m_suspendCount) + ")");
        Platform::Logger::Flush();
        deferral.Complete();
    }

    void OnResuming(const winrt::Windows::Foundation::IInspectable&, const winrt::Windows::Foundation::IInspectable&)
    {
        LogLifecycleSnapshot("resuming");
        ++m_resumeCount;
        m_gamepad.ClearHeld();
        m_heldKeys.clear();
        m_lastFrame = std::chrono::steady_clock::now();
        m_pendingResize = true;
        m_playerUi.OnResume();
        Platform::Logger::Info("app", "resuming (count=" + std::to_string(m_resumeCount) + ")");
    }

    UI::CoreWindow m_window{ nullptr };
    winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> m_updateCheck{ nullptr };
    std::chrono::steady_clock::time_point m_updateCheckDeadline{};
    Media::SystemMediaTransportControls m_mediaControls{ nullptr };
    Media::SystemMediaTransportControls::ButtonPressed_revoker m_mediaButtonPressed;
    Audio::PlaybackState m_mediaLastState = Audio::PlaybackState::Stopped;
    bool m_mediaStateKnown = false;
    Core::CoreApplication::EnteredBackground_revoker m_enteredBackground;
    Core::CoreApplication::LeavingBackground_revoker m_leavingBackground;
    System::MemoryManager::AppMemoryUsageLimitChanging_revoker m_memoryLimitChanging;
    System::MemoryManager::AppMemoryUsageIncreased_revoker m_memoryUsageIncreased;
    Display::DisplayInformation m_display{ nullptr };
    Display::DisplayInformation::DpiChanged_revoker m_dpiChanged;
    winrt::Windows::System::Display::DisplayRequest m_displayRequest{ nullptr };
    bool m_displayKeepAwakeActive = false;
    float m_keepAwakeCheckSec = 0.0f;
    float m_notPlayingSec = 0.0f;
    Platform::D3D12Renderer m_renderer;
    Platform::GamepadInput m_gamepad;
    Platform::ProbeServer m_probeServer;
    Audio::AudioEngine m_audio;
    mutable std::mutex m_videoFrameMutex;
    Audio::VideoFrameSnapshot m_videoFrame{};
    std::uint64_t m_lastVideoSeq = 0;
    bool m_restoreVideoFrame = false;
    bool m_backgroundTrimStarted = false;
    bool m_backgroundTrimPending = false;
    bool m_backgroundTrimmed = false;
    std::chrono::steady_clock::time_point m_backgroundTrimDeadline{};
    XAmp::UI::PlayerUi m_playerUi{ m_audio };
    XAmp::UI::KeyActions m_pendingKeys{};
    float m_backRequestAge = -1.0f; // Seconds since an unresolved BackRequested, negative when none
    float m_sincePadB = 1.0f;
    std::mutex m_probeKeyMutex;
    bool m_emblemPicturesLoaded = false;
    std::deque<int> m_probeKeys; // Virtual keys queued by the probe, one per frame
    std::vector<unsigned char> m_fontBytes;
    std::vector<unsigned char> m_boldFontBytes;
    std::set<int> m_heldKeys;
    std::string m_deviceFamily = "Unknown";
    std::chrono::steady_clock::time_point m_startTime{};
    std::chrono::steady_clock::time_point m_lastPerfHeartbeat{};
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
