# Source Map — tui-amp to X-Amp

**Status:** port planning reference. Baseline `H:\Workspace\tui-amp` commit `69475d3`. 11 files under `src/` plus `README.md`, `LICENSE`, `winamp-skin/`. X-Amp does not depend on tui-amp at build time; algorithms/tables/data are ported and covered by tests. Attribution to tui-amp retained in About/docs.

## 1. File by File Mapping

| tui-amp source | Known responsibility (from survey) | X-Amp destination | Port notes / risks |
|---|---|---|---|
| `src/main.zig` (~60 KB) | App entry, keyboard handling, render orchestration, screen composition, overlays, hotkeys, input mapping | `App/Main.cpp`, `UI/App` render orchestration, `Navigation/KeyboardMap` (input portion), `Core/App` behavior as extracted | Split: do not port terminal loop. Keep draw functions as behavioral oracle when porting each screen to ImGui. Keyboard exact table confirmed here during M2 input task. Quit/CLI args not applicable; UWP lifecycle instead. |
| `src/ui.zig` (~79 KB) | Draw functions: title bar, deck, visualizers FFT/TRK/CRT/WFL, EQ panel/curve, playlist panel, browser modal, preferences, help/about, toasts, hit regions/mouse | `UI/Screens/*`, `UI/Widgets/*`, `UI/Theme`, `UI/AppState` + `Navigation` hit-test/focus | Largest UI port. Preserve layout hierarchy, labels, state transitions, hints; replace cells with DrawList vectors and explicit focus. Hit-testing terminal coords replaced by widget rects. Extract pure formatting/transforms to testable helpers. |
| `src/audio.zig` (~57 KB) | Audio engine: decoder dispatch, external commands for trackers/console formats, playback state, seek, queue, track end/auto-advance, volume/balance/mute, device output (likely zig/ALSA/WASAPI? on Windows?), FFmpeg/decoder subprocess bridges | `Audio/AudioEngine`, `Audio/FFmpegDecoder`, `Audio/XAudio2Output`, `Audio/MetadataProbe`; state machine portions → `Core/Playback` | Replace all external CLI/subprocess backends with in-process FFmpeg/native libs; Xbox cannot spawn tools. Do not port OS-specific audio output; XAudio2 instead. Port transport semantics, decode-error policy, auto-advance, probing fields. Need read full file in slices during M1. Potential long file; mark each slice. |
| `src/config.zig` (~18 KB) | `Settings` fields/defaults, INI parser/writer, config path selection, session fields, reset-preserve semantics, browser dir storage | `Core/Config` (model, parse/serialize pure), `Services/Paths`/`DataAndFiles` (UWP LocalFolder + atomic I/O) | Port defaults/ranges/keys exact; add `welcome_seen` handling; preserve unknown keys; atomic UWP writes. Config path differs from tui desktop `~/.config`; explicit import not automatic. |
| `src/dsp.zig` (~26 KB) | EQ biquads, presets, evaluateCurveDb, FFT/analyzer 32 bands, VU, phase correlation, scope buffer, waterfall history, tracker data struct perhaps | `Core/Dsp/Equalizer`, `Core/Dsp/Analyzer`, `Core/Dsp/Fft`, `Core/Dsp/Presets`; tests `X-Amp.Tests` | Pure math, port directly with unit tests first. Verify exact arrays/constants and tap point (pre/post volume) from source. |
| `src/formats.zig` (~18 KB) | Extension registry: 213 entries, 10 categories, category labels/badges, detection helpers/subsong flag | `Core/Formats` table + API; tests | Copy data verbatim (license compatible GPL-3.0), keep original order? Extension lookup map tests. Add decoder availability gating in X-Amp separately; preserve registry count/category mapping. |
| `src/playlist.zig` (~27 KB) | Playlist tracks/selection, add/remove/clear, folder scanning recursive depth, shuffle/repeat/auto-advance rules?, M3U8 save/load, file browser model (drives/dirs/files, scroll) | `Core/Playlist`, `Core/M3u`, `Core/FileBrowser` (pure model), `Platform/Win32FileSystem` (scan/drives IO), `Services/FileBrowserService` | Split pure logic from filesystem calls. Port M3U8 exact; preserve valid entries/skip missing; filesystem enumeration path differs Xbox (test drives). Playlist scanning must be async. Check shuffle history algorithm port. |
| `src/synth.zig` (~26 KB) | Built-in demo tracks and synthesis (RAD/OPL2/FT2 style) producing PCM; possibly chip emulation used by demos | `Core/Synth/DemoSynth` pure engine (render into buffer callback); `Audio/Synth` adapter | Pure C++ port; 12 demos. Highest algorithmic risk in M1; schedule early spike. Tracker snapshot hooks if tui synth emits AdTracker data. Unit tests sequence/note output; manual audible check each demo. |
| `src/midi.zig` (~64 KB) | MIDI parser and six synth engines (OPL3, OPL2, Genesis YM2612, NES 8-bit, MT-32, SC-55); engine names/order; MIDI file metadata/duration | `Core/Synth/Midi` parser; `Core/Synth/Engines/*`; `Audio/MidiPlayer`; `Audio/MetadataProbe` MIDI duration | M3. Pure C++ port, large; split per engine/slice; no external MIDI synth spawning. Confirm `midi_engine` enum order for config compatibility. |
| `src/themes.zig` (~13 KB) | Six theme token sets and names; maybe palette helpers | `UI/Theme` + data table; contrast tests | Port all six palettes/tokens exactly, then minimal accessibility contrast fixes only if required; record deviations. Map terminal colors to RGBA tokens (role -> pairs) in theme table; avoid ad hoc mapping in screens. |
| `src/term.zig` (~41 KB) | Terminal abstraction/cells, glyphs (Nerd Font/box drawing/Powerline), rendering primitives, cell buffer, hit testing, resize | Reference only; **not ported** | Explains visual info; ImGui/D3D12 replaces. Do not port Nerd Font/Cell model. Any glyph-like vector (arrows, play symbols, striped title bars, faders) reproduced with DrawList primitives. |
| `src/../README.md` | Feature/key list, usage | Requirements/spec source validation only | Claims checked against code; update FEATURES if discrepancy discovered. |
| `LICENSE` | tui-amp license (likely GPL-3.0/compatible; verify file) | X-Amp license + third-party notices | Confirm exact license text during M0 and preserve notices; x-amp is GPL-3.0. |
| `winamp-skin/` | Reference Winamp skin assets (if any) | Reference only; no direct asset copy unless license-compatible/intended | Do not bundle Nullsoft skin assets without clear license; design inspired, not copied. |

