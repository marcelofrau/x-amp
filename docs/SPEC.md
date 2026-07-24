# Specification — X-Amp

## Overview

X-Amp is a gamepad-first media player for Xbox (UWP) that combines the nostalgic aesthetics of Winamp and AIMP with modern features like audio visualizers and streaming metadata enrichment.

## Goals

1. **Gamepad-first** — Primary input is Xbox controller; mouse/keyboard optional
2. **TV-optimized** — 10-foot UI readable from couch distance
3. **Winamp-inspired** — Compact, dense UI with nostalgic visual language
4. **Extensible** — Pluggable playback, visualizers, metadata sources
5. **Xbox-native** — Runs in dev mode on Xbox Series S/X

## Non-Goals (MVP)

- ❌ Mouse/keyboard primary input
- ❌ Spotify/Deezer streaming playback (metadata only)
- ❌ Multi-user support
- ❌ Network file sharing (SMB/UNC)

## User Stories

### Music Playback
- **US-01:** As a user, I can play audio files from local storage
- **US-02:** As a user, I can pause, resume, and stop playback
- **US-03:** As a user, I can seek within a track
- **US-04:** As a user, I can adjust volume with right stick
- **US-05:** As a user, I can see current track info (title, artist, album, art)

### Playlists
- **US-10:** As a user, I can create playlists
- **US-11:** As a user, I can add tracks to playlists
- **US-12:** As a user, I can reorder tracks in playlists
- **US-13:** As a user, I can save and load playlists
- **US-14:** As a user, I can shuffle and repeat playlists

### Visualizers
- **US-20:** As a user, I can view audio-reactive visualizations
- **US-21:** As a user, I can cycle through visualization modes
- **US-22:** As a user, I can view visualizations fullscreen
- **US-23:** As a user, I can see Milkdrop-style post-processing effects

### Equalizer
- **US-30:** As a user, I can adjust equalizer bands
- **US-31:** As a user, I can select from preset EQ configurations
- **US-32:** As a user, I can save custom EQ presets

### Video
- **US-40:** As a user, I can play video files
- **US-41:** As a user, I can see video with transport controls
- **US-42:** As a user, I can select audio/subtitle tracks

### File Browser
- **US-50:** As a user, I can browse local storage
- **US-51:** As a user, I can navigate folders with gamepad
- **US-52:** As a user, I can select files to play

### Metadata
- **US-60:** As a user, I can see album art for tracks
- **US-61:** As a user, I can see track metadata (title, artist, album)
- **US-62:** As a user, I can search for tracks

## Functional Requirements

### FR-01: Audio Playback
- Support formats: MP3, FLAC, WAV, AAC, OGG, WMA
- Background audio continues when app is minimized
- System Media Transport Controls integration
- Queue management (add/remove/reorder)

### FR-02: Video Playback
- Support formats: MP4, MKV, AVI, MOV, WMV
- Fullscreen and inline modes
- Audio track selection
- Subtitle support (SRT, ASS)

### FR-03: Playlists
- SQLite-backed persistence
- Import/Export M3U, M3U8, PLS
- Maximum 10,000 tracks per playlist
- Shuffle algorithm: Fisher-Yates

### FR-04: Equalizer
- 10-band graphic equalizer (31Hz to 16kHz)
- Presets: Flat, Rock, Pop, Jazz, Classical, Dance, Bass Boost, Treble Boost
- Real-time audio processing via AudioGraph

### FR-05: Visualizers
- Minimum 20 visualization modes
- 60fps rendering target
- Milkdrop-style post-processing (bloom, vignette, feedback trails)
- Beat-reactive parameter modulation

### FR-06: Gamepad Input
- Full Xbox controller support
- D-pad navigation with repeat
- Analog stick navigation (0.5 deadzone)
- Shoulder button seek (5s increments)
- All actions accessible without keyboard

### FR-07: File Browser
- Browse local storage and USB drives
- Navigate folders with D-pad
- Preview metadata inline
- Filter by media type

### FR-08: Metadata
- Read ID3 tags (title, artist, album, year, track number)
- Fetch album art from cache or network
- Filename-based metadata guessing
- SQLite cache for network metadata

## Non-Functional Requirements

### NFR-01: Performance
- App launch: < 3 seconds
- Audio playback start: < 500ms
- Visualizer FPS: 60fps (2D), 30fps (3D)
- Memory usage: < 500MB typical

### NFR-02: Compatibility
- Windows 10 build 17763+ (min)
- Windows 10 build 19041+ (target)
- Xbox Series S/X (dev mode)
- x64 architecture only

### NFR-03: Accessibility
- High contrast theme option
- Minimum 16pt text size
- Screen reader support (basic)
- Color-blind friendly palette

### NFR-04: Reliability
- No crashes on malformed media files
- Graceful handling of missing codecs
- Auto-recovery from playback errors
- Log rotation (5 files, daily)

## MVP Scope (Phase 1)

| Feature | Included | Priority |
|---------|----------|----------|
| Audio playback (local) | ✅ | P0 |
| Transport controls | ✅ | P0 |
| Gamepad navigation | ✅ | P0 |
| Now Playing UI | ✅ | P0 |
| Playlist (basic) | ✅ | P0 |
| File browser (basic) | ✅ | P1 |
| Visualizers (23 from x-files) | ✅ | P1 |
| Metadata (ID3 tags) | ✅ | P1 |
| Equalizer | ❌ | Phase 2 |
| Video playback | ❌ | Phase 2 |
| DLNA streaming | ❌ | Phase 2 |
| Metadata enrichment | ❌ | Phase 2 |
| 3D visualizers | ❌ | Phase 3 |

## Done Criteria

A feature is "done" when:
1. Code compiles and runs on Xbox (dev mode)
2. Gamepad input works for all interactions
3. No crashes on normal usage
4. Performance meets NFR targets
5. Documentation updated
6. Code reviewed
7. CI passes
