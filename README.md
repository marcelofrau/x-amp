# X-Amp

**The media player your Xbox always needed.**

A gamepad-first media player for Xbox (UWP) inspired by Winamp and AIMP. Features a compact, TV-optimized UI with audio visualizers including Milkdrop-style effects.

## Features

- **Gamepad-first navigation** — Designed for couch gaming with Xbox controller
- **Winamp-inspired UI** — Compact, dense, nostalgic
- **Audio visualizers** — 23+ visualizations with Milkdrop post-processing
- **Playlist management** — Create, edit, save playlists
- **Equalizer** — Graphic EQ with presets
- **Video playback** — Full video support with transport controls
- **Metadata enrichment** — Album art and track info from Spotify/Deezer APIs
- **DLNA/UPnP** — Stream from Plex, Emby, Jellyfin servers
- **Background audio** — Continues playing with screen off

## Requirements

- Windows 10 (build 17763+) or Xbox Series S/X in Developer Mode
- Visual Studio 2022 with UWP workload
- Xbox Dev Mode activation (for console deployment)

## Build

```powershell
# Clone
git clone https://github.com/marcelofrau/x-amp.git
cd x-amp

# Build
./scripts/build.ps1

# Or open in Visual Studio
# X-Amp.sln
```

## Deploy to Xbox

1. Enable Developer Mode on your Xbox
2. Run `./scripts/package.ps1`
3. Sideload via Xbox Device Portal

See `docs/DEPLOY-XBOX.md` for detailed instructions.

## Project Structure

```
X-Amp/
├── Core/           # Playback, playlist, equalizer, metadata
├── UI/             # XAML views, controls, themes
├── Visualizers/    # 2D/3D audio visualizations
├── Navigation/     # Gamepad input handling
├── Services/       # File browser, settings
└── Assets/         # Icons, fonts, gamepad images
```

## Documentation

- [Architecture](docs/ARCHITECTURE.md) — 5-layer architecture overview
- [Specification](docs/SPEC.md) — Functional spec and MVP scope
- [Roadmap](docs/ROADMAP.md) — Development milestones
- [Decisions](docs/DECISIONS.md) — Architecture Decision Records
- [Gamepad](docs/GAMEPAD.md) — Controller mapping and input handling
- [Playback](docs/PLAYBACK.md) — Audio/video playback engine
- [Visualizers](docs/VISUALIZERS.md) — Audio visualization system
- [UI Design](docs/UI-DESIGN.md) — Visual design and theming
- [Streaming](docs/STREAMING.md) — DLNA and streaming services

## Tech Stack

- **Framework:** UWP + C# (.NET)
- **UI:** XAML + WinUI 2.x
- **Graphics:** Win2D (2D) + Vortice.Direct3D11 (3D)
- **Playback:** Windows.Media.Playback (pluggable, FFmpeg later)
- **Gamepad:** Windows.Gaming.Input
- **Logging:** Serilog
- **Data:** SQLite (playlists, metadata cache)

## License

GPL-3.0 — See [LICENSE](LICENSE) for details.

## Acknowledgments

- [Winamp](https://www.winamp.com/) — Classic media player that inspired the UI
- [AIMP](https://www.aimp.ru/) — Modern media player with great design
- [Milkdrop](https://en.wikipedia.org/wiki/MilkDrop) — Music visualization plugin
- [x-files-uwp](https://github.com/marcelofrau/x-files-uwp) — Gamepad input and visualizer code reused from this project
