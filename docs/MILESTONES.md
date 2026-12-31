# Milestones and Master Checklist — X-Amp v2

**Status:** planning only. Every checkbox is open until evidence is recorded. v2 ships when M0–M3 exit gates pass; M4 is backlog after v2. Always check the matching `plans/M*.md` for task detail, slices, and dependencies.

## Milestone Overview

| Milestone | Goal | Version | Plan |
|---|---|---|---|
| M0 | Native C++20 UWP x64 boots on PC/Xbox with ImGui/D3D12, controller input, logging, packaging/CI | 0.1.0 | [M0.md](plans/M0.md) |
| M1 | tui-amp local playback core on deck: FFmpeg decode, XAudio2, DSP/EQ/analyzer/VU, 4 visualizers, browser/playlist, themes, demos, config/M3U8 | 0.2.0 | [M1.md](plans/M1.md) |
| M2 | Parity finish: onboarding/help/about, full prefs, controller/suspend robustness, PC keyboard/mouse, responsive/contrast QA, autosave/resume | 0.3.0 | [M2.md](plans/M2.md) |
| M3 | Format depth: MIDI + six synth engines, subsongs, native tracker/console/retro decoderspikes/builds, expanded validation | 0.4.0 | [M3.md](plans/M3.md) |
| M4 | Backlog after v2: visualizer expansions/Milkdrop, video, art/metadata, streaming/DLNA, skins | future | [M4.md](plans/M4.md) |

Template for new plan: `docs/plans/MILESTONE-TEMPLATE.md`; maintain live status in `docs/plans/CHECKLIST.md`.

## Common Exit Gate (every milestone)

- [ ] All scope tasks checked with evidence path/date (test output, log excerpt, device name, screenshot if visual).
- [ ] Automated tests (`X-Amp.Tests.exe`) green locally/CI; no open P0/P1 failure in milestone scope unless explicitly deferred with user-visible note.
- [ ] Clean x64 Release MSBuild + packaging succeeds; zip artifact produced.
- [ ] Installed and manually verified on Xbox Developer Mode; PC verification where applicable.
- [ ] Product flows in scope verified with controller only; hints/focus correct.
- [ ] Errors visible + logged; no crash/hang in scope paths.
- [ ] Requirements in [REQUIREMENTS.md](REQUIREMENTS.md) updated status/evidence; docs updated for behavior discoveries.
- [ ] `AGENTS.md`, `README.md`, `docs/ARCHITECTURE.md` reflect actual implementation state (not plan-only).
- [ ] User reviewed milestone feedback batch; accepted or items tracked/deferred.

## M0 Checklist — Platform Boot

Detail: [plans/M0.md](plans/M0.md).

- [x] M0-01 Inspect sibling references (`UWP-ImGui-Frontend`, `x-files`) for proven UWP C++ manifest/build/swapchain; record chosen patterns. Evidence: `docs/plans/M0-NOTES.md` (2026-12-20).
- [x] M0-02 Remove old C# scaffold project/dependencies or replace project tree; update .sln/platform x64. Evidence: `docs/plans/M0-NOTES.md` and Debug MSIX/test run (2026-12-20).
- [x] M0-03 Create native UWP C++20 vcxproj + manifest (Identity, `runFullTrust`, `broadFileSystemAccess`, `removableStorage`, `expandedResources`, logo assets). Evidence: `X-Amp/CMakeLists.txt`, `X-Amp/Package.appxmanifest`, `AppPackages/X-Amp_0.1.0.6_x64.zip` (2026-12-31).
- [x] M0-04 Vendored ImGui commit pinned + D3D12 backend; render initial themed test frame; resize/DPI baseline. Evidence: `X-Amp/third_party/imgui` (v1.89.5 WIP), `X-Amp/Platform/D3D12Renderer.*`, PC runtime log `first ImGui frame presented` (2026-12-31).
- [x] M0-05 App lifecycle (IFrameworkView/CoreApplication), suspend/resume hooks, clean exit. Evidence: `X-Amp/App/App.cpp` (MTA init, Suspending/Resuming, visibility/focus/device-lost handling) (2026-12-31).
- [x] M0-06 Gamepad polling + button/stick debug overlay + keyboard debug fallback; hotplug toast/log. Evidence: `X-Amp/Core/GamepadLogic.*`, `X-Amp/Platform/GamepadInput.*`, `X-Amp/UI/M0DebugOverlay.*`, 15 unit tests passing (2026-12-31).
- [x] M0-07 LocalState logger with rotation; startup environment log; test log path on Xbox. Evidence: `X-Amp/Core/LogRotation.h`, `X-Amp/Platform/Logger.*`, log rotation tests + PC `LocalState/logs/xamp.log` (2026-12-31; Xbox re-verify in M0-09).
- [x] M0-08 UWP build script (VS2022 MSBuild), tests console project skeleton, package script; CI workflow updated to build/package/test. Evidence: `scripts/build.ps1`, `scripts/package.ps1`, `scripts/clean.ps1`, `.github/workflows/ci.yml`, Debug+Release builds & 15/15 tests green (2026-12-31).
- [ ] M0-09 Xbox Developer Mode deploy (`DEPLOY-XBOX.md`) and boot/input/log proof for `0.1.0.6` D3D12/ImGui/Gamepad build (prior `0.1.0.3` boot proven).
- [ ] M0-10 M0 feedback and exit gate.

