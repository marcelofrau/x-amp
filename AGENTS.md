# AGENTS.md — X-Amp

Gamepad-first media player for Xbox (UWP). Winamp/AIMP-inspired UI with Milkdrop visualizers.

## Quick Facts

- **Stack:** UWP + C# + XAML + Win2D + Vortice (DirectX)
- **Target:** Xbox Series S/X (dev mode) + Windows 10 PC
- **SDK:** UAP 10.0.19041.0 (min 17763)
- **Platform:** x64 only
- **License:** GPL-3.0

## Build Commands

```powershell
# Local dev build
./scripts/build.ps1

# Release build
./scripts/build.ps1 -Configuration Release

# Package for Xbox deploy
./scripts/package.ps1

# Clean
./scripts/clean.ps1
```

Or directly with MSBuild:
```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" "X-Amp.sln" /p:Configuration=Debug /p:Platform=x64 /v:minimal
```

## Project Structure

```
X-Amp/
├── Core/
│   ├── Playback/      # IPlaybackEngine + implementations
│   ├── Playlist/      # Playlist management
│   ├── Equalizer/     # Audio EQ
│   ├── Analyzer/      # FFT + beat detection
│   ├── Metadata/      # Track metadata
│   └── Library/       # Media library index
├── UI/
│   ├── Views/         # XAML pages
│   ├── Controls/      # Custom controls
│   └── Themes/        # XAML styles
├── Visualizers/
│   ├── Visualizers/   # 2D/3D visualizer implementations
│   └── Shaders/       # HLSL shaders
├── Navigation/        # Gamepad input handling
├── Services/          # File browser, settings
├── Settings/          # App configuration
└── Assets/            # Icons, fonts, gamepad images
```

## Architecture

See `docs/ARCHITECTURE.md` for full 5-layer architecture.

**Layers:**
1. **Core** — Playback engines, playlist, equalizer, metadata
2. **Visualizers** — Win2D + DirectX rendering
3. **UI** — XAML views and controls
4. **Navigation** — Gamepad input routing
5. **Services** — File browser, settings, library

## Key Decisions

- **UWP, not WinUI 3** — Required for Xbox dev mode deployment
- **Win2D for 2D, Vortice for 3D** — Win2D mature for 2D; Vortice modern DirectX wrapper
- **Pluggable playback** — Start with native, swap to FFmpeg later
- **Overlay UI** — Compact main view with slide-in navigation for TV

## Gamepad Mapping

| Button | Action |
|--------|--------|
| D-pad / Left Stick | Navigate |
| A | Select / Play |
| B | Back / Close |
| Y | Context menu |
| X | Refresh |
| LB/RB | Page nav / Seek |
| LT/RT | Page nav |
| Right Stick | Scroll / Volume |
| Start | Settings |
| Select | Cycle visualizer |

## Versioning

`Major.Minor.Patch.BuildCounter` (e.g., `0.1.0.42`)

- PreBuildEvent auto-increments build_counter.txt
- Tags `v*` trigger CI release

## CI/CD

GitHub Actions at `.github/workflows/ci.yml`:
- Build on push to main, tags, PRs
- Release on tag push
- Artifact: AppPackages/*.zip
