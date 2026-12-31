# Live Execution Checklist — X-Amp v2

**How to use:** update this file at milestone/slice boundaries and whenever a task completes or is deferred. Checkbox in `MILESTONES.md`/plans is the detailed checklist; this page is the quick status board. Evidence = command test/log/screenshot/user test note. Never mark done without evidence.

**Current status (2026-12-31):** M0 native UWP implementation (`0.1.0.6`) built, unit-tested (15/15), packaged, and runtime-verified on Windows PC (D3D12 + vendored ImGui + Lato + WGI Gamepad overlay + LocalState log rotation + CI). Awaiting Xbox Developer Mode hardware verification (`M0-09`) and user sign-off (`M0-10`) to close M0 and start M1.

## Board

| Milestone | Status | Version | Plan | Notes |
|---|---|---|---|---|
| M0 Native UWP boot | In progress (ready for Xbox QA) | 0.1.0.6 | [plans/M0.md](M0.md) | M0-01..M0-08 complete & PC-verified; pending Xbox controller/suspend check (`M0-09`) |
| M1 Parity playback core | Not started | 0.2.0 | [plans/M1.md](M1.md) | Blocked by M0 exit gate |
| M2 Parity finish/QA | Not started | 0.3.0 | [plans/M2.md](M2.md) | Blocked by M1 |
| M3 Formats/MIDI | Not started | 0.4.0 | [plans/M3.md](M3.md) | Blocked by M2 |
| M4 Backlog | Deferred | — | [plans/M4.md](M4.md) | Not committed |

## Active Feedback / Backlog

(Track every user-reported item here with status: open / in progress / done / deferred+reason. Empty until M0 verification.)

| ID | Source (date/device/screen) | Item | Status | Evidence / notes |
|---|---|---|---|---|
| — | — | — | — | — |

## Evidence Index

| Date | Version | Test | Path/log/screenshot | Result |
|---|---|---|---|---|
| 2026-12-20 | 0.1.0.1–0.1.0.3 | M0-01/02 scaffold + Xbox boot | `docs/plans/M0-NOTES.md` | Pass (`presented Hello, world!` on Xbox & PC) |
| 2026-12-31 | 0.1.0.6 | Debug & Release build + 15 unit tests | `scripts/build.ps1`, `X-Amp.Tests.exe` | Pass (0 warnings, 15/15 green) |
| 2026-12-31 | 0.1.0.6 | Release MSIX + ZIP package | `AppPackages/X-Amp_0.1.0.6_x64.zip` | Pass (signed MSIX + deps + Lato font verified) |
| 2026-12-31 | 0.1.0.6 | PC UWP runtime boot (D3D12 + ImGui + WGI + Logger) | `LocalState/logs/xamp.log` (see `M0-NOTES.md`) | Pass (`first ImGui frame presented`, D3D12 FL 12_1) |

## Blockers / Risks Under Watch

- M0-09 Xbox verification: confirm `View`/`Menu`/triggers/sticks delivery on Xbox Dev Mode (`0.1.0.6`), hotplug, and Guide suspend/resume recovery.
- M1 spikes: T-01 XAudio2 pause-buffer behavior; T-02 FFmpeg UWP DLL loading/file access; T-03 master format; T-04 CoreWindow swap chain (proven on PC, verify Xbox); T-06 tui source semantics audit.
- M3 spikes: native tracker/console libs build/license/runtime on UWP (may narrow format list).

## Update Rules

1. At end of each slice: update board status/notes; add evidence row; move user feedback items.
2. Deferral must include reason + where documented; no silent drops.
3. Plan changes discovered during implementation update relevant docs + this board note; old wrong approach recorded in M*-NOTES not erased.
4. Keep this file concise; put live testing details in milestone notes (`docs/plans/M*-NOTES.md`).