## M1 Checklist — Parity Playback Core

Slices in [plans/M1.md](plans/M1.md).

- [ ] M1-01 Platform spikes: FFmpeg DLL load + file decode; XAudio2 tone/stop/samples; explicit 48k format; direct file access on Xbox. Document empirical results.
- [ ] M1-02 Core formats registry (213 entries/categories) + tests.
- [ ] M1-03 Core config model/INI parser-writer/atomic service + tests + LocalState wiring.
- [ ] M1-04 Core playlist/M3U8/browser model + filesystem service + tests; browser UI modal.
- [ ] M1-05 Source-read tui audio/playlist/ui semantics task (key table, advance, failure, browser behavior, analyzer tap) & doc updates.
- [ ] M1-06 FFmpeg decoder + metadata probe + custom AVIO fallback if needed; decode tier A initial formats proven; errors visible.
- [ ] M1-07 XAudio2 output service: buffer pool/callback/ring/position/device loss basic; audible WAV/MP3/FLAC/OGG/Opus/M4A.
- [ ] M1-08 DSP: 10-band EQ/preamp/bypass/presets/curve/balance/volume/mute with click-free ramps + tests.
- [ ] M1-09 Analyzer engine: FFT 32 bands/peaks/VU/phase/scope/waterfall history/tracker snapshot ring + tests.
- [ ] M1-10 Demo synth port (12 demos) producing PCM/AdTracker data; playable demo list.
- [ ] M1-11 UI shell + Deck/LCD/transport/mix/hints/toasts/Deck Actions + theme token table six themes.
- [ ] M1-12 Playlist panel + actions (play/remove/repeat/shuffle/clear), M3U8 save/restore.
- [ ] M1-13 EQ panel + curve/faders/presets/bypass + controller adjust.
- [ ] M1-14 Visualizers FFT/TRK/CRT/WFL + mode switching, all themes sanity.
- [ ] M1-15 Autosave/restore (10 s/config/playlist/resume flags) basic (before M2 polish).
- [ ] M1-16 Controller-only walkthrough, error cases, suspend sanity, performance/audio soak first pass.
- [ ] M1-17 M1 feedback and exit gate.

## M2 Checklist — Parity Finish and Hardening

Detail: [plans/M2.md](plans/M2.md).

- [ ] M2-01 Welcome primer, Help, About, full Preferences (all settings, reset confirm, save/close).
- [ ] M2-02 Loading/empty/buffering/disconnected/error state polish; toast queue rules.
- [ ] M2-03 Suspend/resume exact flush; device loss/reinit recovery; playlist scan cancel; session restore edge matrix.
- [ ] M2-04 Controller hotplug/held-button/focus loss/resume edge tests; hints completeness; focus trap tests.
- [ ] M2-05 PC keyboard shortcuts parity + mouse click/drag/wheel + cursor auto-hide tests.
- [ ] M2-06 Responsive scale verification 720p/1080p/1440p/4K and all themes contrast/readability pass; fix clipping.
- [ ] M2-07 Recursive folder scan prompt/cap/error behavior; large directory performance.
- [ ] M2-08 Logging rotation/crash guard; release package metadata/licenses/notices; no debug overlay release.
- [ ] M2-09 Automated test expansion + CI packaging; release artifact validation.
- [ ] M2-10 M2 feedback and exit gate.

## M3 Checklist — Formats and Synth Depth

Detail: [plans/M3.md](plans/M3.md).

- [ ] M3-01 Source-read tui `midi.zig`/`synth.zig` tracker behavior; extract engine names/order/tables/tests.
- [ ] M3-02 MIDI parser tests (SMF timing, events, running status, malformed rejection).
- [ ] M3-03 Port six MIDI synth engines + engine selection + MIDI probe/duration/subsong info.
- [ ] M3-04 Tracker/console/retro native library spikes (libopenmpt, libgme, vgmstream, ZXTune/SID/etc.): build/license/runtime/Xbox proof per library; record supported/unsupported.
- [ ] M3-05 Integrate validated libraries behind decoder interface; update registry availability and format decoder table.
- [ ] M3-06 Subsong API/UI prev-next navigation for supported formats; tests.
- [ ] M3-07 Format fixture matrix on PC/Xbox logs; unsupported formats visibly rejected; docs complete.
- [ ] M3-08 Performance/stability soak regression; final v2 user acceptance walkthrough.
- [ ] M3-09 M3 feedback and v2 release gate.

## M4 Backlog (not v2)

See [plans/M4.md](plans/M4.md); gate requires explicit user approval and milestone-specific spike evidence.
