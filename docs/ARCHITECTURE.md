# Architecture — X-Amp

**Status:** plan (not yet implemented). Native C++20 UWP rewrite. Baseline: `x-amp` commit `a3016dd`; reference: `tui-amp` commit `69475d3`.

## 1. What Is Being Built

X-Amp v2 is a gamepad-first media player for Xbox Developer Mode and Windows 10/11, packaged as UWP x64. It ports the complete implemented feature set of `tui-amp` (Winamp-style deck, DSP, equalizer, analyzer, four visualizers, playlist, file browser, config/resume, six themes, demos, MIDI) to a native C++ application rendered with ImGui over Direct3D 12 and output through XAudio2. FFmpeg is linked as raw libraries for decoding.

The existing C# XAML scaffold is not the base. It has no implemented playback, UI, browser, or visualizer code.

```mermaid
flowchart LR
    subgraph App["X-Amp.exe (UWP AppContainer, x64)"]
        UIMain["UI thread<br/>CoreWindow · ImGui · D3D12<br/>Input · AppState · Screens"]
        Audio["Audio render thread<br/>XAudio2 source voice · 48 kHz float stereo"]
        Decode["Decode/analysis thread<br/>FFmpeg · swresample · DSP · analyzer"]
        IO["I/O + metadata thread pool<br/>Win32 FromApp file APIs · probing"]
    end
    Pad["Windows.Gaming.Input.Gamepad"]
    Files["Local disk / USB<br/>broadFileSystemAccess"]
    AudioDev["Default audio endpoint"]
    Local["ApplicationData.LocalFolder<br/>config.ini · playlist.m3u8 · logs"]

    Pad --> UIMain
    Files --> IO --> Decode --> Audio --> AudioDev
    Decode -->|"analyzer snapshot (lock-free double buffer)"| UIMain
    UIMain -->|"transport commands (bounded queue)"| Decode
    Decode -->|"position/state (atomic snapshot)"| UIMain
    UIMain --> Local
```

## 2. Module Boundaries

```text
X-Amp/                         Native UWP app project
├── App/                       wWinMain, IFrameworkViewSource/View, lifecycle
├── Platform/
│   ├── D3D12Renderer.*        Device, swap chain, ImGui DX12 backend
│   ├── Win32FileSystem.*      FromApp APIs, drives, enumeration, read handles
│   ├── GamepadInput.*         WGI polling, edge/repeat, hotplug
│   └── Logger.*               LocalState log file + OutputDebugString
├── Audio/
│   ├── XAudio2Output.*        Voice management, buffers, clock
│   ├── FFmpegDecoder.*        avformat/avcodec/swresample, custom AVIO
│   ├── AudioEngine.*          Transport, queue/decode loop, rolling buffer
│   ├── MetadataProbe.*        Tags + stream facts
│   └── Synth/                 DemoSynth (M1), MIDI synth + engines (M3)
├── Core/                      Platform-neutral C++20 (unit-testable)
│   ├── Formats.*              Registry (213 extensions, 10 categories)
│   ├── Playlist.*             Tracks, selection, shuffle, repeat, M3U8
│   ├── Config.*               Settings model + INI parser/writer
│   ├── Dsp/                   Biquad EQ, FFT, Analyzer, tracker data
│   └── Synth/                 Pure synthesis/math (no UWP calls)
├── UI/
│   ├── AppState.*             Screen/focus/modal state machine, commands
│   ├── Theme.*                6 theme token sets
│   ├── Widgets/               Bevel box, LCD, slider, chip, big digits
│   └── Screens/               Deck, visualizer, EQ, playlist, modals
├── Navigation/                Semantic input mapping, focus routing
├── Assets/                    Logos, bundled Lato font, license notices
└── Package.appxmanifest
```

Dependency rule: `Core` never includes WinRT headers. `Platform`/`Audio`/`Navigation` do not draw. `UI` does not call FFmpeg, Win32 file APIs, or XAudio2 directly; it dispatches commands to `Core`/`Audio` and reads snapshots.

### Layer responsibilities

| Layer | Owns | Must not |
|---|---|---|
| Core | Registry, playlist, config model, DSP math, pure synth math | Touch UI, threads, UWP, files |
| Audio | Decode, resample, EQ/analyze, output, position | Draw, hold UI ownership |
| Platform | Renderer, file handles, input polling, logging | Encode product rules |
| Navigation | Button semantics to actions, repeat, focus scope | Render or mutate tracks |
| UI | Screen composition, focus visuals, themes, dialogs | Block on I/O or decode |

## 3. Threading and Synchronization

| Thread | Work | Never does |
|---|---|---|
| UI (CoreWindow STA) | Poll input, render ImGui, run UI state, submit audio buffers | Block on disk/network, decode, wait for audio callback |
| Audio render | XAudio2 callback consumes submitted buffers, refills from PCM ring | Allocate, lock, log, decode |
| Decode/analysis | Decode frames → resample → EQ → analyze → PCM ring | Draw, own config/playlist |
| Metadata/I/O pool | List directories, probe tags/duration, file reads | Mutate active playlist or UI state |

