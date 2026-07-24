# Gamepad Input — X-Amp

## Overview

X-Amp is designed for gamepad-first interaction. All features are accessible via Xbox controller without keyboard/mouse.

## Controller Mapping

### Xbox Controller Layout

```
         [LB]                    [RB]
            ┌──────────────────┐
            │                  │
   [LT]     │    [LS]  [RS]   │     [RT]
            │                  │
            └──────────────────┘
         [Back]              [Start]

   [D-Pad]                    [Face Buttons]
      [↑]                    [Y] [X]
   [←]   [→]                 [A] [B]
      [↓]
```

### Button Assignments

| Button | Context: Now Playing | Context: Playlist | Context: Browser | Context: Visualizer |
|--------|---------------------|-------------------|------------------|---------------------|
| **A** | Toggle play/pause | Select track | Enter folder / Play file | (none) |
| **B** | (none) | Back to Now Playing | Go back one level | Exit fullscreen |
| **X** | Refresh metadata | Refresh playlist | Refresh directory | (none) |
| **Y** | Context menu | Track options | File options | (none) |
| **D-Pad ↑↓** | (none) | Navigate tracks | Navigate entries | (none) |
| **D-Pad ←** | Open navigation overlay | Go back | Go back | (none) |
| **D-Pad →** | Close navigation overlay | (none) | Enter folder | (none) |
| **LB** | Previous track | Page up | Page up | Previous visualizer |
| **RB** | Next track | Page down | Page down | Next visualizer |
| **LT** | Seek backward 5s | Page up | Page up | (none) |
| **RT** | Seek forward 5s | Page down | Page down | (none) |
| **LS** | Navigate (D-pad emulation) | Navigate | Navigate | (none) |
| **RS** | Volume up/down | Scroll list | Scroll list | (none) |
| **Start** | Open settings | Open settings | Open settings | Open settings |
| **Select** | Cycle visualizer | Cycle visualizer | Cycle visualizer | Cycle visualizer |

## Input Processing

### Polling

- **Rate:** 33ms (~30fps)
- **API:** `Windows.Gaming.Input.Gamepad.GetCurrentReading()`
- **Timer:** `DispatcherTimer` on UI thread

### Edge Detection

```csharp
// Button press detection
var justPressed = (currentButtons ^ previousButtons) & currentButtons;
var justReleased = (currentButtons ^ previousButtons) & previousButtons;
```

### D-Pad Repeat

| Parameter | Value |
|-----------|-------|
| Initial delay | 300ms |
| Repeat interval | 80ms |
| Activation | Hold direction |

### Analog Stick

| Parameter | Navigation | Scroll |
|-----------|------------|--------|
| Deadzone | 0.5 | 0.15 |
| Cooldown | 100ms | None |
| Mode | D-pad emulation | Proportional |

### Shoulder Buttons (Hold)

| Parameter | Value |
|-----------|-------|
| Action | Continuous seek |
| Increment | 5 seconds |
| Repeat interval | 60ms |

## INavigable Interface

All views that handle gamepad input implement `INavigable`:

```csharp
public interface INavigable
{
    // Navigation
    void OnDPadUp(bool isRepeat = false);
    void OnDPadDown(bool isRepeat = false);
    void OnDPadLeft();
    void OnDPadRight();

    // Actions
    void OnConfirm();        // A button
    void OnBack();           // B button
    void OnContextMenu();    // Y button
    void OnRefresh();        // X button
    void OnSettings();       // Start

    // Page navigation
    void OnPageUp();         // LB / LT threshold
    void OnPageDown();       // RB / RT threshold

    // Seek (continuous)
    void OnSeekBack();       // LB hold
    void OnSeekForward();    // RB hold
    void OnSeekRepeat(int seconds);

    // Analog
    void OnLeftStickMove(float x, float y);
    void OnRightStickMove(float x, float y);

    // Visualizer
    void OnSelectVisualizer(); // Select button
}
```

## Hotplug

- `Gamepad.GamepadAdded` event — Detect new controllers
- `Gamepad.GamepadRemoved` event — Detect disconnected controllers
- `Gamepad.Gamepads[0]` — Primary controller at startup

## Edge Cases

1. **Multiple controllers:** Only `Gamepad.Gamepads[0]` is used. Others ignored.
2. **Controller disconnect:** Show "Connect controller" overlay. Resume on reconnect.
3. **No controller:** Keyboard/mouse fallback (future phase).
4. **Button conflict:** LB/RB have dual functions (page nav + seek). Context determines behavior.
