#include "GamepadLogic.h"

#include <algorithm>
#include <cmath>

namespace XAmp::Core
{
GamepadLogic::GamepadLogic(GamepadConfig config) noexcept
    : m_config(config)
{
}

void GamepadLogic::ApplyRadialDeadzone(
    float x,
    float y,
    float deadzone,
    float& outX,
    float& outY) noexcept
{
    const float clampedDeadzone = std::clamp(deadzone, 0.0f, 0.99f);
    const float magnitude = std::hypot(x, y);
    if (!std::isfinite(magnitude) || magnitude <= clampedDeadzone)
    {
        outX = 0.0f;
        outY = 0.0f;
        return;
    }

    const float clampedMag = std::min(magnitude, 1.0f);
    const float normalized = (clampedMag - clampedDeadzone) / (1.0f - clampedDeadzone);
    const float scale = normalized / magnitude;
    outX = std::clamp(x * scale, -1.0f, 1.0f);
    outY = std::clamp(y * scale, -1.0f, 1.0f);
}

void GamepadLogic::ClearHeld() noexcept
{
    m_prevHeld = 0;
    for (RepeatSlot& slot : m_repeatSlots)
        slot = {};
    m_rebaselinePending = true;
}

GamepadFrameState GamepadLogic::Update(const RawGamepadSnapshot& raw, float deltaSeconds) noexcept
{
    GamepadFrameState state;
    state.connected = raw.connected;
    state.connectedCount = raw.connectedCount;
    state.activeIndex = raw.activeIndex;

    if (!raw.connected)
    {
        const std::uint32_t previous = m_prevHeld;
        ClearHeld();
        state.released = previous;
        return state;
    }

    const float dt = std::max(0.0f, std::isfinite(deltaSeconds) ? deltaSeconds : 0.0f);

    state.leftStickX = std::clamp(raw.leftStickX, -1.0f, 1.0f);
    state.leftStickY = std::clamp(raw.leftStickY, -1.0f, 1.0f);
    state.rightStickX = std::clamp(raw.rightStickX, -1.0f, 1.0f);
    state.rightStickY = std::clamp(raw.rightStickY, -1.0f, 1.0f);
    state.leftTrigger = std::clamp(raw.leftTrigger, 0.0f, 1.0f);
    state.rightTrigger = std::clamp(raw.rightTrigger, 0.0f, 1.0f);

    ApplyRadialDeadzone(
        state.leftStickX, state.leftStickY, m_config.leftStickDeadzone,
        state.leftStickFilteredX, state.leftStickFilteredY);
    ApplyRadialDeadzone(
        state.rightStickX, state.rightStickY, m_config.rightStickDeadzone,
        state.rightStickFilteredX, state.rightStickFilteredY);

    std::uint32_t currentHeld = raw.buttons & ~(ButtonMask(GamepadButton::LeftTrigger) | ButtonMask(GamepadButton::RightTrigger));
    if (state.leftTrigger >= m_config.triggerThreshold)
        currentHeld |= ButtonMask(GamepadButton::LeftTrigger);
    if (state.rightTrigger >= m_config.triggerThreshold)
        currentHeld |= ButtonMask(GamepadButton::RightTrigger);

    state.held = currentHeld;

    // Directional channels combine D-pad and filtered left stick dominant axis.
    bool stickUp = false;
    bool stickDown = false;
    bool stickLeft = false;
    bool stickRight = false;
    if (state.leftStickFilteredX != 0.0f || state.leftStickFilteredY != 0.0f)
    {
        if (std::abs(state.leftStickFilteredX) >= std::abs(state.leftStickFilteredY))
        {
            stickRight = state.leftStickFilteredX > 0.0f;
            stickLeft = state.leftStickFilteredX < 0.0f;
        }
        else
        {
            stickUp = state.leftStickFilteredY > 0.0f;
            stickDown = state.leftStickFilteredY < 0.0f;
        }
    }

    const std::array<bool, kRepeatSlotCount> repeatHeld = {
        HasButton(currentHeld, GamepadButton::DPadUp) || stickUp,
        HasButton(currentHeld, GamepadButton::DPadDown) || stickDown,
        HasButton(currentHeld, GamepadButton::DPadLeft) || stickLeft,
        HasButton(currentHeld, GamepadButton::DPadRight) || stickRight,
        HasButton(currentHeld, GamepadButton::LeftShoulder),
        HasButton(currentHeld, GamepadButton::RightShoulder),
    };
    const std::array<RepeatAction, kRepeatSlotCount> repeatActions = {
        RepeatAction::Up,
        RepeatAction::Down,
        RepeatAction::Left,
        RepeatAction::Right,
        RepeatAction::LeftShoulder,
        RepeatAction::RightShoulder,
    };

    if (m_rebaselinePending)
    {
        // Absorb any buttons still physically held on resume/focus-gain so no
        // synthetic press edges fire until the user releases and presses again.
        m_prevHeld = currentHeld;
        for (std::size_t i = 0; i < kRepeatSlotCount; ++i)
        {
            m_repeatSlots[i].active = repeatHeld[i];
            m_repeatSlots[i].initialFired = repeatHeld[i];
            m_repeatSlots[i].elapsedSec = 0.0f;
        }
        m_rebaselinePending = false;
    }
    else
    {
        state.pressed = (~m_prevHeld) & currentHeld;
        state.released = m_prevHeld & (~currentHeld);
        m_prevHeld = currentHeld;

        for (std::size_t i = 0; i < kRepeatSlotCount; ++i)
        {
            RepeatSlot& slot = m_repeatSlots[i];
            if (!repeatHeld[i])
            {
                slot = {};
                continue;
            }

            if (!slot.active)
            {
                slot.active = true;
                slot.initialFired = false;
                slot.elapsedSec = 0.0f;
                state.repeatTriggers |= RepeatMask(repeatActions[i]);
                continue;
            }

            slot.elapsedSec += dt;
            if (!slot.initialFired)
            {
                if (slot.elapsedSec >= m_config.repeatInitialDelaySec)
                {
                    slot.initialFired = true;
                    slot.elapsedSec -= m_config.repeatInitialDelaySec;
                    state.repeatTriggers |= RepeatMask(repeatActions[i]);
                }
            }
            else if (m_config.repeatIntervalSec > 0.0f)
            {
                if (slot.elapsedSec >= m_config.repeatIntervalSec)
                {
                    slot.elapsedSec = std::fmod(slot.elapsedSec, m_config.repeatIntervalSec);
                    state.repeatTriggers |= RepeatMask(repeatActions[i]);
                }
            }
        }
    }

    state.anyInputActive =
        currentHeld != 0 ||
        state.leftStickFilteredX != 0.0f ||
        state.leftStickFilteredY != 0.0f ||
        state.rightStickFilteredX != 0.0f ||
        state.rightStickFilteredY != 0.0f;

    return state;
}
}
