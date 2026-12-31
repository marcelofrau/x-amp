#pragma once

#include <array>
#include <cstdint>

namespace XAmp::Core
{
enum class GamepadButton : std::uint32_t
{
    None           = 0,
    A              = 1u << 0,
    B              = 1u << 1,
    X              = 1u << 2,
    Y              = 1u << 3,
    DPadUp         = 1u << 4,
    DPadDown       = 1u << 5,
    DPadLeft       = 1u << 6,
    DPadRight      = 1u << 7,
    LeftShoulder   = 1u << 8,
    RightShoulder  = 1u << 9,
    LeftThumbstick = 1u << 10,
    RightThumbstick= 1u << 11,
    Menu           = 1u << 12,
    View           = 1u << 13,
    LeftTrigger    = 1u << 14,
    RightTrigger   = 1u << 15,
};

constexpr std::uint32_t ButtonMask(GamepadButton button) noexcept
{
    return static_cast<std::uint32_t>(button);
}

constexpr bool HasButton(std::uint32_t mask, GamepadButton button) noexcept
{
    return (mask & ButtonMask(button)) != 0;
}

enum class RepeatAction : std::uint32_t
{
    None          = 0,
    Up            = 1u << 0,
    Down          = 1u << 1,
    Left          = 1u << 2,
    Right         = 1u << 3,
    LeftShoulder  = 1u << 4,
    RightShoulder = 1u << 5,
};

constexpr std::uint32_t RepeatMask(RepeatAction action) noexcept
{
    return static_cast<std::uint32_t>(action);
}

constexpr bool HasRepeat(std::uint32_t mask, RepeatAction action) noexcept
{
    return (mask & RepeatMask(action)) != 0;
}

struct RawGamepadSnapshot
{
    bool connected = false;
    std::uint32_t connectedCount = 0;
    std::uint32_t activeIndex = 0;
    std::uint32_t buttons = 0;
    float leftStickX = 0.0f;
    float leftStickY = 0.0f;
    float rightStickX = 0.0f;
    float rightStickY = 0.0f;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
};

struct GamepadConfig
{
    float leftStickDeadzone = 0.35f;
    float rightStickDeadzone = 0.15f;
    float triggerThreshold = 0.15f;
    float repeatInitialDelaySec = 0.300f;
    float repeatIntervalSec = 0.080f;
};

struct GamepadFrameState
{
    bool connected = false;
    std::uint32_t connectedCount = 0;
    std::uint32_t activeIndex = 0;
    std::uint32_t held = 0;
    std::uint32_t pressed = 0;
    std::uint32_t released = 0;
    std::uint32_t repeatTriggers = 0;
    float leftStickX = 0.0f;
    float leftStickY = 0.0f;
    float leftStickFilteredX = 0.0f;
    float leftStickFilteredY = 0.0f;
    float rightStickX = 0.0f;
    float rightStickY = 0.0f;
    float rightStickFilteredX = 0.0f;
    float rightStickFilteredY = 0.0f;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
    bool anyInputActive = false;
};

class GamepadLogic
{
public:
    explicit GamepadLogic(GamepadConfig config = {}) noexcept;

    [[nodiscard]] GamepadFrameState Update(const RawGamepadSnapshot& raw, float deltaSeconds) noexcept;
    void ClearHeld() noexcept;
    [[nodiscard]] const GamepadConfig& Config() const noexcept { return m_config; }

    static void ApplyRadialDeadzone(
        float x,
        float y,
        float deadzone,
        float& outX,
        float& outY) noexcept;

private:
    static constexpr std::size_t kRepeatSlotCount = 6;

    struct RepeatSlot
    {
        bool active = false;
        bool initialFired = false;
        float elapsedSec = 0.0f;
    };

    GamepadConfig m_config;
    std::uint32_t m_prevHeld = 0;
    std::array<RepeatSlot, kRepeatSlotCount> m_repeatSlots{};
    bool m_rebaselinePending = false;
};
}
