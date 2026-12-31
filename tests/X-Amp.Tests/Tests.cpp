#include "Core/GamepadLogic.h"
#include "Core/LogRotation.h"
#include "Core/Version.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
int g_failures = 0;

void Check(bool condition, const char* name)
{
    if (condition)
    {
        std::cout << "PASS " << name << '\n';
    }
    else
    {
        std::cerr << "FAIL " << name << '\n';
        ++g_failures;
    }
}

void TestVersion()
{
    Check(
        XAmp::Core::kVersionMajor == 0 &&
        XAmp::Core::kVersionMinor == 1 &&
        XAmp::Core::kVersionPatch == 0 &&
        XAmp::Core::kVersionBuild >= 1,
        "version constants");
}

void TestGamepadEdgesAndTriggers()
{
    using namespace XAmp::Core;
    GamepadLogic logic;

    RawGamepadSnapshot raw{};
    raw.connected = true;
    raw.connectedCount = 1;
    raw.buttons = ButtonMask(GamepadButton::A) | ButtonMask(GamepadButton::Menu);
    raw.leftTrigger = 0.20f;
    raw.rightTrigger = 0.10f; // below 0.15 threshold

    const auto f1 = logic.Update(raw, 1.0f / 60.0f);
    Check(
        HasButton(f1.pressed, GamepadButton::A) &&
        HasButton(f1.pressed, GamepadButton::Menu) &&
        HasButton(f1.pressed, GamepadButton::LeftTrigger) &&
        !HasButton(f1.held, GamepadButton::RightTrigger),
        "gamepad initial press edges and trigger threshold");

    // Holding the same state should not re-trigger pressed edges.
    const auto f2 = logic.Update(raw, 1.0f / 60.0f);
    Check(f2.pressed == 0 && HasButton(f2.held, GamepadButton::A), "gamepad held does not re-fire press");

    // Releasing A fires release edge.
    raw.buttons = ButtonMask(GamepadButton::Menu);
    const auto f3 = logic.Update(raw, 1.0f / 60.0f);
    Check(
        HasButton(f3.released, GamepadButton::A) &&
        !HasButton(f3.released, GamepadButton::Menu),
        "gamepad release edge");
}

void TestGamepadDeadzones()
{
    using namespace XAmp::Core;
    float outX = 0.0f;
    float outY = 0.0f;

    GamepadLogic::ApplyRadialDeadzone(0.20f, 0.20f, 0.35f, outX, outY);
    Check(outX == 0.0f && outY == 0.0f, "radial deadzone zeros interior input");

    GamepadLogic::ApplyRadialDeadzone(1.0f, 0.0f, 0.35f, outX, outY);
    Check(std::abs(outX - 1.0f) < 1e-4f && std::abs(outY) < 1e-4f, "radial deadzone preserves full deflection");

    GamepadLogic::ApplyRadialDeadzone(0.675f, 0.0f, 0.35f, outX, outY);
    Check(std::abs(outX - 0.5f) < 1e-3f, "radial deadzone rescales smoothly");
}

void TestGamepadRepeatTiming()
{
    using namespace XAmp::Core;
    GamepadLogic logic;

    RawGamepadSnapshot raw{};
    raw.connected = true;
    raw.connectedCount = 1;
    raw.buttons = ButtonMask(GamepadButton::DPadDown);

    // Frame 0: initial press triggers immediately.
    const auto f0 = logic.Update(raw, 0.016f);
    Check(HasRepeat(f0.repeatTriggers, RepeatAction::Down), "repeat fires on initial press");

    // Before 300 ms: no repeat.
    const auto f1 = logic.Update(raw, 0.200f);
    Check(!HasRepeat(f1.repeatTriggers, RepeatAction::Down), "repeat waits during initial delay");

    // Crossing 300 ms: first repeat fires.
    const auto f2 = logic.Update(raw, 0.120f);
    Check(HasRepeat(f2.repeatTriggers, RepeatAction::Down), "repeat fires after 300ms delay");

    // Crossing 80 ms interval: next repeat fires.
    const auto f3 = logic.Update(raw, 0.080f);
    Check(HasRepeat(f3.repeatTriggers, RepeatAction::Down), "repeat fires every 80ms thereafter");
}

void TestFocusLossAndResumeRebaseline()
{
    using namespace XAmp::Core;
    GamepadLogic logic;

    RawGamepadSnapshot raw{};
    raw.connected = true;
    raw.connectedCount = 1;
    raw.buttons = ButtonMask(GamepadButton::X);

    (void)logic.Update(raw, 0.016f);
    logic.ClearHeld();

    // Still holding X after focus return / resume: must NOT fire synthetic press.
    const auto resumed = logic.Update(raw, 0.016f);
    Check(
        resumed.pressed == 0 &&
        HasButton(resumed.held, GamepadButton::X),
        "resume rebaseline absorbs already-held buttons without synthetic edge");

    // Release and press again: now press fires normally.
    raw.buttons = 0;
    const auto released = logic.Update(raw, 0.016f);
    raw.buttons = ButtonMask(GamepadButton::X);
    const auto repressed = logic.Update(raw, 0.016f);
    Check(
        HasButton(released.released, GamepadButton::X) &&
        HasButton(repressed.pressed, GamepadButton::X),
        "repress after release fires normally");
}

void TestLogRotation()
{
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "xamp-test-log-rotation";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    const fs::path active = tempDir / "xamp.log";
    const fs::path backup = tempDir / "xamp.1.log";

    {
        std::ofstream out(active, std::ios::binary);
        out << std::string(128, 'A');
    }

    const bool noRotate = XAmp::Core::RotateLogIfNeeded(active, backup, 1024);
    Check(!noRotate && fs::exists(active) && !fs::exists(backup), "log rotation skips under threshold");

    const bool rotated = XAmp::Core::RotateLogIfNeeded(active, backup, 64);
    Check(rotated && !fs::exists(active) && fs::exists(backup) && fs::file_size(backup) == 128,
        "log rotation moves active log to backup at threshold");

    fs::remove_all(tempDir, ec);
}
}

int main()
{
    TestVersion();
    TestGamepadEdgesAndTriggers();
    TestGamepadDeadzones();
    TestGamepadRepeatTiming();
    TestFocusLossAndResumeRebaseline();
    TestLogRotation();

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All X-Amp.Tests passed.\n";
    return 0;
}
