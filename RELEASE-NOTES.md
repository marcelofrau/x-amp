# Release Notes — X-Amp

## v0.1.0 (Initial Release)

### Scaffold
- Project structure created
- UWP solution with Win2D, Vortice, Serilog, SQLite
- CI/CD pipeline (GitHub Actions)
- Build and packaging scripts
- Version auto-increment (PreBuildEvent)

### Documentation
- Architecture overview (5-layer)
- Functional specification
- Roadmap (11 milestones)
- 11 Architecture Decision Records
- Gamepad input mapping
- Playback engine design
- Visualizer system docs
- UI design guidelines
- Streaming capabilities

### What's Next (M1: Core Playback)
- IPlaybackEngine interface
- NativePlaybackEngine (Windows.Media.Playback)
- AudioAnalyzer (FFT + beat detection)
- GamepadInputService (from x-files)
- Transport controls