- **PCM handoff:** bounded SPSC float stereo ring buffer. Decode thread produces; UI audio pump submits 10 ms XAudio2 buffers (480 frames at 48 kHz) while the ring has data. Audio callback only increments freed counters.
- **Analyzer handoff:** sealed double-buffer snapshot (`AnalyzerFrame`: 32 bars, 32 peaks, 512-sample L/R scope, VU L/R, peaks, phase correlation, tracker live rows). UI copies latest snapshot once per frame; no shared mutable DSP state.
- **Commands:** UI posts small value commands (`Play`, `Pause`, `Stop`, `Seek`, `SetTrack`, `SetVolume`, `SetBalance`, `Mute`, `SetEq`, `SetSubsong`, `Shutdown`) to a bounded queue; decode/audio thread consumes at frame boundaries. UI state changes only after command acknowledgement or optimistic local display with authoritative snapshot correction.
- **Position:** authoritative played-frame count from XAudio2 source voice (`GetState().SamplesPlayed`, divided by channels) plus track start offset, polled by UI at ~10 Hz. Decoded frame count drives buffer logic; snapshots carry playing/paused/buffering/ended state.
- **UI lifetime:** on `Suspending`, stop input dispatch, synchronously request config/playlist flush to the UI-owned save worker; UWP cannot rely on arbitrary work after suspend. On `Resume`, re-poll gamepads and refresh the swap chain.

Xbox same-thread deadlock guard: never call a synchronous wait on the UI thread for audio callback or decode completion; never take UI locks from XAudio2 callbacks. All cross-thread communication is lock-free or command queue based.

## 4. Startup and Frame Loop

```mermaid
sequenceDiagram
    participant OS as CoreApplication
    participant App as App (IFrameworkView)
    participant Plat as Platform
    participant UI as UI/AppState
    OS->>App: Initialize / SetWindow / Load
    App->>Plat: Create D3D12 device + swap chain + ImGui
    App->>Plat: Load config.ini + playlist.m3u8 (LocalFolder)
    App->>UI: Build initial state (resume or demos)
    loop until exit / suspend
        App->>Plat: Poll gamepad + keyboard/mouse
        App->>UI: Update(dt, semantic input, audio snapshot)
        App->>Plat: Render ImGui frame
        App->>Plat: Present (sync to display)
    end
    OS->>App: Suspending → flush state
```

- One ImGui frame per present call. No continuous idle redraw when suspended/occluded.
- Target 60 FPS with D3D12 vsync. `fps_cap` preference: 30/60/120; cap is applied before Present using a waitable/clock gate; display refresh ultimately bounds output.
- DPI: UWP CoreWindow reports logical size; apply scale from raw pixel size relative to 1920×1080 reference. All draw geometry uses virtual 1080p units scaled by `S = min(actualH/1080, actualW/1920)` with safe inset; minimum 1280×720 supported. Do not hardcode pixels; validate 720p, 1080p, 1440p, 4K.
- Frame order: input edges → UI actions/commands → latest analyzer snapshot → draw → present.
- ImGui docking/multi-viewports are not used. Window management belongs to CoreWindow.

## 5. Audio Pipeline

```mermaid
flowchart LR
    Path["Track path / demo / MIDI"] --> Decode
    Decode -->|"any codec, planar/packed"| Resample["swresample → float32 stereo 48 kHz"]
    Resample --> EQ["10-band peaking EQ + preamp"]
    EQ --> Balance["Balance + volume + mute"]
    Balance --> Ring["PCM ring (SPSC)"]
    Balance --> Analyze["Analyzer: ring 4096, FFT 1024, VU, phase, tracker"]
    Ring --> Submit["UI audio pump: 10 ms XAudio2 buffers"]
    Submit --> Voice["XAudio2 source voice → mastering voice"]
```

- Decode all inputs to `float32`, interleaved L/R, 48 kHz. `swresample` handles channel layout and bit-depth conversion. Decoders using non-audio formats (tracker/MIDI) produce float frames from native synth engines.
- EQ, balance, volume and mute occur **once**, inside the decode pipeline before the ring, so the buffered output already reflects changes with ≤ ring delay. Parameter updates are applied at frame boundaries; reset biquad state only on seek/track change to avoid clicks. Use short gain ramps (~5 ms) for volume/mute/EQ changes.
- Analyzer receives post-volume or pre-volume signal? Port tui semantics: analyzer sees the mixed stereo output before final volume (visualizer remains active when muted/low volume). Document and keep stable: analyzer taps post-EQ, pre-volume; audibility changes do not blank the visualizers.
- Dropped/unsupported decode error surfaces as track error toast/log; engine skips to next track under normal auto-advance only after showing status; never silently hangs.

Detailed budget/format/decode rules: [PLAYBACK.md](PLAYBACK.md).

## 6. UI and Screen State

All screens are ImGui immediate-mode compositions over the same retained `AppState`. The focus engine is explicit (no ImGui keyboard nav): focus region IDs, selected indices, modal stack. Drawer/panel visibility (`show_eq`, `show_pl`) is state; hidden panels are skipped in focus cycles.

