# Gamepad, Input, and Focus — X-Amp

**Status:** design plan. Fixed, non-remappable map for v2. Controller-only access is mandatory; keyboard/mouse supplement on PC only.

## 1. Input Source and Polling

- `Windows.Gaming.Input.Gamepad` (`Gamepad::get_Gamepads`, `GamepadAdded`, `GamepadRemoved`) supplies state. Poll `GetCurrentReading()` once per UI frame (~60 Hz).
- Edge detect buttons: pressed on `!prev && now`; released `prev && !now`; D-pad/bumper repeat initial delay 300 ms, interval 80 ms (scroll/selection), unless screen rules override.
- Left stick: navigation repeat with radial deadzone 0.35, initial 300 ms/80 ms; right stick: analog list scroll at 0.15 deadzone and proportional speed, no repeated discrete action.
- Triggers: digital role at ≥0.15; sustained LT/RT seek applies `dt` while held (ramp described below).
- On focus loss, suspend, app deactivation: release all logical buttons and stop repeat timers. On resume, take fresh baseline; held buttons before resume do not fire synthetic edges until next press.
- Hotplug: when active pad disconnects, show toast/hint and consume first connected pad; if none, keyboard/mouse remains usable and reconnect recovers. Gamepad input actions and menu labels use Xbox glyph names in text/vector (A, B, X, Y, LB, RB, LT, RT, Start/Menu, View, L3, R3).
- Poll in UI thread. Never block UI waiting for input/audio. Injected semantic input events feed one `Navigation::Router`; screens never read device APIs directly.

## 2. Focus Model

| Region ID | Visible when | Enter | Leave |
|---|---|---|---|
| `Deck` | Always | startup/resume default | View cycle, B from panels, explicit navigation |
| `Visualizer` | Always | D-pad Up from Deck; View cycle | Down returns Deck |
| `Eq` | `show_eq` | Down from Deck; View cycle | B; cycle |
| `Playlist` | `show_pl` | Down from Deck (if EQ hidden or cycle); View cycle | B; cycle |
| `Browser` | Modal stack | X on Deck; Preferences action? not needed | B at drive root / close action |
| `Prefs` | Modal stack | Menu on any non-modal screen (per tui F4/Ctrl+P) | B (applies/saves) |
| `Actions` | Popup | Y on Deck/EQ/Playlist/Visualizer | B / action execute |
| `Help`, `About`, `Welcome` | Modal | Y→action on Deck panel; Preferences button; (hold View optional not required) | B/A confirm |
| `RecursivePrompt` | Modal | Folder activation/add if recursive subdirs exist | A confirm, X non-recursive, B cancel |

Only top of modal stack receives focus/actions. Non-modal focus remains highlighted (dim) behind modal. On modal close, focus returns to saved region.

`View` focus cycle: `Visualizer → Deck → (Eq if shown) → (Playlist if shown) → Visualizer`. Empty visible region skipped. `D-pad Down` from Deck goes to Eq then Playlist (whichever visible; if both, first Down→EQ, second→Playlist; Up reverse). `B` from Eq/Playlist/Visualizer returns Deck; no exit when Deck focused.

Panel visibility is independent state (`show_eq`, `show_pl`); toggled from Deck Actions menu and Preferences. `show_eq` and `show_pl` defaults true. Hidden panels are not drawn/not focusable. At 720p both can stack in compact form; see UI-DESIGN.

## 3. Fixed Controller Map

### 3.1 Global semantics (non-modal)

| Control | Action | Notes |
|---|---|---|
| A | Context primary | Deck: Play/Pause; lists/panels/menus: activate/play selected; prompts: confirm |
| B | Context back | Deck focus: no-op; subpanel: return focus Deck; modal: back/cancel; inserted media back one directory |
| X | Context secondary | Deck: Open File Browser; Playlist: toggle Shuffle; Visualizer: cycle theme; EQ: EQ bypass; Browser file: add to playlist |
| Y | Context actions/menu | Deck/EQ/Playlist/Visualizer: open Deck Actions; Browser: Browser Actions; Playlist: Playlist Actions; Actions modal: no-op |
| Menu (☰ / Start) | Open Preferences | From non-modal; inside modal closes current non-text modal? Define inside Preferences/Browser closes it (same as B); inside Help/About closes |
| View (⧉) | Cycle focus region | Not in modals; opens no menus |
| LB | Previous track | Global playback transport (works while Browser open), same as tui previous track logic |
| RB | Next track | Same, next track per shuffle/repeat semantics |
| LT | Continuous seek backward while held | Non-modals except Browser? Global transport always in non-modal; ignored in modal lists except Preferences value? |
| RT | Continuous seek forward while held | As LT; ramp ×1 (2 s/s) for first 1.5 s, ×3 after 1.5 s; release stops; clamp [0,duration]; position display live |
| L3 | Toggle mute | Global non-modal |
| R3 | Cycle theme | Global non-modal (same as Visualizer X); optional affordance |
| Right Stick vertical | Volume analog (Deck focus, no modal) | 1.0 full stick = ±40 volume units/s from center deadzone; snap integer 0–100 |
| Right Stick horizontal | Balance analog (Deck focus, no modal) | ±80 units/s; snap integer −100..+100 |
| D-pad left/right | Deck: seek back/forward by `seek_step_sec` | One step per press; hold repeats 4 Hz? No: step per repeat edge at 300 ms/150 ms; UI shows step toast? LCD updates |
| D-pad up/down | Move focus/selection | Deck: Up→Visualizer; Down→Eq/Playlist per above |
| Left Stick | Same directional sequence as D-pad | Repeat rules above |

