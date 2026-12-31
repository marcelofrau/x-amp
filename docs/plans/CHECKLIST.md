# Live Execution Checklist — X-Amp v2

**How to use:** update this file at milestone/slice boundaries and whenever a task completes or is deferred. Checkbox in `MILESTONES.md`/plans is the detailed checklist; this page is the quick status board. Evidence = command test/log/screenshot/user test note. Never mark done without evidence.

**Current status (2026-12-31):** **M1 (`v0.2.0.1`)** core playback & Winamp-inspired GUI implemented, unit-tested (29/29), packaged with FFmpeg 8.1.2 UWP DLLs, and PC-verified in AppContainer. Ready for combined **M0 + M1 Xbox Developer Mode** testing (playable 12 demos + local FFmpeg files, 10-band EQ, 4 visualizers, 6 themes, file browser, playlist/M3U8, preferences, and built-in M0 controller diagnostics modal).

## Board

| Milestone | Status | Version | Plan | Notes |
|---|---|---|---|---|
| M0 Native UWP boot | Implemented (Xbox check bundled with M1) | 0.1.0.6 | [plans/M0.md](M0.md) | Committed (`ba2095a`); M0 diagnostics accessible inside `0.2.0.1` via Deck Actions / `F12` |
| M1 Parity playback core | In progress (ready for Xbox QA) | 0.2.0.1 | [plans/M1.md](M1.md) | M1-01..M1-15 built & PC-verified (29/29 tests); awaiting Xbox playback/controller QA (`M1-16`/`M1-17`) |
| M2 Parity finish/QA | Not started | 0.3.0 | [plans/M2.md](M2.md) | Blocked by M1 exit gate |
| M3 Formats/MIDI | Not started | 0.4.0 | [plans/M3.md](M3.md) | Blocked by M2 |
| M4 Backlog | Deferred | — | [plans/M4.md](M4.md) | Not committed |

## Active Feedback / Backlog

| ID | Source (date/device/screen) | Item | Status | Evidence / notes |
|---|---|---|---|---|
| — | — | — | — | — |

## Evidence Index

| Date | Version | Test | Path/log/screenshot | Result |
|---|---|---|---|---|
| 2026-12-20 | 0.1.0.1–0.1.0.3 | M0-01/02 scaffold + Xbox boot | `docs/plans/M0-NOTES.md` | Pass (`presented Hello, world!` on Xbox & PC) |
| 2026-12-31 | 0.1.0.6 | M0 Debug & Release build + 15 tests + PC UWP boot | `docs/plans/M0-NOTES.md` | Pass (0 warnings, 15/15 green, committed `ba2095a`) |
| 2026-12-31 | 0.2.0.1 | M1 Release build + 29 unit tests | `scripts/build.ps1`, `X-Amp.Tests.exe` | Pass (0 warnings, 29/29 green) |
| 2026-12-31 | 0.2.0.1 | M1 Release MSIX + ZIP w/ FFmpeg 8.1.2 DLLs | `AppPackages/X-Amp_0.2.0.1_x64.zip` | Pass (4 FFmpeg DLLs + Lato font + signed MSIX) |
| 2026-12-31 | 0.2.0.1 | M1 PC UWP runtime boot (FFmpeg + XAudio2 + D3D12 + Winamp GUI) | `LocalState/logs/xamp.log` (see `M1-NOTES.md`) | Pass (`formats=213`, `XAudio2 initialized`, `first ImGui frame presented`) |

## Blockers / Risks Under Watch

- Xbox hardware QA (`0.2.0.1`): verify audible XAudio2 playback on TV/headset, USB drive enumeration & FFmpeg file decode on Xbox, all controller buttons (`View`/`Menu`/triggers/sticks), safe-area framing, and Guide suspend/resume.
- M3 spikes: native tracker/console libs build/license/runtime on UWP (may narrow format list).

## Update Rules

1. At end of each slice: update board status/notes; add evidence row; move user feedback items.
2. Deferral must include reason + where documented; no silent drops.
3. Plan changes discovered during implementation update relevant docs + this board note; old wrong approach recorded in M*-NOTES not erased.
4. Keep this file concise; put live testing details in milestone notes (`docs/plans/M*-NOTES.md`).