```text
AppState
├── settings (Config::Settings)
├── playback (audio snapshot mirror)
├── playlist (Core::Playlist)
├── browser (Core::FileBrowser model + cursor)
├── eq ui selection (preamp/band)
├── focus (region, panel row/col, modal)
├── theme lookup
├── toasts (timed, bounded)
└── onboarding modal (first run)
```

Modal focus is trapped. Opening Browser saves return focus; closing restores it. Browser and Preferences suppress global transport shortcuts except documented controls. Full layout and theme tokens: [UI-DESIGN.md](UI-DESIGN.md); input state machine: [GAMEPAD.md](GAMEPAD.md).

## 7. File and Persistence Services

- **App data:** `ApplicationData.Current().LocalFolder()` → `config.ini`, `playlist.m3u8`, `logs/xamp.log`. Resolve once at startup through a `Services/Paths` helper; display `Path()` in Preferences.
- **Media access:** `rescap:broadFileSystemAccess` + `Windows.Win32.Storage.FileSystem` `FromApp` APIs; drive enumeration through `GetLogicalDrives`/`GetDriveTypeW`. Browser lists drives; path handling UTF-16 at boundary, UTF-8 inside. See [DATA-AND-FILES.md](DATA-AND-FILES.md).
- **Config:** deterministic UTF-8 INI writer with atomic replacement (temp file in LocalFolder → replace). Unknown keys are ignored on read; write preserves known tui-amp keys plus x-amp additions. Migration from tui-amp on PC is explicit import, not silent takeover.
- **Playlist:** Winamp-style `#EXTM3U`; same `#EXTINF` and `demo://N` syntax as tui-amp; missing files skipped on restore; save layout exactly. Restore follows settings `remember_playlist`, `auto_resume`, `remember_position`.
- **Logging:** dedicated startup logger, append UTF-8 lines `timestamp level component message`; rotate when > 2 MB to `xamp.1.log`; keep 2 files; never log each frame. `OutputDebugStringA` in Debug. Avoid logging secrets/network credentials (future).

## 8. Runtime Dependencies and Licensing

| Dependency | Acquisition | Purpose | License boundary |
|---|---|---|---|
| Visual Studio 2022 MSBuild + MSVC v143 | Installed toolchain | Build | Proprietary toolchain |
| Windows SDK 10.0.26100 | Installed | UWP/Win32 headers, compile, package | Proprietary SDK |
| FFmpeg 8.1.2 runtime (`FFmpegInteropX.UWP.FFmpeg` NuGet) | NuGet, pin exact 8.1.2 | Raw libav* decoding + swresample | FFmpeg build LGPL; dynamic DLLs; include notices/source offer as package requires |
| ImGui (pinned upstream release) | Vendored under `third_party/imgui` | UI rendering + D3D12 backend | MIT |
| Lato Medium/Bold | Bundled under `Assets/fonts` with OFL | 10-foot typography | SIL OFL 1.1 |
| XAudio2, D3D12, DComp/DXGI, WGI, WinRT | OS/UWP SDK | Audio, graphics, input, app lifecycle | System APIs |

No FFmpegInteropX managed/high-level library is used. No vcpkg, Boost, fmt, RapidJSON, SQLite, Serilog, Win2D or Vortice dependency is introduced for this scope. Any additional dependency requires an ADR update.

## 9. Failure and Recovery

| Failure | Detection | Behavior |
|---|---|---|
| Config missing/corrupt | Open/parse failure | Run defaults; save new config; log warning |
| Playlist corrupt/missing entries | Parse/existence check | Restore valid entries; toast if skipped |
| FFmpeg decode error | avcodec/format error | Log path + codec error; toast "Cannot play: <name>"; auto-advance if normal playback |
| Output device lost | XAudio2 error / device change callback | Stop submission, rebuild mastering/source voice, resume at last position; toast on repeated failure |
| Controller disconnect | WGI removed event | Show reconnect hint; keep playback; switch to next connected pad or keyboard/mouse |
| App suspend/resume | CoreApplication events | Flush settings/playlist, pause output as required by OS; recreate swap chain/re-poll input on resume |
| Out of memory | Allocation failure/exception boundary | Catch at app loop boundary, log, keep current track state; fail visible with dialog, not silent exit |

## 10. Verification Strategy

- **Unit tests (`X-Amp.Tests.exe`, console):** pure `Core` algorithms, INI/playlists, formats registry, DSP/EQ/analyzer math, synth, theme invariants. No WinRT/FFmpeg/XAudio2 needed.
- **App integration diagnostics:** controller-accessible debug overlay and log assertions for decoder acceptance, seek position, buffer underruns, screenshot capture? Captures via external screenshots acceptable. Not shipping debug UI without need; add log tags.
- **Real device gate:** every milestone ends with Xbox dev-mode install, physical media playback, gamepad-only flow check, suspend/resume and logs. Windows PC check for D3D12/audio behavior.
- **Traceability:** requirements IDs in [REQUIREMENTS.md](REQUIREMENTS.md); source file mapping in [SOURCE-MAP.md](SOURCE-MAP.md); sliced work in [MILESTONES.md](MILESTONES.md) and `plans/`.