Modals capture D-pad/A/B/X/Y/Menu/View; LB/RB transport and L3 mute remain global except where a modal edits an audio field (Preferences changes apply at next valid input; transport remains usable). Browser keeps playback controls (LB/RB, L3) usable. LT/RT in non-Deck panels scroll pages (lists), not seek; in Deck/Visualizer they seek. Global LB/RB prev/next always available when not editing Preferences.

### 3.2 Deck focus

| Input | Action |
|---|---|
| A | Play/Pause (if stopped: start selected or current; if empty: hint "Playlist empty — X Browse / Y Actions for demos") |
| B | Switch EQ bypass? No — B no-op; bypass is EQ X or Actions |
| X | Open File Browser (focus A/D-pad; close restores Deck) |
| Y | Open Deck Actions menu |
| D-pad Left/Right | Seek ± `seek_step_sec` |
| D-pad Up | Focus Visualizer |
| D-pad Down | Focus Eq (if shown else Playlist if shown else stay) |
| View | Cycle panels |
| LB/RB | Previous/next track |
| LT/RT hold | Continuous seek with ramp |
| RS | Volume (vertical) / balance (horizontal) |
| L3 | Mute toggle |
| R3 | Cycle theme |

### 3.3 Visualizer focus

| Input | Action |
|---|---|
| A or D-pad Left/Right | Cycle visualizer mode forward/back; or A forward only |
| X | Cycle theme forward |
| B / D-pad Down | Return focus Deck |
| Y | Deck Actions |
| LT/RT | Continuous seek |

### 3.4 EQ focus

Focus is a column cursor: `Preamp`, then bands 0..9 (leftmost 60 Hz .. rightmost 16 kHz). Slider rendering shows exact dB. Entering EQ starts at current selected band/preset value; default cursor band 0. D-pad Left/Right moves columns without changing dB.

| Input | Action |
|---|---|
| D-pad Left/Right | Select preamp/band column |
| D-pad Up/Down (hold repeats) | Selected preamp or band +1 / −1 dB, clamp ±12.00; marks EQ preset Custom when values differ from preset table? Preserve tui behavior: editing sets a custom parameter state; preset name shows "Custom" |
| A | Cycle EQ preset through 10 presets, apply exact preamp+bands |
| X | Toggle EQ bypass |
| Y | Deck Actions menu (includes EQ presets/bypass/reset? Reset Flat via preset) |
| B or D-pad Down from bottom? | B returns Deck focus |
| LT/RT | Page? No; continuous seek applies |
| LB/RB | Previous/next track |

No separate reset on EQ; Flat preset restores neutral. `show_remaining` and other Prefs values reachable in Preferences.

### 3.5 Playlist focus

Selection is list cursor; active playing track is separately marked. Entering Playlist selects current track if present else first row.

| Input | Action |
|---|---|
| D-pad Up/Down | Move selected row; clamped |
| LT/RT | Page up/down list |
| RS vertical | Smooth scroll (selection moves with visible frame) OR scroll without changing selection? Simpler: selection changes per entry when crossing row at 80 ms repeat; analog scroll moves selection proportionally. Use same as D-pad repeat. |
| A | Play selected track starting at index |
| X | Toggle Shuffle |
| Y | Playlist Actions menu (below) |
| LB/RB | Previous/next track (transport semantics) |
| B or D-pad Right? | B returns Deck; no Right focus semantics |
| D-pad Left/Right | No-op (hint omit) or repeat cycle? Avoid undocumented; leave no-op |

Playlist Actions menu (controller navigable, B closes):
- Play Selected (same as A)
- Remove Selected
- Repeat: Current Mode (cycle Off→All→One; default All; playback updates live)
- Remove Demo Group or Remove Folder containing selected? tui has remove selected, remove folder, clear. Provide: Remove Selected, Remove Folder of selected (if group), Clear Playlist (confirm A/B), Save Playlist Now (usually auto).
Actions affecting playback follow defined behavior; confirmations for destructive Clear and multi-item remove. Undo not required v2 (toast notes removed count).

