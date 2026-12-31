# Product Specification — X-Amp v2

**Status:** planning baseline. No application code from this plan is implemented yet.

## 1. Product Statement

X-Amp is a gamepad-first media player for the Xbox (Developer Mode, UWP) and Windows 10/11, inspired by Winamp 2.x and AdTracker II. It revives the X-Amp project using the working feature set of sibling project `tui-amp` as the functional reference and a native C++20 UWP application as the delivery vehicle.

The target experience is a dense, responsive, ten-foot "Winamp rack": instantly recognizable LCD/tracker visual language, full transport control from an Xbox controller, real DSP equalization, reactive visualizers, local file browser, persistent Winamp-style session resume, and rich format support. No required desktop tooling, terminal, Nerd Font, or companion app on the console.

## 2. Reference Baseline

| Source | Commit | Role |
|---|---|---|
| `H:\Workspace\tui-amp` | `69475d3` | Feature and behavior reference; complete Zig player |
| `H:\Workspace\x-amp` (before plan) | `a3016dd` | Scaffold/docs only; replaced |
| `F:\workspace\x-files-uwp` | Working sibling | UWP manifest/file-access/package patterns |
| `F:\workspace\UWP-ImGui-Frontend` | Working sibling | C++20 native UWP CoreApplication/IFrameWorkView, D3D12+ImGui, WGI gamepad sample |

`tui-amp` is a real implemented player. `x-amp` at baseline is a five-file C# UWP scaffold with no media implementation. The port targets behavioral parity with `tui-amp` first; legacy x-amp ideas are deferred and classified individually in [FEATURES.md](FEATURES.md).

## 3. Goals (v2 / M0–M3)

