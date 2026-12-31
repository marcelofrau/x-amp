# Requirements — X-Amp v2

Testable requirements for the native C++20 UWP port. Priorities: **P0** must ship for milestone parity, **P1** required for quality/completeness, **P2** deferred backlog. Status all `planned` now. Acceptance is verifiable by observation/log/test; requirement IDs trace to [FEATURES.md](FEATURES.md).

## Functional Requirements

### Playback and audio

| ID | Priority | Requirement | Acceptance criteria | Milestone |
|---|---|---|---|---|
| FR-01 | P0 | Decode and play local audio files supported by the bundled decoder tier. | Controller selects a WAV/MP3/FLAC/OGG/Opus/M4A file from Browser or Playlist; audio is audible; deck shows title, duration, codec, sample rate, bitrate. | M1 |
| FR-02 | P0 | Output consistent stereo 48 kHz float audio via XAudio2. | Two tracks of different native rates/channels play without pitch/speed change; logs show decoder→swr→48 kHz; no repeated underruns in normal playback log. | M1 |
| FR-03 | P0 | Play, pause, resume, stop, previous, next. | Each action changes audible state and UI indicator; pause/resume stays at same position ±1 frame window; stop resets playing state per design; prev/next obey playlist rules. | M1 |
| FR-04 | P0 | Seek backward/forward in track by configured step and continuous hold. | Seek changes position display and audible content; seek beyond ends clamps or advances per spec; no crash on seek before metadata ready; after seek audio restarts cleanly. | M1 |
| FR-05 | P0 | Volume 0–100, balance -100..+100, mute. | Changes affect output monotonically; mute silences without losing volume; values persist; UI reflects exact values. | M1 |
| FR-06 | P0 | Playback errors are visible and logged; next track behavior deterministic. | Corrupt/unsupported file produces toast/log with filename and error; app remains responsive; no infinite "playing" state. | M1 |
| FR-07 | P0 | Auto-advance at end of track with repeat Off/All/One and shuffle. | End-of-track transitions match table; repeat one replays same track; repeat off stops at end; shuffle avoids immediate repeats when >1 track. | M1 |
| FR-08 | P1 | Track metadata/tech info accurate from probe. | Title/artist (when tags exist), duration within container rounding, codec/bitrate/sample-rate/channels match file info for test fixtures. | M1 |
| FR-09 | P1 | Subsongs for multi-subsong formats. | When supported decoder exposes count, SUB # chips and prev/next change subsong without wrong track metadata; unsupported formats hide controls. | M3 |
| FR-10 | P1 | Built-in demos available when enabled. | First run with empty playlist and `auto_load_demos=1` shows 12 demo entries; playing each produces distinguishable audio; they work without media files. | M1 |
| FR-11 | P1 | MIDI files play with selectable synthesis engines. | A `.mid` track plays with all available engines from settings/deck; engine switch restarts or continues deterministically; engine badge reflects active engine; invalid MIDI errors visibly. | M3 |
| FR-12 | P0 | Equalizer: 10 bands, preamp, bypass, 10 presets. | Each band ±12 dB at listed center freqs; preset selection applies exact table; bypass passes dry; audible/measured spectral change when enabled; curve display matches `evaluateCurveDb`. | M1 |
| FR-13 | P1 | Analyzer/VU/phase compute from live output. | With music playing, 32 spectrum bars move, peaks hold/decay, VU dB values respond to L/R, phase meter moves between -1..+1; silence decays; no analyzer data race/crash. | M1 |
| FR-14 | P1 | Playlist save/restore M3U8-compatible with tui-amp. | Saved file begins `#EXTM3U`, includes `#EXTINF` and `demo://N`; reload restores existing files, skips missing, preserves demo entries; round-trip with tui-amp file succeeds. | M1 |
| FR-15 | P0 | Local file browser. | Shows drives, directories, supported files; parent navigation; scrolling; current path; gamepad navigation; add/play; recursive prompt for folders. | M1 |
| FR-16 | P0 | Every action available with Xbox controller. | Manual controller-only pass through all M1/M2 screens and actions; no dead end/keyboard-only action; focus ring visible; hints show current button roles. | M1/M2 |
| FR-17 | P1 | Keyboard/mouse parity for PC. | Keyboard shortcuts and mouse click/drag perform same core actions as controller where applicable; documented in GAMEPAD.md. | M2 |
| FR-18 | P0 | 4 visualizer modes and switching. | FFT/TRK/CRT/WFL display distinct designed views; switching preserves audio; mode persists across restart. | M1 |
| FR-19 | P1 | 6 themes and switching. | All six selectable; each screen uses theme tokens; selection persists; no hardcoded palette leaks. | M1 |
| FR-20 | P1 | Settings/preferences screen. | All tui settings editable/reachable with controller; changes apply immediately or on documented save; config path shown; reset preserves documented fields. | M1/M2 |
| FR-21 | P1 | Session resume and autosave. | Exit/relaunch with default settings resumes last track/position when playing-state rules permit; playlist restored; config/playlist persist every 10 s and on suspend; missing media handled. | M1/M2 |
| FR-22 | P2 | MIDI external output path. | N/A | excluded; desktop-only tui feature not valid in UWP |

### UX and persistent state