### 3.6 Browser modal

Browser modal covers screen center with list + path + scroll + hints; background visible dimmed. Opening restores last browser dir; if missing/inaccessible, falls back to drive list and logs/toasts.

| Input | Action |
|---|---|
| D-pad Up/Down | Move cursor over drives / `..` / folders / supported files |
| LT/RT | Page up/down |
| A on drive/folder | Enter directory (drives list: enter drive root); on supported file: play immediately (adds to playlist if not present? tui Enter on file may play file; choose: play file immediately by staging it as selected track at provisional index, and append to playlist if not already present; deterministic) |
| A on `..` | Parent directory; at drive root goes to drive list |
| X on supported file | Add file to playlist (deduplicate? tui likely appends; append, toast "Added: name"; no auto-play) |
| X on folder | Add direct supported files (starts add; triggers recursive prompt if subdirs exist) |
| Y | Browser Actions menu: Play Selected / Add Selected / Add Folder / Close Browser / Toggle supported filter? Keep menu rows context-specific |
| B | If not at drive list: go parent dir; if at drive list: close modal restore focus; keyboard Esc same |
| Menu | Close Browser restore focus? Safer same as B at root only? To ensure modal close from anywhere map Menu closes modal (with current dir saved). Document. |
| View | No-op hidden hint |
| LB/RB, L3 | Global prev/next/mute |

Unsupported files display dim with extension visible; selecting A/X on unsupported gives toast "Unsupported format: .ext" (no action), or hidden? Keep visible dim filtered? Decide: list only supported files + directories + drives; unsupported hidden, toggle "Show all files" in Browser Actions optional? tui browser likely only supported. Keep supported only to reduce noise; show empty-dir state.

Recursive add prompt: appears when adding a folder that contains at least one subdirectory with supported files (tui asks recursive? Yes). Rows: `Add recursively (A)` · `Only this folder (X)` · `Cancel (B)`. Depth cap 4 (matching addDirRecursive cap). Scan on worker; progress indicator/toast; never block UI; additions committed in deterministic sorted order; errors per unreadable subdir counted and surfaced in final toast/log.

### 3.7 Preferences modal (Menu)

Rows scrollable; current values right-aligned or inline control:
1. Theme (cycle 6)
2. Visualizer mode (cycle 4)
3. Show EQ (toggle)
4. Show Playlist (toggle)
5. Show Time Remaining (toggle)
6. VU Peak Hold (toggle)
7. Marquee Speed (0–24; step 1)
8. FPS Cap (30/60/120; default 60)
9. Auto Resume (toggle)
10. Remember Position (toggle)
11. Remember Playlist (toggle)
12. Auto Load Demos (toggle)
13. Seek Step (1–60 s; step 1; hold repeat)
14. MIDI Engine (cycle 6 names; active for MIDI playback)
15. First-run Welcome Seen? Not user-facing; no. Instead footer info: Config path, version.
16. Buttons/actions via X: Save Preferences, Reset Defaults (asks confirm A=Reset, B=Cancel; preserves documented state), About, Help, Close.

Mapping:
- D-pad Up/Down row selection; LT/RT page; A toggles/cycles/enters? For boolean/cycles A changes forward (cycle single direction), D-pad Left/Right changes backward/forward or numeric ±1; A on actions executes.
- X = Save now (also auto-save on close and 10 s autosave).
- Y = Reset Defaults confirm.
- B = Save+close.
- View disabled.
- Audio controls in Preferences: A on Theme changes immediately; MIDI engine takes effect next MIDI playback or prompts? Document: saved; applying to currently playing MIDI restarts at current? conservative: applies next MIDI track. EQ preset not in Prefs (EQ panel), but show_eq toggle.
- `show_eq`/`show_pl` changes update focus if current region hidden → focus Deck.
- Reset Defaults per tui: reset settings + EQ + shuffle/repeat/theme/vis/etc to defaults, but preserve `last_browser_dir`, `last_track_idx`, `last_pos_sec`, `was_playing`, welcome-seen, saved playlist file? tui code preserves browser dir, last track, last pos; preserve those and welcome flag; confirm label states "Reset preferences to defaults? Playlist and position kept." Reset does not delete playlist file; it resets settings incl `remember_playlist`? tui reset preserves playlist? It resets settings; `remember_playlist=true` default; saved playlist untouched. Document precise in DATA.

### 3.8 Deck Actions popup (Y)

