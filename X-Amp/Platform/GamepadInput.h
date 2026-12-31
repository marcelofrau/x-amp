#pragma once

#include "Core/GamepadLogic.h"

#include <winrt/Windows.Gaming.Input.h>

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace XAmp::Platform
{
class GamepadInput
{
public:
    GamepadInput() = default;
    ~GamepadInput();

    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;

    void Initialize();
    void Shutdown();

    [[nodiscard]] Core::GamepadFrameState Poll(float deltaSeconds);
    void ClearHeld() noexcept;

    [[nodiscard]] std::string ActiveToast() const;
    [[nodiscard]] std::uint32_t HotplugEventCount() const noexcept { return m_hotplugEventCount; }

    static void SubmitToImGui(const Core::GamepadFrameState& state);

private:
    enum class HotplugEventKind
    {
        Added,
        Removed,
    };

    Core::GamepadLogic m_logic;
    winrt::Windows::Gaming::Input::Gamepad m_activeGamepad{ nullptr };
    winrt::Windows::Gaming::Input::Gamepad::GamepadAdded_revoker m_addedRevoker;
    winrt::Windows::Gaming::Input::Gamepad::GamepadRemoved_revoker m_removedRevoker;

    mutable std::mutex m_eventMutex;
    std::vector<HotplugEventKind> m_pendingHotplugEvents;

    std::string m_toastText;
    std::chrono::steady_clock::time_point m_toastExpiry{};
    std::uint32_t m_hotplugEventCount = 0;
    std::uint32_t m_lastLoggedCount = 0;
    bool m_initialized = false;
};
}
