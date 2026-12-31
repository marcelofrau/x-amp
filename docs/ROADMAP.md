# Roadmap — X-Amp

**Baseline:** planning docs authored 2026-12-20; no native implementation yet. Reference: `tui-amp` commit `69475d3`, X-Amp base commit `a3016dd`. This roadmap is the high-level sequence; detailed checklists live in [MILESTONES.md](MILESTONES.md) and [plans/](plans/).

```mermaid
flowchart LR
    M0["M0 Native UWP boot<br/>0.1.0 · build/render/input/log/package"] --> M1["M1 Parity core<br/>0.2.0 · playback/DSP/UI themes/browser/demos"]
    M1 --> M2["M2 Parity finish<br/>0.3.0 · prefs/help/lifecycle/QA"]
    M2 --> M3["M3 Format depth<br/>0.4.0 · MIDI/subsongs/native decoders"]
    M3 --> V2["X-Amp v2<br/>verify on Xbox + PC"]
    V2 -. optional .-> M4["M4 Backlog<br/>video/art/streaming/visualizers"]
```

## Phases

| Phase | Version target | Focus | Primary user-visible result |
|---|---|---|---|
| M0 | 0.1.0 | Native C++20 x64 UWP, ImGui/D3D12 boot, controller polling debug, logs, packaging/CI/deploy | App opens on Xbox with live pad state overlay |
| M1 | 0.2.0 | FFmpeg decode→XAudio2, DSP EQ/analyzer, deck/playlist/EQ/browser UI, 4 visualizers, 6 themes, 12 demos, config/M3U8 | Play local music controller-only with full Winamp deck look and visuals |
| M2 | 0.3.0 | Welcome/Help/About, full Preferences, suspend/resume/device loss, PC keyboard/mouse, responsive/contrast QA, logging/notices | Complete parity feature set, stable daily-use build, release artifacts |
| M3 | 0.4.0 | MIDI + six synth engines, native tracker/console decoders where UWP-proven, subsongs, format validation | Broad local format coverage and v2 acceptance |
| M4 | future | Backlog epics: upgrades to visuals, art/metadata, library, video, network streaming/DLNA, skins/remap/localization | Only after v2 + user approval |

## Release/Version Rules

- `Major.Minor.Patch.BuildCounter`; auto-increment build counter on native build; tags `v*` release.
- M0 starts 0.1.0.<counter>, M1 0.2.0, M2 0.3.0, M3 0.4.0 (numeric values updated if project convention says otherwise; do not reset counter unexpectedly).
- A milestone is complete only through its exit gate checklist with evidence on hardware and user feedback handled.

## Working Rhythm

- Each slice/task executed autonomously inside approved plan scope; report progress concisely when useful.
- User manual tests on Xbox/PC in batches; every reported item added to checklist/backlog, never silently dropped; remaining items explicit in status.
- Source-read tasks precede ports where behavior is uncertain; empirical spikes precede risky platform assumptions.
- Docs kept current as implementation discovers facts; wrong turns/failed approaches recorded in notes/decisions to prevent repeats.
- For format/decoder/library work, prove build + license + Xbox runtime before promising; record unsupported formats honestly.

## Immediate Next Step

User gives go for M0. Execute `plans/M0.md` tasks sequentially, starting sibling reference inspection + native project setup + D3D12/ImGui/CoreWindow frame + gamepad debug overlay; deliver first installable package for Xbox verification (controller/menu/View/LT/RT/quirk check, logs, screenshot).
