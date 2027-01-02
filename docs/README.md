# X-Amp documentation

For people working on X-Amp. To install and use it, see the [main README](../README.md).

| Document | Purpose |
|---|---|
| [SPEC.md](SPEC.md) | Product scope, goals/non-goals, principles, gates |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Modules, threads, pipelines, dependencies, failure handling |
| [REQUIREMENTS.md](REQUIREMENTS.md) | Testable functional/non-functional requirements + priorities |
| [FEATURES.md](FEATURES.md) | Full feature inventory, tui parity IDs, legacy backlog, status |
| [FORMATS.md](FORMATS.md) | 213-extension registry plan, decoder tiers, validation rules |
| [PLAYBACK.md](PLAYBACK.md) | FFmpeg decode, XAudio2 output, ring buffer, DSP/analyzer, synth engines |
| [VISUALIZERS.md](VISUALIZERS.md) | FFT/AdTracker/CRT/Waterfall rendering design |
| [UI-DESIGN.md](UI-DESIGN.md) | 10-foot layout, screen anatomy, six themes, modals, rendering |
| [GAMEPAD.md](GAMEPAD.md) | Controller map, focus model, polling/hotplug, PC keyboard/mouse |
| [DATA-AND-FILES.md](DATA-AND-FILES.md) | LocalState files, config keys/defaults, M3U8, logging, file scan rules |
| [SOURCE-MAP.md](SOURCE-MAP.md) | tui-amp source file → X-Amp module mapping and port rules |
| [DECISIONS.md](DECISIONS.md) | Accepted/tentative/rejected decisions (ADRs) |
| [MILESTONES.md](MILESTONES.md) | Master milestones M0–M3 checklists + common exit gate |
| [ROADMAP.md](ROADMAP.md) | Phase/version sequence and working rhythm |
| [BUILD.md](BUILD.md) | Target toolchain, scripts, tests, CI |
| [DEPLOY-XBOX.md](DEPLOY-XBOX.md) | Xbox Developer Mode packaging/install/troubleshooting |
| [BACKGROUND-AUDIO.md](BACKGROUND-AUDIO.md) | Xbox Dev Mode background audio research, risks, references and implementation checklist |
| [STREAMING.md](STREAMING.md) | Deferred M4 network/streaming feasibility |
| [plans/NETWORK-FILES.md](plans/NETWORK-FILES.md) | Planned network files (SMB, SFTP, FTP/FTPS, WebDAV) and cloud storage: tasks, libraries, risks |
| [plans/](plans/) | M0/M1/M2/M3/M4 detailed tasks, live board, templates |

## Milestone Summary

| Milestone | Version | Outcome |
|---|---|---|
| M0 | 0.1.0 | Native UWP boots on Xbox/PC: ImGui/D3D12, controller polling, logs, packaging/CI/deploy |
| M1 | 0.2.0 | Working local player: decode/XAudio2, deck, browser, playlist, EQ, analyzer/VU, 4 visualizers, themes, demos, config/M3U8 |
| M2 | 0.3.0 | Parity completion: prefs/help/about/welcome, suspend/device recovery, PC keyboard/mouse, hardening, release QA |
| M3 | 0.4.0 | Format depth: MIDI + 6 synth engines, subsongs, UWP-proven tracker/console decoders, v2 gate |
| M4 | future | Backlog only: visualizer/Milkdrop upgrades, art/library, video, streaming/DLNA, skins |
