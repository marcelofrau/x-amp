# Roadmap — X-Amp

## Versioning

`Major.Minor.Patch.BuildCounter` (e.g., `0.1.0.42`)

| Change | Example |
|--------|---------|
| Feature | 0.1.0 → 0.2.0 |
| Bugfix | 0.2.0 → 0.2.1 |
| Breaking | 0.x → 1.0.0 |

## Milestones

### M0: Scaffold ✅
**Status:** In Progress
**Goal:** Project structure, documentation, CI/CD

- [x] Create project structure
- [x] Create .sln and .csproj
- [x] Create App.xaml boilerplate
- [x] Create documentation (ARCHITECTURE, SPEC, ROADMAP, DECISIONS)
- [x] Create CI workflow
- [x] Create build scripts
- [x] Create .gitignore and .editorconfig
- [ ] Verify project builds
- [ ] Initialize git repo
- [ ] Create initial commit

---

### M1: Core Playback
**Status:** Pending
**Goal:** Audio plays, transport works, gamepad navigates

**Deliverables:**
- [ ] IPlaybackEngine interface
- [ ] NativePlaybackEngine (Windows.Media.Playback)
- [ ] PlaybackManager (queue, current track)
- [ ] AudioAnalyzer (FFT, beat detection)
- [ ] GamepadInputService (port from x-files)
- [ ] INavigable interface (port from x-files)
- [ ] Basic transport controls (play/pause/stop/next/prev)
- [ ] Volume control (right stick)
- [ ] Seek (shoulder buttons)

**Files to create:**
- `Core/Playback/IPlaybackEngine.cs`
- `Core/Playback/NativePlaybackEngine.cs`
- `Core/Playback/PlaybackManager.cs`
- `Core/Analyzer/IAudioAnalyzer.cs`
- `Core/Analyzer/AudioAnalyzer.cs`
- `Core/Analyzer/FftHelper.cs`
- `Navigation/INavigable.cs`
- `Navigation/GamepadInputService.cs`
- `UI/Controls/TransportControls.xaml`

---

### M2: Now Playing UI
**Status:** Pending
**Goal:** Winamp-like player screen with album art

**Deliverables:**
- [ ] NowPlayingPage layout (album art + info + visualizer + controls)
- [ ] AlbumArtDisplay control
- [ ] TrackInfoPanel control
- [ ] SeekBar control
- [ ] VolumeControl control
- [ ] GamepadLegend control
- [ ] NavigationOverlay (slide-in menu)
- [ ] ShellNavigation (view routing)
- [ ] AmpDark theme

**Files to create:**
- `UI/Views/NowPlayingPage.xaml`
- `UI/Controls/AlbumArtDisplay.xaml`
- `UI/Controls/TrackInfoPanel.xaml`
- `UI/Controls/SeekBar.xaml`
- `UI/Controls/VolumeControl.xaml`
- `UI/Controls/GamepadLegend.xaml`
- `UI/Controls/NavigationOverlay.xaml`
- `Navigation/ShellNavigation.cs`
- `UI/Themes/AmpDark.xaml`

---

### M3: Playlist
**Status:** Pending
**Goal:** Create, edit, save, load playlists

**Deliverables:**
- [ ] IPlaylistManager interface
- [ ] PlaylistManager implementation
- [ ] PlaylistEntry model
- [ ] PlaylistSerializer (JSON)
- [ ] PlaylistPage UI
- [ ] SQLite database setup
- [ ] Shuffle (Fisher-Yates)
- [ ] Repeat modes (none, one, all)

**Files to create:**
- `Core/Playlist/IPlaylistManager.cs`
- `Core/Playlist/PlaylistManager.cs`
- `Core/Playlist/PlaylistEntry.cs`
- `Core/Playlist/PlaylistSerializer.cs`
- `UI/Views/PlaylistPage.xaml`

---

### M4: Browser
**Status:** Pending
**Goal:** Navigate and select files with gamepad

**Deliverables:**
- [ ] IFileBrowser interface
- [ ] FileBrowserService implementation
- [ ] BrowserPage UI (simplified list view)
- [ ] Folder navigation with D-pad
- [ ] File type filtering
- [ ] Inline metadata preview