| ID | Priority | Requirement | Acceptance criteria | Milestone |
|---|---|---|---|---|
| FR-30 | P0 | First-run usable state. | Fresh LocalState opens without error; onboarding primer shown once; empty playlist offers browser/demo choices via controller; no terminal font prerequisite. | M2 |
| FR-31 | P0 | Toasts and error reporting. | Action confirmations/failures display short readable message; errors retain detail in log; overlapping messages bounded/queued. | M1 |
| FR-32 | P1 | Modal focus trap and restore. | Opening/closing Browser, Preferences, Help, About returns focus to prior region; background controls do not react while modal open (except documented system pause). | M1 |
| FR-33 | P1 | Browser recursive prompt. | Adding folder with subdirectories asks once; confirm recursively adds supported files up to defined scan depth; non-recursive adds direct files only; cancel changes nothing. | M1 |
| FR-34 | P1 | Loading/probing indication. | Slow file/folder operation shows non-blocking indicator or message; UI stays responsive; no frozen focus. | M2 |
| FR-35 | P1 | Help/About. | Help lists actual controller map and actions; About shows project/license/credits; both close with B. | M2 |
| FR-36 | P1 | Session restoration controls honored. | `auto_resume`, `remember_position`, `remember_playlist`, `auto_load_demos` each independently produce documented behavior in DATA-AND-FILES tests. | M2 |

### Platform and operability

| ID | Priority | Requirement | Acceptance criteria | Milestone |
|---|---|---|---|---|
| FR-40 | P0 | Native x64 UWP package builds and boots. | VS2022 MSBuild produces `.exe`, AppPackages, manifest; installed app opens on PC and Xbox dev mode; renders interactive frame; process exits cleanly. | M0 |
| FR-41 | P0 | Gamepad polling/hotplug works on Xbox. | Holding/pressing buttons produces edge/repeat events; disconnect shows hint and reconnect works; input released on focus loss/suspend. | M0/M1 |
| FR-42 | P0 | File access works on Xbox storage/USB. | Browser enumerates internal and USB drives through broad FS APIs; reads media files; missing/unplugged drive error visible and handled. | M0/M1 |
| FR-43 | P0 | Versions/build packaging. | `version.txt`/`version.props` and build counter feed package version `Major.Minor.Patch.BuildCounter`; packaging script outputs AppPackages zip; CI builds/tests artifact. | M0 |
| FR-44 | P1 | Logging. | LocalState log includes startup env, version, devices, audio init, decode errors, suspend; rotates; diagnostic paths documented. | M0 |
| FR-45 | P1 | Suspend/resume. | Triggering suspend during playback/config change flushes state; resume restores UI/render/input; no stale held buttons; output recovers. | M2 |
| FR-46 | P1 | Output/controller recovery. | Device loss/change doesn't crash; output recovers or reports durable error; reconnect pad resumes control. | M2 |

## Non-Functional Requirements

| ID | Priority | Requirement | Acceptance criteria |
|---|---|---|---|
| NFR-01 | P0 | Performance | Startup to usable deck on Xbox ≤5 s warm / ≤8 s cold (first-version target); regular UI 60 fps at 1080p, no repeated drops during steady playback; seek command audio response ≤250 ms typical; audio steady with ≤2 buffer underruns in 30-minute test. |
| NFR-02 | P0 | Stability | 60-minute mixed playback test (format changes, seeks, browser scans, theme/vis cycling, suspend) has zero crashes/hangs; malformed files fail visibly. |
| NFR-03 | P0 | 10-foot readability | At 1080p on TV, primary time/track labels ≥28 px equivalent, focus targets ≥48 px with ≥4 px visible focus indicator; active/inactive contrast ≥4.5:1 for body, ≥3:1 for large text/icons; verify screenshots across all six themes. |
| NFR-04 | P1 | Responsive scaling | 1280×720, 1920×1080, 2560×1440, 3840×2160 layouts show full deck/controls without clipped interactive regions; minimum 1280×720. |
| NFR-05 | P1 | Audio quality | 48 kHz stereo float; EQ coefficients stable; no click on pause/resume/EQ toggle beyond acceptable ramp; no resampling artifacts beyond swresample expected; no clipping unless inherent source/preamp settings. |
| NFR-06 | P1 | Concurrency safety | ThreadSanitizer/static review/design audit finds no cross-thread mutable DSP/UI state; audio callback heap-free/lock-free; suspend race tested. |
| NFR-07 | P1 | Resource bounds | Idle hit-test state stable; PCM ring bounded; playlist can hold thousands of tracks; analyzer/ring fixed allocation; log rotation bounded; no unbounded per-frame allocations in steady draw loop. |
| NFR-08 | P1 | UWP compliance | Manifest capabilities minimal for implemented features; no prohibited APIs; x64 only; package passes WACK/Windows App Certification relevant checks where tooling available (or documents unavailable checks). |
| NFR-09 | P1 | Maintainability | Core platform-neutral and unit tested; no direct UWP/Win32/FFmpeg includes in Core; naming/structure follows docs; new code compiles C++20 warning-clean at chosen warning level except documented vendor warnings. |
| NFR-10 | P1 | Licensing | GPL-3.0 app license; third-party notices include FFmpeg build license/notice, ImGui MIT, Lato OFL; no proprietary code copied. |

## Traceability and Definition of Done

A requirement is done only when:

1. Implementation exists and matches acceptance criteria.
2. Automated test exists for deterministic logic (Core) or a documented manual hardware test covers it.
3. Test evidence is recorded in milestone checklist/notes (logs/screenshot path/date/device).
4. Documentation (`FEATURES`, `DATA-AND-FILES`, etc.) updated if behavior changed.
5. No open P0 defect in touched area.

Requirements marked P2 are not implemented in M0–M3 and must not be advertised as present.