## 2. Port Order

1. **Pure tables/math first:** `formats.zig` → registry test; `config.zig` → parser tests; `dsp.zig` → EQ/analyzer tests; `themes.zig` → token table; `playlist.zig` pure playlist/M3U rules.
2. **Playback state machine semantics:** read `audio.zig` transport/advance/error/probing logic; implement `Core::Playback` tests against cases; then FFmpeg/XAudio2 adapters.
3. **Screens:** port `ui.zig` draw functions one at a time into ImGui with themes; verify against tui layout screenshots/behavior (running tui-amp on dev PC as oracle where feasible with test audio; no requirement to run on Xbox obviously).
4. **Async/platform:** file browser service, metadata worker, autosave/suspend.
5. **Synth:** demos M1; MIDI engines M3; tracker/console native libs M3 spike.

## 3. Port Rules

- Reuse algorithms/constants/table values from tui under GPL-compatible terms; keep copyright/license attribution (GPL-3.0). Copy semantic comments only where needed to explain why; do not bulk-copy terminal rendering code.
- Any deviation required by UWP/console (file paths, config location, subprocess removal, terminal font, modal hints, keyboard vs controller) documented in `DECISIONS.md` or milestone notes.
- Every ported pure module gets unit tests before wiring UI. Commit/batch should cite slice + status in `CHECKLIST`.
- If tui source behavior differs from this plan's guess (e.g., repeat defaults, key pairs, tap point, browser action), tui source wins for parity unless impossible on console, and the discrepancy is resolved visibly in docs.
- Do not assume file contents from names; each slice begins by reading the relevant tui source sections and logging decisions.

## 4. Known Unknowns to Resolve During Port

- Final `audio.zig` backend list and which formats FFmpeg alone handles vs external bridges.
- Exact ad-tracker behavior for non-synth audio.
- Exact browser enter semantics and playlist dedupe rules.
- Exact tui themes mapping from terminal color indices to roles.
- Exact reset semantics and M3U8 missing-entry index handling.
- tui license confirmation and source attribution package text.
These are intentionally listed as tasks, not silently guessed as implemented facts.
