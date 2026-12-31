# Live Execution Checklist — X-Amp v2

**How to use:** update this file at milestone/slice boundaries and whenever a task completes or is deferred. Checkbox in `MILESTONES.md`/plans is the detailed checklist; this page is the quick status board. Evidence = command test/log/screenshot/user test note. Never mark done without evidence.

**Current status (2026-12-20):** Plan/docs complete. Implementation NOT started. Current milestone: none — awaiting go for M0.

## Board

| Milestone | Status | Version | Plan | Notes |
|---|---|---|---|---|
| M0 Native UWP boot | In progress | 0.1.0 | [plans/M0.md](M0.md) | M0-01 reference/toolchain evidence complete |
| M1 Parity playback core | Not started | 0.2.0 | [plans/M1.md](M1.md) | Blocked by M0 |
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
| — | — | — | — | — |

## Blockers / Risks Under Watch

- M0 toolchain: confirm UWP MSBuild targets + native package setup on host.
- M1 spikes: T-01 XAudio2 pause-buffer behavior; T-02 FFmpeg UWP DLL loading/file access; T-03 master format; T-04 CoreWindow swap chain; T-06 tui source semantics audit.
- M3 spikes: native tracker/console libs build/license/runtime on UWP (may narrow format list).

## Update Rules

1. At end of each slice: update board status/notes; add evidence row; move user feedback items.
2. Deferral must include reason + where documented; no silent drops.
3. Plan changes discovered during implementation update relevant docs + this board note; old wrong approach recorded in M*-NOTES not erased.
4. Keep this file concise; put live testing details in milestone notes (`docs/plans/M*-NOTES.md`).
