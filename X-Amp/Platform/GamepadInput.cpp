#include "GamepadInput.h"
#include "Logger.h"

#include <imgui.h>

#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace XAmp::Platform
{
namespace
{
namespace GamingInput = winrt::Windows::Gaming::Input;

std::uint32_t MapWgiButtons(GamingInput::GamepadButtons buttons) noexcept
{
    const auto bits = static_cast<std::uint32_t>(buttons);
    const auto has = [bits](GamingInput::GamepadButtons flag) noexcept {
        return (bits & static_cast<std::uint32_t>(flag)) != 0;
    };

    std::uint32_t mask = 0;
    if (has(GamingInput::GamepadButtons::A))               mask |= Core::ButtonMask(Core::GamepadButton::A);
    if (has(GamingInput::GamepadButtons::B))               mask |= Core::ButtonMask(Core::GamepadButton::B);
    if (has(GamingInput::GamepadButtons::X))               mask |= Core::ButtonMask(Core::GamepadButton::X);
    if (has(GamingInput::GamepadButtons::Y))               mask |= Core::ButtonMask(Core::GamepadButton::Y);
    if (has(GamingInput::GamepadButtons::DPadUp))          mask |= Core::ButtonMask(Core::GamepadButton::DPadUp);
    if (has(GamingInput::GamepadButtons::DPadDown))        mask |= Core::ButtonMask(Core::GamepadButton::DPadDown);
    if (has(GamingInput::GamepadButtons::DPadLeft))        mask |= Core::ButtonMask(Core::GamepadButton::DPadLeft);
    if (has(GamingInput::GamepadButtons::DPadRight))       mask |= Core::ButtonMask(Core::GamepadButton::DPadRight);
    if (has(GamingInput::GamepadButtons::LeftShoulder))    mask |= Core::ButtonMask(Core::GamepadButton::LeftShoulder);
    if (has(GamingInput::GamepadButtons::RightShoulder))   mask |= Core::ButtonMask(Core::GamepadButton::RightShoulder);
    if (has(GamingInput::GamepadButtons::LeftThumbstick))  mask |= Core::ButtonMask(Core::GamepadButton::LeftThumbstick);
    if (has(GamingInput::GamepadButtons::RightThumbstick)) mask |= Core::ButtonMask(Core::GamepadButton::RightThumbstick);
    if (has(GamingInput::GamepadButtons::Menu))            mask |= Core::ButtonMask(Core::GamepadButton::Menu);
    if (has(GamingInput::GamepadButtons::View))            mask |= Core::ButtonMask(Core::GamepadButton::View);
    return mask;
}
}

GamepadInput::~GamepadInput()
{
    Shutdown();
}

void GamepadInput::Initialize()
{
    if (m_initialized)
        return;

    m_addedRevoker = GamingInput::Gamepad::GamepadAdded(
        winrt::auto_revoke,
        [this](auto&&, const GamingInput::Gamepad&) {
            std::lock_guard lock(m_eventMutex);
            m_pendingHotplugEvents.push_back(HotplugEventKind::Added);
        });

    m_removedRevoker = GamingInput::Gamepad::GamepadRemoved(
        winrt::auto_revoke,
        [this](auto&&, const GamingInput::Gamepad&) {
            std::lock_guard lock(m_eventMutex);
            m_pendingHotplugEvents.push_back(HotplugEventKind::Removed);
        });

    const auto pads = GamingInput::Gamepad::Gamepads();
    m_lastLoggedCount = pads.Size();
    if (m_lastLoggedCount > 0)
        m_activeGamepad = pads.GetAt(0);
    m_logic.ClearHeld();
    m_initialized = true;

    Logger::Info("input", "gamepad polling initialized (connected=" + std::to_string(m_lastLoggedCount) + ")");
}

void GamepadInput::Shutdown()
{
    if (!m_initialized)
        return;

    m_addedRevoker.revoke();
    m_removedRevoker.revoke();
    m_activeGamepad = nullptr;
    m_logic.ClearHeld();
    m_initialized = false;
}

void GamepadInput::ClearHeld() noexcept
{
    m_logic.ClearHeld();
}

std::string GamepadInput::ActiveToast() const
{
    if (m_toastText.empty())
        return {};
    if (std::chrono::steady_clock::now() > m_toastExpiry)
        return {};
    return m_toastText;
}

Core::GamepadFrameState GamepadInput::Poll(float deltaSeconds)
{
    std::vector<HotplugEventKind> events;
    {
        std::lock_guard lock(m_eventMutex);
        events.swap(m_pendingHotplugEvents);
    }

    const auto pads = GamingInput::Gamepad::Gamepads();
    const std::uint32_t count = pads.Size();

    for (HotplugEventKind kind : events)
    {
        ++m_hotplugEventCount;
        const bool added = (kind == HotplugEventKind::Added);
        const std::string text = added
            ? ("Controller connected (" + std::to_string(count) + " active)")
            : (count > 0
                ? ("Controller disconnected (" + std::to_string(count) + " remaining)")
                : "Controller disconnected — reconnect a controller");

        Logger::Info("input", text);
        m_toastText = text;
        m_toastExpiry = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    }

    if (events.empty() && count != m_lastLoggedCount)
    {
        const std::string text = count > m_lastLoggedCount
            ? ("Controller connected (" + std::to_string(count) + " active)")
            : (count > 0
                ? ("Controller disconnected (" + std::to_string(count) + " remaining)")
                : "Controller disconnected — reconnect a controller");
        Logger::Info("input", text);
        m_toastText = text;
        m_toastExpiry = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    }
    m_lastLoggedCount = count;

    Core::RawGamepadSnapshot raw{};
    raw.connectedCount = count;

    if (count == 0)
    {
        if (m_activeGamepad)
        {
            m_activeGamepad = nullptr;
            m_logic.ClearHeld();
        }
        return m_logic.Update(raw, deltaSeconds);
    }

    // Keep the previously active gamepad if it is still connected; otherwise pick slot 0.
    bool foundActive = false;
    std::uint32_t activeIdx = 0;
    if (m_activeGamepad)
    {
        for (std::uint32_t i = 0; i < count; ++i)
        {
            if (pads.GetAt(i) == m_activeGamepad)
            {
                foundActive = true;
                activeIdx = i;
                break;
            }
        }
    }
    if (!foundActive)
    {
        m_activeGamepad = pads.GetAt(0);
        activeIdx = 0;
        m_logic.ClearHeld();
    }

    const auto reading = m_activeGamepad.GetCurrentReading();
    raw.connected = true;
    raw.activeIndex = activeIdx;
    raw.buttons = MapWgiButtons(reading.Buttons);
    raw.leftStickX = static_cast<float>(reading.LeftThumbstickX);
    raw.leftStickY = static_cast<float>(reading.LeftThumbstickY);
    raw.rightStickX = static_cast<float>(reading.RightThumbstickX);
    raw.rightStickY = static_cast<float>(reading.RightThumbstickY);
    raw.leftTrigger = static_cast<float>(reading.LeftTrigger);
    raw.rightTrigger = static_cast<float>(reading.RightTrigger);

    return m_logic.Update(raw, deltaSeconds);
}

void GamepadInput::SubmitToImGui(const Core::GamepadFrameState& state)
{
    ImGuiIO& io = ImGui::GetIO();
    if (state.connected)
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    else
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;

    const auto held = [&](Core::GamepadButton button) noexcept {
        return state.connected && Core::HasButton(state.held, button);
    };

    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, held(Core::GamepadButton::A));
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight, held(Core::GamepadButton::B));
    io.AddKeyEvent(ImGuiKey_GamepadFaceLeft, held(Core::GamepadButton::X));
    io.AddKeyEvent(ImGuiKey_GamepadFaceUp, held(Core::GamepadButton::Y));
    io.AddKeyEvent(ImGuiKey_GamepadDpadUp, held(Core::GamepadButton::DPadUp));
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, held(Core::GamepadButton::DPadDown));
    io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, held(Core::GamepadButton::DPadLeft));
    io.AddKeyEvent(ImGuiKey_GamepadDpadRight, held(Core::GamepadButton::DPadRight));
    io.AddKeyEvent(ImGuiKey_GamepadL1, held(Core::GamepadButton::LeftShoulder));
    io.AddKeyEvent(ImGuiKey_GamepadR1, held(Core::GamepadButton::RightShoulder));
    io.AddKeyEvent(ImGuiKey_GamepadL3, held(Core::GamepadButton::LeftThumbstick));
    io.AddKeyEvent(ImGuiKey_GamepadR3, held(Core::GamepadButton::RightThumbstick));
    io.AddKeyEvent(ImGuiKey_GamepadStart, held(Core::GamepadButton::Menu));
    io.AddKeyEvent(ImGuiKey_GamepadBack, held(Core::GamepadButton::View));

    io.AddKeyAnalogEvent(ImGuiKey_GamepadL2, held(Core::GamepadButton::LeftTrigger), state.leftTrigger);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadR2, held(Core::GamepadButton::RightTrigger), state.rightTrigger);

    const float lx = state.connected ? state.leftStickFilteredX : 0.0f;
    const float ly = state.connected ? state.leftStickFilteredY : 0.0f;
    const float rx = state.connected ? state.rightStickFilteredX : 0.0f;
    const float ry = state.connected ? state.rightStickFilteredY : 0.0f;

    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, lx < 0.0f, std::max(0.0f, -lx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, lx > 0.0f, std::max(0.0f, lx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, ly > 0.0f, std::max(0.0f, ly));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, ly < 0.0f, std::max(0.0f, -ly));

    io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickLeft, rx < 0.0f, std::max(0.0f, -rx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickRight, rx > 0.0f, std::max(0.0f, rx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickUp, ry > 0.0f, std::max(0.0f, ry));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadRStickDown, ry < 0.0f, std::max(0.0f, -ry));
}
}
