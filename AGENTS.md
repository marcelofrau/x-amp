# AGENTS.md — X-Amp

Gamepad-first native media player for Xbox Developer Mode and Windows 10/11 (UWP x64). Winamp/AIMP-inspired UI ported from `tui-amp` to C++20 + Direct3D 12 + Dear ImGui + XAudio2 + FFmpeg.

## Quick Facts

- **Stack:** Native C++20 UWP + CMake + Direct3D 12 + Dear ImGui (vendored) + WGI Gamepad (+ XAudio2 & FFmpeg in M1)
- **Target:** Xbox Series S/X (Developer Mode) + Windows 10/11 PC
- **SDK:** Windows SDK 10.0.26100.0 (UAP min `10.0.19041.0`)
- **Platform:** x64 only
- **License:** GPL-3.0 (vendored ImGui: MIT; Lato Medium: SIL OFL 1.1)

## Build Commands

```powershell
# Build Debug x64 + run unit tests
pwsh ./scripts/build.ps1

# Build Release x64 + run unit tests
pwsh ./scripts/build.ps1 -Configuration Release

# Package signed Release x64 MSIX + ZIP archive
pwsh ./scripts/package.ps1

# Deploy to Xbox Developer Mode (requires .env)
pwsh ./scripts/deploy-xbox.ps1 -Build -SkipCertificateCheck

# Clean build outputs (preserves LocalState)
pwsh ./scripts/clean.ps1
```

## Project Structure

```text
X-Amp/
├── App/              # wWinMain, IFrameworkView lifecycle, frame loop
├── Core/             # Platform-neutral C++20 (unit-tested without WinRT)
├── Platform/         # D3D12Renderer, GamepadInput (WGI), Logger (LocalState)
├── UI/               # ImGui screens/widgets (M0DebugOverlay -> Deck/EQ/Playlist in M1)
├── Audio/            # XAudio2, FFmpeg decoder, DSP/analyzer (M1+)
├── Navigation/       # Semantic input routing & focus scopes (M1+)
├── Assets/           # UWP tiles/splash + bundled Lato-Medium.ttf + OFL.txt
├── third_party/imgui/# Vendored Dear ImGui v1.89.5 WIP + DX12 backend
└── Package.appxmanifest
tests/X-Amp.Tests/    # Native desktop C++20 console test runner
scripts/              # build.ps1, package.ps1, deploy-xbox.ps1, clean.ps1, open-vs.ps1
docs/                 # Architecture, specs, roadmap, and milestone plans (M0–M4)
legacy-csharp-scaffold/ # Archived initial C# XAML scaffold (not built)
```

## Architecture & Milestones

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/ROADMAP.md](docs/ROADMAP.md), and [docs/plans/CHECKLIST.md](docs/plans/CHECKLIST.md).

**Layers (dependency rules):**
1. **Core** — Pure C++20 logic (no WinRT/Windows headers); unit-tested in `X-Amp.Tests.exe`
2. **Platform** — D3D12 swap chain + ImGui DX12 backend, WGI Gamepad polling, LocalState Logger (2 MB rotation), Win32 FromApp file I/O (M1)
3. **Audio** — FFmpeg decode, DSP/EQ/analyzer, XAudio2 output (M1+)
4. **Navigation** — Fixed controller mapping, repeat timers, focus routing
5. **UI** — ImGui presentation layer (virtual 1920x1080 scaled layout, themes, visualizers)

## Key Decisions

- **Native C++20 UWP (no XAML / no C#)** — Proven Xbox Dev Mode path with full control over D3D12, XAudio2, and raw FFmpeg libraries
- **MTA `winrt::init_apartment()`** — Required in `wWinMain`; STA caused `0x8027025B` activation failures on Xbox/Windows
- **Visual Studio 2022 pinned in scripts** — `scripts/common.ps1` selects VS2022 (`[17.0,18.0)`) explicitly via `vswhere`

## CI/CD

GitHub Actions at `.github/workflows/ci.yml`:
- Builds Release x64 via `scripts/build.ps1`, runs `X-Amp.Tests.exe`, packages signed MSIX/ZIP via `scripts/package.ps1`
- Uploads `AppPackages/*.zip` artifact; `v*` tags publish GitHub Releases
