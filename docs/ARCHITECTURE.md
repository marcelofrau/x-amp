# Architecture — X-Amp

## Overview

X-Amp uses a **5-layer architecture** designed for testability, extensibility, and gamepad-first interaction on Xbox.

```
┌─────────────────────────────────────────────────────────────┐
│                    5. SERVICES                              │
│  FileBrowserService · SettingsService · MetadataService     │
├─────────────────────────────────────────────────────────────┤
│                    4. NAVIGATION                            │
│  GamepadInputService · INavigable · ShellNavigation         │
├─────────────────────────────────────────────────────────────┤
│                    3. UI                                    │
│  Views (XAML Pages) · Controls · Themes                    │
├─────────────────────────────────────────────────────────────┤
│                    2. VISUALIZERS                           │
│  IAudioVisualizer · Win2D · Vortice (3D) · Shaders          │
├─────────────────────────────────────────────────────────────┤
│                    1. CORE                                  │
│  Playback · Playlist · Equalizer · Analyzer · Metadata      │
└─────────────────────────────────────────────────────────────┘
```

## Layer Details

### Layer 1: Core

The foundation. Pure business logic, no UI dependencies.

```
Core/
├── Playback/
│   ├── IPlaybackEngine.cs           # Interface for all playback engines
│   ├── NativePlaybackEngine.cs      # Windows.Media.Playback (MVP)
│   ├── FFmpegPlaybackEngine.cs      # FFmpeg via FFmpegAutoGen (phase 2)
│   ├── DLNAPlaybackEngine.cs        # DLNA streaming (phase 2)
│   └── PlaybackManager.cs           # Orchestrates engines, queue
├── Playlist/
│   ├── IPlaylistManager.cs
│   ├── PlaylistManager.cs           # CRUD, shuffle, repeat
│   ├── PlaylistEntry.cs             # Single track reference
│   └── PlaylistSerializer.cs        # JSON persistence
├── Equalizer/
│   ├── IEqualizer.cs
│   └── AudioGraphEqualizer.cs       # AudioGraph-based EQ
├── Analyzer/
│   ├── IAudioAnalyzer.cs
│   ├── AudioAnalyzer.cs             # FFT + beat detection
│   └── FftHelper.cs                 # FFT computation
├── Metadata/
│   ├── ITrackMetadata.cs
│   ├── TrackMetadata.cs             # Title, artist, album, art
│   ├── MetadataService.cs           # Aggregates from multiple sources
│   └── CoverArtCache.cs             # SQLite-backed image cache
└── Library/
    ├── IMediaLibrary.cs
    ├── MediaLibrary.cs              # Indexes local + network media
    └── MediaEntry.cs                # Single media file record
```

**Key interfaces:**
- `IPlaybackEngine` — Play, pause, seek, volume, events
- `IAudioAnalyzer` — Real-time FFT data, beat detection
- `IEqualizer` — Band control, presets

### Layer 2: Visualizers

Audio-reactive visual rendering.

```
Visualizers/
├── IAudioVisualizer.cs              # Visualizer contract
├── AudioVisualizerBase.cs           # Base class (CanvasAnimatedControl)
├── AudioData.cs                     # Frame snapshot (bands, FFT, beat)
├── VisualizerRegistry.cs            # Factory for all visualizers
├── PostProcessPipeline.cs           # Milkdrop-style effects
├── Visualizers/
│   ├── (23 visualizers from x-files)
│   └── (new visualizers)
└── Shaders/
    ├── RadialSpectrum.hlsl
    ├── Waveform.hlsl
    ├── Plasma.hlsl
    └── (future 3D shaders)
```

**Rendering stack:**
- **2D:** Win2D (`CanvasAnimatedControl`) — proven, mature
- **3D:** Vortice.Direct3D11 — modern DirectX wrapper, future use
- **Post-processing:** Milkdrop-style feedback trails, bloom, vignette

### Layer 3: UI

XAML views and controls.

```
UI/
├── Views/
│   ├── NowPlayingPage.xaml          # Main player screen
│   ├── PlaylistPage.xaml            # Playlist management
│   ├── BrowserPage.xaml             # File browser
│   ├── EqualizerPage.xaml           # EQ controls
│   └── VisualizerPage.xaml          # Fullscreen visualizer
├── Controls/
│   ├── TransportControls.xaml       # Play/Pause/Stop/Next/Prev
│   ├── VolumeControl.xaml
│   ├── SeekBar.xaml
│   ├── AlbumArtDisplay.xaml
│   ├── TrackInfoPanel.xaml
│   ├── NavigationOverlay.xaml       # Slide-in menu
│   ├── GamepadLegend.xaml
│   └── VisualizerSurface.xaml
└── Themes/
    ├── AmpDark.xaml                 # Primary dark theme
    └── AmpNeon.xaml                 # Neon/retro variant
```

**Design principles:**
- **10-foot UI:** Large text, high contrast, readable from couch
- **Overlay navigation:** Slide-in panel, never loses context
- **Gamepad-native:** XYFocus navigation, no tab-based focus

### Layer 4: Navigation

Gamepad input routing and focus management.

```
Navigation/
├── INavigable.cs                    # Semantic input contract
├── GamepadInputService.cs           # Polling, edge detection, repeat
└── ShellNavigation.cs               # View routing
```

**Input flow:**
1. `GamepadInputService` polls at 30fps
2. Detects button presses (edge detection)
3. Routes to active `INavigable` view
4. View handles semantic action (OnConfirm, OnBack, etc.)

### Layer 5: Services

Infrastructure and external integrations.

```
Services/
├── IFileBrowser.cs
├── FileBrowserService.cs            # Simplified file browser
├── ISettingsService.cs
└── SettingsService.cs               # App configuration
```

## Data Flow

```
User Input (Gamepad)
    ↓
GamepadInputService
    ↓
INavigable.OnConfirm() (etc.)
    ↓
UI View (handles navigation logic)
    ↓
Core (PlaybackManager, PlaylistManager, etc.)
    ↓
IPlaybackEngine (plays audio)
    ↓
AudioAnalyzer (FFT data)
    ↓
IAudioVisualizer (renders visualization)
    ↓
Win2D Canvas / Vortice SwapChain
```

## Threading Model

| Component | Thread | Notes |
|-----------|--------|-------|
| XAML UI | UI Thread | Standard UWP |
| Gamepad polling | UI Thread (DispatcherTimer) | 33ms interval |
| Audio playback | Background | AudioGraph manages |
| FFT analysis | AudioGraph callback | Real-time, lock-free |
| Visualizer rendering | UI Thread (Win2D) | 60fps target |
| Metadata fetch | Background | Async/await |
| File I/O | Background | Async/await |

## Extensibility Points

1. **IPlaybackEngine** — Add new playback backends (FFmpeg, DLNA, etc.)
2. **IAudioVisualizer** — Add new visualizers (register in VisualizerRegistry)
3. **IMetadataProvider** — Add new metadata sources (Spotify, Deezer, etc.)
4. **IEqualizer** — Add new EQ implementations
5. **Themes** — XAML resource dictionaries, hot-swappable

## Platform Constraints

| Constraint | Impact | Mitigation |
|------------|--------|------------|
| UWP sandbox | Limited file system access | Use StorageFile APIs, fallback to P/Invoke |
| Xbox x64 | No ARM support needed | Single platform target |
| Gamepad only | No mouse/keyboard in MVP | XYFocus navigation |
| TV display | 10-foot UI required | Large text, high contrast |
| Background audio | App suspension | EnteredBackground/LeavingBackground |