1. **Console-native playback:** launch, browse, and play local music entirely with an Xbox controller.
2. **`tui-amp` parity:** deck, transport, seek, volume/balance/mute, browser, playlist, shuffle/repeat, equalizer, analyzer/VU, four visualizer modes, six themes, settings/resume, demos, MIDI synth engines, subsongs, format registry.
3. **Proven UWP stack:** C++20 native UWP (no XAML/C#), Direct3D 12 + ImGui, Windows.Gaming.Input, FFmpeg raw libraries, XAudio2.
4. **Resilient 10-foot UX:** readable at 1080p/4K, safe-area aware, no terminal font requirement, all state visible through controller hints, errors surfaced visibly and logged.
5. **Maintainable plan:** detailed docs, acceptance tests, and traceability so work survives across sessions.

## 4. Non-Goals for v2 (M0–M3)

- No WinUI 3/WinAppSDK migration; UWP is required for Xbox Developer Mode deployment.
- No video playback, subtitle UI, album-art scraping, streaming services, or DLNA in parity scope.
- No subprocess decoders, external binaries, or Windows-only CLI tools on Xbox.
- No online metadata accounts, cloud sync, multi-user profiles, or C# code layer.
- No custom skin editor, plugin SDK, localization infrastructure, or touch-first layout in v2.
- No commitment that all 213 registry extensions decode in M1/M2; decoder support is tiered and tracked in [FORMATS.md](FORMATS.md).

## 5. Users and Context

**Primary:** person on a couch using an Xbox controller on a TV, playing local music from internal storage or USB drive.
**Secondary:** desktop user on Windows 10/11 using same package with gamepad, keyboard, or mouse.

Success is observed through real hardware playback with real files in multiple formats, not only compilation. The user validates visual/polish details on target hardware and reports exact flows; these are treated as first-class acceptance input.

## 6. Product Principles

- **Controller completeness:** every feature is reachable without keyboard or mouse. Button map is context-sensitive but regular; hints update for the active screen.
- **Reference fidelity, platform adaptation:** preserve tui-amp algorithms, constants, labels, themes, presets and behavior; replace terminal cells and glyph fonts with scalable vector/ImGui drawing, not a literal text-cell port.
- **One obvious state:** current track, transport, time, format info, volume, panel focus and errors are always inspectable on the deck.
- **Persistent where expected:** Winamp-style resume restores playlist/track/position per settings; suspend flushes state.
- **Fail visibly:** unsupported files, missing USB, decode failures, audio device problems, and skipped playlist entries produce visible toasts/logs; no infinite silent loading.

## 7. Scope by Milestone

| Milestone | User-visible outcome | Detailed checklist |
|---|---|---|
| M0 | Native UWP x64 app boots on PC/Xbox with ImGui/D3D12, pad input visible, logs and packaging working | [MILESTONES.md](MILESTONES.md), `plans/M0.md` |
| M1 | Real local tracks decode and play with deck/CD/transport/volume/seek, playlist, browser, config/resume, EQ, analyzer/VU, 4 visualizers, 6 themes, 12 demos | `plans/M1.md` (split slices) |
| M2 | Preferences and About/Help complete, full controller UX polish, responsive 10-foot pass, suspend/resume, session restore, release packaging | `plans/M2.md` |
| M3 | MIDI files with six synth engines; tracker/console/retro decoder expansion via native libraries; subsong navigation | `plans/M3.md` |
| M4+ | Backlog extensions: Milkdrop-style visualizer effects, video, artwork/metadata, DLNA/streaming, custom skins | `plans/M4.md` |

`tui-amp` parity is delivered across M1–M3; M0 only proves the platform and build pipeline.

## 8. Acceptance Gates

A milestone is not done until all of these hold for its scope:

1. MSBuild x64 Release succeeds from clean tree; `X-Amp.Tests.exe` passes on Windows CI/local.
2. App packages and deploys to Xbox Developer Mode; launches on real console.
3. Every completed flow is operable with controller only, with visible focus and contextual button hints.
4. Audio output is clean at 48 kHz stereo; no crackle on track change/seek/EQ edits; output device loss recovers.
5. No crash on malformed/unsupported file: error is visible, logged, and next/stop behavior is deterministic.
6. 1080p and 720p layouts readable; no clipped interactive control; 4K stays proportional.
7. Suspend/resume and relaunch preserve configured session/playlist/state.
8. User feedback items are tracked to done or explicitly deferred with a reason.

## 9. Assumptions and Constraints

- Development host has Visual Studio 2022 with C++ UWP/v143 tools and Windows SDK 26100 (verified locally); existing scripts can target VS2022 MSBuild explicitly.
- Xbox runs in Developer Mode; package manifest declares `broadFileSystemAccess`, `removableStorage`, `runFullTrust`, `expandedResources`; network capabilities are included for future M4 only where needed.
- FFmpeg package may be LGPL; app remains GPL-3.0. Dynamic linking and third-party notice/source references are kept compliant.
- `tui-amp` algorithms can be ported under GPL-compatible terms; tui-amp source is the behavioral oracle where docs and implementation disagree.
- Hardware limits (Xbox USB paths, codec restrictions, third-party library UWP compatibility) must be proven by empirical tasks in the milestone plans, not assumed from desktop builds.

## 10. Document Map

| Document | Contents |
|---|---|
| [ARCHITECTURE.md](ARCHITECTURE.md) | Modules, threads, render/audio pipelines, dependencies, failure handling |
| [REQUIREMENTS.md](REQUIREMENTS.md) | Testable FR/NFR with priority and acceptance |
| [FEATURES.md](FEATURES.md) | Full feature inventory, tui parity, legacy backlog, statuses |
| [FORMATS.md](FORMATS.md) | 213-extension registry, categories, decoder support tiers |
| [PLAYBACK.md](PLAYBACK.md) | FFmpeg/XAudio2/DSP implementation design |
| [VISUALIZERS.md](VISUALIZERS.md) | Four parity visualizers + deferred legacy visualizers |
| [UI-DESIGN.md](UI-DESIGN.md) | Screen layout, six themes, tokens, 10-foot rules |
| [GAMEPAD.md](GAMEPAD.md) | Controller map, focus, polling, edges, hotkeys parity |
| [DATA-AND-FILES.md](DATA-AND-FILES.md) | LocalState layout, config keys, M3U8, migration |
| [SOURCE-MAP.md](SOURCE-MAP.md) | tui-amp file → X-Amp module mapping and port rules |
| [DECISIONS.md](DECISIONS.md) | Accepted decisions and rejected approaches |
| [MILESTONES.md](MILESTONES.md) | Master checklist and exit gates |
| [ROADMAP.md](ROADMAP.md) | Summary sequence and release/version map |
| [STREAMING.md](STREAMING.md) | Deferred M4/M5 network/streaming plan |
| [BUILD.md](BUILD.md) / [DEPLOY-XBOX.md](DEPLOY-XBOX.md) | Toolchain, scripts, packaging, console deploy |
