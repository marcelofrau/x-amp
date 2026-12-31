# X-Amp v2 - Implementation Plan

![X-Amp social preview](docs/social-preview.jpg)

**Status:** The native C++20 UWP x64 scaffold builds and installs in Xbox Developer Mode. Playback and the player UI are still planned. The rewrite targets feature parity with sibling `tui-amp` (commit `69475d3`) on Xbox and Windows.

## Build and Deploy

```powershell
pwsh ./scripts/open-vs.ps1          # Generate and open build/app-x64/X-Amp.sln
pwsh ./scripts/build.ps1            # Build Debug x64 and run the native tests
pwsh ./scripts/package.ps1          # Build and sign a Release x64 MSIX
pwsh ./scripts/deploy-xbox.ps1 -SkipCertificateCheck  # Use Device Portal settings in .env
```

See [Build](docs/BUILD.md) for Visual Studio setup and [Xbox deployment](docs/DEPLOY-XBOX.md) for local Device Portal settings and installation steps.

## Documentation Map

| Document | Purpose |
|---|---|
| [docs/SPEC.md](docs/SPEC.md) | Product scope, goals/non-goals, principles, gates |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Modules, threads, pipelines, dependencies, failure handling |
| [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) | Testable functional/non-functional requirements + priorities |
| [docs/FEATURES.md](docs/FEATURES.md) | Full feature inventory, tui parity IDs, legacy backlog, status |
| [docs/FORMATS.md](docs/FORMATS.md) | 213-extension registry plan, decoder tiers, validation rules |
| [docs/PLAYBACK.md](docs/PLAYBACK.md) | FFmpeg decode, XAudio2 output, ring buffer, DSP/analyzer, synth engines |
| [docs/VISUALIZERS.md](docs/VISUALIZERS.md) | FFT/AdTracker/CRT/Waterfall rendering design |
| [docs/UI-DESIGN.md](docs/UI-DESIGN.md) | 10-foot layout, screen anatomy, six themes, modals, rendering |
| [docs/GAMEPAD.md](docs/GAMEPAD.md) | Controller map, focus model, polling/hotplug, PC keyboard/mouse |
| [docs/DATA-AND-FILES.md](docs/DATA-AND-FILES.md) | LocalState files, config keys/defaults, M3U8, logging, file scan rules |
| [docs/SOURCE-MAP.md](docs/SOURCE-MAP.md) | tui-amp source file → X-Amp module mapping and port rules |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Accepted/tentative/rejected decisions (ADRs) |
| [docs/MILESTONES.md](docs/MILESTONES.md) | Master milestones M0–M3 checklists + common exit gate |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Phase/version sequence and working rhythm |
| [docs/BUILD.md](docs/BUILD.md) | Target toolchain, scripts, tests, CI |
| [docs/DEPLOY-XBOX.md](docs/DEPLOY-XBOX.md) | Xbox Developer Mode packaging/install/troubleshooting |
| [docs/STREAMING.md](docs/STREAMING.md) | Deferred M4 network/streaming feasibility |
| [docs/plans/](docs/plans/) | M0/M1/M2/M3/M4 detailed tasks, live board, templates |

## Milestone Summary

| Milestone | Version | Outcome |
|---|---|---|
| M0 | 0.1.0 | Native UWP boots on Xbox/PC: ImGui/D3D12, controller polling, logs, packaging/CI/deploy |
| M1 | 0.2.0 | Working local player: decode/XAudio2, deck, browser, playlist, EQ, analyzer/VU, 4 visualizers, themes, demos, config/M3U8 |
| M2 | 0.3.0 | Parity completion: prefs/help/about/welcome, suspend/device recovery, PC keyboard/mouse, hardening, release QA |
| M3 | 0.4.0 | Format depth: MIDI + 6 synth engines, subsongs, UWP-proven tracker/console decoders, v2 gate |
| M4 | future | Backlog only: visualizer/Milkdrop upgrades, art/library, video, streaming/DLNA, skins |

## Reference Projects

- Behavior/features: `H:\Workspace\tui-amp` (commit `69475d3`, GPL-3.0).
- Proven UWP patterns: sibling `x-files-uwp` (file access/drives), `UWP-ImGui-Frontend` (CoreApplication + D3D12 + ImGui + WGI gamepad).

## License

GPL-3.0 (X-Amp project). Third-party notices for FFmpeg, ImGui, Lato, and any M3 native decoders to be packaged when dependencies land.