**Files to create:**
- `Services/IFileBrowser.cs`
- `Services/FileBrowserService.cs`
- `UI/Views/BrowserPage.xaml`

---

### M5: Visualizers
**Status:** Pending
**Goal:** Audio-reactive visualizations fullscreen

**Deliverables:**
- [ ] IAudioVisualizer interface
- [ ] AudioVisualizerBase class
- [ ] AudioData model
- [ ] VisualizerRegistry
- [ ] PostProcessPipeline (Milkdrop effects)
- [ ] Port 23 visualizers from x-files
- [ ] VisualizerPage (fullscreen)
- [ ] HLSL shaders (port from x-files)
- [ ] View button cycles visualizers

**Files to create:**
- `Visualizers/IAudioVisualizer.cs`
- `Visualizers/AudioVisualizerBase.cs`
- `Visualizers/AudioData.cs`
- `Visualizers/VisualizerRegistry.cs`
- `Visualizers/PostProcessPipeline.cs`
- `Visualizers/Visualizers/*.cs` (23 files)
- `Visualizers/Shaders/*.hlsl`
- `UI/Views/VisualizerPage.xaml`

---

### M6: Equalizer
**Status:** Pending
**Goal:** Graphic EQ with presets

**Deliverables:**
- [ ] IEqualizer interface
- [ ] AudioGraphEqualizer implementation
- [ ] EqualizerPage UI
- [ ] 10-band sliders
- [ ] Preset selector (Flat, Rock, Pop, etc.)
- [ ] Custom preset save/load

**Files to create:**
- `Core/Equalizer/IEqualizer.cs`
- `Core/Equalizer/AudioGraphEqualizer.cs`
- `UI/Views/EqualizerPage.xaml`

---

### M7: Video
**Status:** Pending
**Goal:** Play video files with controls

**Deliverables:**
- [ ] VideoPlaybackEngine
- [ ] VideoPlayerPage
- [ ] Audio track selector
- [ ] Subtitle support
- [ ] Fullscreen toggle

**Files to create:**
- `Core/Playback/VideoPlaybackEngine.cs`
- `UI/Views/VideoPlayerPage.xaml`

---

### M8: Metadata Enrichment
**Status:** Pending
**Goal:** Fetch album art and info from streaming services

**Deliverables:**
- [ ] IMetadataProvider interface
- [ ] SpotifyMetadataProvider
- [ ] DeezerMetadataProvider
- [ ] MetadataAggregator
- [ ] CoverArtCache (SQLite)
- [ ] Settings for API credentials

**Files to create:**
- `Core/Metadata/IMetadataProvider.cs`
- `Core/Metadata/SpotifyMetadataProvider.cs`
- `Core/Metadata/DeezerMetadataProvider.cs`
- `Core/Metadata/MetadataAggregator.cs`
- `Core/Metadata/CoverArtCache.cs`

---

### M9: DLNA/UPnP
**Status:** Pending
**Goal:** Stream from network media servers

**Deliverables:**
- [ ] DLNADiscoveryService
- [ ] DLNAPlaybackEngine
- [ ] Server browser UI
- [ ] HTTP streaming playback

**Files to create:**
- `Services/DLNADiscoveryService.cs`
- `Core/Playback/DLNAPlaybackEngine.cs`

---

### M10: Polish
**Status:** Pending
**Goal:** Production-ready, Xbox-deployable

**Deliverables:**
- [ ] AmpNeon theme
- [ ] Animations and transitions
- [ ] Edge case handling
- [ ] Performance optimization
- [ ] Xbox deployment testing
- [ ] User documentation
- [ ] Release notes

---

## Future Ideas

- [ ] 3D visualizers (Vortice.Direct3D11)
- [ ] Milkdrop preset format support
- [ ] FFmpeg playback engine
- [ ] SMB/UNC file access
- [ ] Custom skins/themes
- [ ] Keyboard/mouse support
- [ ] Multi-language support
- [ ] Plugin system