Vertical menu closes with B:
- Toggle Shuffle (shows On/Off)
- Cycle Repeat (Off/All/One)
- Cycle Theme
- Next Visualizer Mode
- Toggle EQ Panel
- Toggle Playlist Panel
- Toggle EQ Bypass (enabled/disabled state, grayed if EQ off? EQ off bypass irrelevant)
- Cycle EQ Preset
- Cycle MIDI Engine
- Previous/Next Subsong (disabled if unsupported)
- Help
- About
- Preferences
- Close

Selecting/setting a toggle keeps menu open? Toggles close? Choose: action rows cycle values and close menu for direct actions except Help/About/Preferences switch modal; toggles/cycles close too for speed and predictability, toast optional? Menus reopen with Y. Confirm not needed.

Browser/Playlist actions have their own contextual Y menu, overriding Deck Actions.

### 3.9 Welcome, Help, About

- Welcome (first run): concise 3-line controller primer + A/X start options? Buttons via list: `Open Browser (A)`, `Load Demo Tracks (X)`, `Close (B)`. Choosing sets welcome seen/save. If playlist seeded demos, shown. Not a full manual; Help available via Y menu. First-run on empty playlist with `auto_load_demos=1` seeds demos before welcome; so Welcome says demos loaded + Browse hint.
- Help: scrollable map + global hints grouped, B closes.
- About: project name/version, GPL-3.0, original inspiration, stack (FFmpeg, ImGui, Lato attribution), "Built with tui-amp as reference"; B closes.
All modals return focus.

## 4. Keyboard and Mouse Parity (PC, M2)

| Keyboard | Action |
|---|---|
| Space / C | Play/Pause |
| Z / B? (conflict B keyboard only fine) | Previous/Next: document Z=Previous, V? tui README says Z / B Prev/Next (ambiguous pair: likely Z=prev, B=next). Verify in main.zig key handling task before implementing. |
| Arrow Left/Right | Seek step (Deck) or select EQ column; Up/Down selection/volume |
| 1–4 / V | Select/cycle visualizer mode |
| T | Cycle theme |
| E / P | Toggle EQ enabled / cycle EQ preset |
| Tab | Cycle focus panel (EQ/Playlist) |
| O | Open Browser |
| D | Load selected demo / cycle? tui D load demo synth; in x-amp `D` seeds/plays demos if playlist has demos else cycles first demo after confirmation? Preserve: play first/next demo track |
| Ctrl+P / F4 | Preferences |
| I / F2 | About |
| ? | Help |
| M | Mute |
| Q / Alt+F4 | Quit (UWP graceful close); keyboard only on PC |
| Mouse | Click controls focus/activate; drag volume/balance/seek/EQ sliders transitions into corresponding region; wheel scrolls lists. No hover-only actions. |

Exact key parity must be confirmed against tui-amp `main.zig` handler before M2 sign-off; doc updated with findings; controller map above is authoritative for console.

## 5. Controller Diagnostics and Onboarding

- M0 debug overlay shows polled buttons/sticks/triggers + active pad count; removed from release UI or gated by a build flag `XAMP_INPUT_DEBUG`.
- On disconnected with no pad: visible top status "Controller disconnected — press any button on a connected controller" (not blocking playback); hides on input.
- Hints bar always shows only available actions for focused region; use glyph names in parentheses if vector icons missing. Hints must not claim unavailable actions.

## 6. Focus State Transitions

```mermaid
stateDiagram-v2
    [*] --> Deck
    Deck --> Visualizer: Up / View
    Deck --> EQ: Down (shown)
    Deck --> Playlist: Down (EQ hidden) / View
    Deck --> Browser: X
    Deck --> Actions: Y
    Deck --> Prefs: Menu
    Visualizer --> Deck: B / Down
    EQ --> Deck: B
    Playlist --> Deck: B
    Browser --> Deck: B at root/Menu
    Actions --> Deck: B/action
    Prefs --> Deck: B/Menu
    Deck --> Welcome: first run
    Welcome --> Deck: A/X/B
```

Modal focus restoration is explicit: Browser stores previous region (Deck or Playlist depending opener); Preferences stores previous; Actions returns invoker; Help/About opened from Actions/Prefs return to invoker modal when closed (nested modal stack).

## 7. Unresolved Verification Items

- Exact tui previous/next keypair and all key chords must be read in implementation task, not assumed.
- Confirm tui browser activation semantics (Enter on file: play vs add; folder add prompt) from `ui.zig` before finalizing parity notes; controller map above is product decision where tui is terminal-limited.
- Verify Xbox Guide/View/Menu events are delivered as View/Menu under UWP `Gamepad`; if a button is reserved by shell, remap that single role before M1 (check on hardware, record result).
- Verify controller polling cadence and input latency feel on Xbox; adjust deadzone/repeat constants only with evidence and update this doc.
