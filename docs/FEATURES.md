# Feature Inventory — X-Amp v2

**Status legend:** `PARITY` = implemented in tui-amp and planned for x-amp v2 (M1–M3); `NEW` = required for x-amp/controller model not in tui-amp; `LEGACY` = old x-amp idea, not parity, deferred; `DROP` = not carried forward.
Status values: `planned`, `deferred`, `excluded`. Nothing below is implemented yet in X-Amp unless marked otherwise.

## 1. tui-amp Implemented Feature Set (Reference Commit `69475d3`)

Inventory read from tui-amp source, not README claims. Extension count verified in `formats.zig` (213 entries).

### 1.1 Audio playback and decoding

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-01 | Local file playback | File path input and browser; playlist add file/folder | FFmpeg raw decode → float 48k stereo | M1 | PARITY planned |
| F-02 | Format registry | `formats.zig`: 213 extensions, 10 categories, badges, subsong flag | Port table/API and tests | M1 | PARITY planned |
| F-03 | Codec decoding | mp3/flac/wav/ogg/opus/m4a/wma/ape/wv/etc. via FFmpeg | M1 core set validated; tiered expansion | M1/M3 | PARITY planned |
| F-04 | Transport | Play, pause, stop, previous, next; auto-advance | State machine + audio commands | M1 | PARITY planned |
| F-05 | Seek | `seek_step_sec` step; draw seek bar; time remaining toggle; clamp | 48 kHz sample-accurate in decoder; flush | M1 | PARITY planned |
| F-06 | Volume / balance / mute | Volume 0–100, balance -100..100, mute toggle; sliders | Pre-ring DSP; RS and UI | M1 | PARITY planned |
| F-07 | Track probing | Duration, title/artist/album? codec, bitrate, sample rate, channels | FFmpeg metadata + stream info | M1 | PARITY planned |
| F-08 | Backend badge | Active backend label shown on deck chip | Display decoder/host badge | M1 | PARITY planned |
| F-09 | Error handling | Failed decode/track skipped with visible status/toast | Logs + toast, auto-advance policy | M1 | PARITY planned |
| F-10 | Subsong selection | Prev/next subsong for formats marked multi-subsong | Engine API prepared M1; active M3 | M3 | PARITY planned |
| F-11 | Demos | 12 built-in RAD/OPL2/FT2-style demo tracks, loaded from `synth.zig` | Port pure synth; on first run fallback | M1 | PARITY planned |
| F-12 | MIDI playback | `.mid/.midi/.rmi/.kar`, six synth engines (OPL3, OPL2, Genesis YM2612, NES 8-bit, MT-32, SC-55) | Pure C++ synth port | M3 | PARITY planned |
| F-13 | MIDI engine selection | Cycle/select engine; badge | Settings + deck action | M3 | PARITY planned |
| F-14 | External MIDI synth | Spawns external player on desktop | Not possible on UWP; show unavailable/map initial | M3 | DROP external path |

### 1.2 DSP, analyzer, equalizer

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-20 | 10-band graphic EQ | 60, 170, 310, 600, 1K, 3K, 6K, 12K, 14K, 16K Hz; peaking Q 1.4; ±12 dB | Port biquad, sample-rate aware | M1 | PARITY planned |
| F-21 | EQ preamp | ±12 dB, linear gain | Same DSP chain | M1 | PARITY planned |
| F-22 | EQ bypass | `eq_enabled`; passes dry audio | Bypass flag | M1 | PARITY planned |
| F-23 | EQ presets | 10 presets with exact gains/preamp: Flat, Winamp Rock, Bass Boost, Techno / FM, Chiptune, Club, Classical, Jazz, Vocal, Full Bass & Treble | Port preset table + cycle | M1 | PARITY planned |
| F-24 | EQ curve display | `evaluateCurveDb` per band; responsive curve | Draw curve | M1 | PARITY planned |
| F-25 | Spectrum analyzer | FFT 1024 Hann over 4096 ring, 32 bands, peak hold, dB | Port FFT/analyzer at 48 kHz | M1 | PARITY planned |
| F-26 | VU meters | Stereo VU, dB labels, peak hold, decay; settings `vu_peak_hold` | Snapshot to UI | M1 | PARITY planned |
| F-27 | Stereo phase correlation | Smoothed correlation, -1..+1 meter | Compute + display | M1 | PARITY planned |
| F-28 | Tracker visualization data | 8 channels: names, notes, instrument, volume, level, peak, pattern rows; synth supplied overrides | Analyzer emits tracker snapshot | M1 | PARITY planned |
| F-29 | Oscilloscope samples | L/R 512-sample scope | Analyzer buffer | M1 | PARITY planned |

### 1.3 Visualizers

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-30 | Winamp FFT mode | 32 logarithmic bars, peaks, dB/frequency scale | Vector bar renderer | M1 | PARITY planned |
| F-31 | AdTracker mode | PAT/ROW/BPM header, 8-channel live LEDs/VU, scrolling hex pattern matrix | Vector tracker renderer | M1 | PARITY planned |
| F-32 | CRT oscilloscope | Dual-trace L/R scope + stereo X-Y Lissajous when wide | Vector renderer | M1 | PARITY planned |
| F-33 | Waterfall | Scrolling spectrogram rows (24-row history) | Vector/GPU texture rows | M1 | PARITY planned |
| F-34 | Visualizer mode chips | FFT / TRK / CRT / WFL selectable and cycled | On-screen chips + controls | M1 | PARITY planned |
| F-35 | Legacy 23+ Win2D visualizers/Milkdrop | Described in old x-amp scaffold docs; not in tui-amp | Re-evaluate later using own pipeline | M4 | LEGACY deferred |

### 1.4 Playlist and file browsing

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-40 | Playlist model | Track metadata, duration, demo flag, path, selection | Port Core playlist | M1 | PARITY planned |
| F-41 | Add file/folder | Add single file or directory; recursive scan depth ≤4 for recursive add | Win32 enumeration; prompt recursive | M1 | PARITY planned |
| F-42 | Remove selected/folder | Remove selected track; remove folder group; demos grouped by style | Actions menu | M1 | PARITY planned |
| F-43 | Clear playlist | Clear with visible result | Actions menu | M1 | PARITY planned |
| F-44 | Shuffle | Toggle; randomized next order without losing current logic | Port shuffle/repeat state | M1 | PARITY planned |
| F-45 | Repeat modes | Off / All / One, cycle; default All | Port transitions | M1 | PARITY planned |
| F-46 | Auto-advance | At track end: next per repeat/shuffle; repeat one replays | Engine state machine | M1 | PARITY planned |
| F-47 | M3U8 persistence | Save `#EXTM3U`, `#EXTINF`, `demo://N`; load skipping missing files | Exact compatible format | M1 | PARITY planned |
| F-48 | File browser | Drives list with labels/types/volumes, parent, dirs, supported files; current path; scroll | Port browser model on Win32 | M1 | PARITY planned |
| F-49 | Recursive add prompt | Prompt when adding folder with nested dirs; confirm recursive vs non | Modal | M1 | PARITY planned |
| F-50 | Demo:// fallback items | First run seeds demo playlist when empty and enabled | Demo source | M1 | PARITY planned |
| F-51 | M3U/M3U8 import/export UI | Not a full feature in tui (own saved playlist only) | Optional later | M4 | LEGACY deferred |

### 1.5 UI shell, themes, settings, persistence

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-60 | Winamp main deck | Title bar, LCD time, play indicator, clutter marks, marquee title, tech chips, volume/balance sliders, seek, transport | Vector port / adapt to TV + pad hints | M1 | PARITY planned |
| F-61 | Status/help bar | Context hints, toasts/errors, config path in settings | Controller hints + toasts | M1 | PARITY planned |
| F-62 | Six themes | Gunmetal Preview, Winamp Classic 2.9x, AdTracker II, RAD Amber CRT, Neon Synthwave Rack, P31 Phosphor Scope | Token system + draw | M1 | PARITY planned |
| F-63 | Theme switching | Cycle hotkey and persisted `theme_idx` | Deck action/settings | M1 | PARITY planned |
| F-64 | Graphic EQ panel | Faders/bars, selected band, preamp, curve, preset, bypass; layout split with playlist | Responsive panel | M1 | PARITY planned |
| F-65 | Playlist panel | Current/selected rows, numbering, artist/title/duration, demo rows, scroll | Responsive panel | M1 | PARITY planned |
| F-66 | Browser modal | Directory entries, path, supported markers, add/play/remove actions | Modal | M1 | PARITY planned |
| F-67 | Preferences | 16 settings: theme, vis mode, show_eq, show_pl, show_remaining, vu_peak_hold, marquee_speed, fps_cap, auto_resume, remember_position, remember_playlist, auto_load_demos, seek_step_sec, midi_engine, path display; reset | Full modal | M1 base / M2 polish | PARITY planned |
| F-68 | Help overlay | Complete key/action guide | Controller map guide | M2 | PARITY planned |
| F-69 | About overlay | Title, author, license, stack, credits | About screen | M2 | PARITY planned |
| F-70 | First-run welcome | tui shows Nerd Font prerequisite | Replace with controller primer (no font requirement) | M2 | NEW |
| F-71 | Toast/notifications | Transient messages, errors | Themed toasts | M1 | PARITY planned |
| F-72 | Session autosave/resume | `config.ini` + `playlist.m3u8`; last track/pos/was_playing; settings flags; autosave every 10 s | Atomic writes + suspend flush | M1/M2 | PARITY planned |
| F-73 | State reset semantics | Reset defaults preserves browser dir, last track/pos, notice flag | Port semantics | M2 | PARITY planned |
| F-74 | Loading/empty states | Startup and empty playlist behavior | Explicit states | M1 | NEW |

### 1.6 Input and platform controls

| ID | Feature | Detail / tui evidence | X-Amp plan | Milestone | Status |
|---|---|---|---|---|---|
| F-80 | Keyboard/mouse | tui keyboard shortcuts + mouse click/drag on hits | Desktop parity for common actions | M2 | PARITY planned |
| F-81 | Gamepad navigation and actions | Not in tui (terminal) | Complete Xbox pad map, edge/repeat, hotplug | M0 skeleton / M1 full | NEW |
| F-82 | Configurable actions | No remapping in tui | Not in v2 (fixed map); revisit later | M4 | LEGACY deferred |
| F-83 | Background audio / SMTC | Not in tui terminal | Media controls/background capability | M4 | LEGACY deferred |
| F-84 | Local logging | tui has diagnostics on stdout/stderr/file? | UWP local log file, rotation | M0 | NEW required |

## 2. Legacy X-Amp Ideas (Not in tui-amp Parity)

These came from old x-amp docs/README. None are required for v2; no hidden commitments.

| ID | Legacy idea | Decision | Rationale / next map |
|---|---|---|---|
| L-01 | Video playback (MP4/MKV, audio/subtitle tracks) | M4 deferred | FFmpeg decode + separate video renderer; scope explosion |
| L-02 | Album art and ID3/library catalog | M4 deferred | Local embed/art scan first; no SQLite in v2 |
| L-03 | Spotify/Deezer metadata enrichment | M4 deferred/uncertain | API/terms/network credentials; tui does not do it |
| L-04 | DLNA/UPnP streaming | M4 deferred | [STREAMING.md](STREAMING.md) feasibility only |
| L-05 | HLS/DASH/HTTP/HTTPS streams | M4 deferred | FFmpeg network protocol validation under UWP required |
| L-06 | 23+ Win2D visualizers + Milkdrop effects | M4 deferred | Replace Win2D plan with ImGui/D3D pipeline; preserve only proven portable ideas |
| L-07 | Vortice 3D visualizers | M4 drop/revisit | Adds heavy DX wrapper; ImGui/D3D12 custom draws suffice |
| L-08 | SQLite playlists/cache | DROP for v2 | tui parity uses M3U8; no database needed |
| L-09 | Custom skins/plugin system | M4+ deferred | Six themes sufficient; plugin API not justified |
| L-10 | Search/filter library | M4 deferred | Large library UX not in tui parity |
| L-11 | Language localization | M4+ deferred | English UI strings first |
| L-12 | 3D/Milkdrop shader presets | M4 deferred | Separate visualizer R&D after parity |
| L-13 | Network/USB edge-case fallbacks from old docs | Covered by M0/M1 file access validation | Use proven x-files FromApp patterns |

## 3. Explicit Non-Parity / Removed Things

- Terminal Nerd Font/Powerline/Font Awesome glyph dependency: replaced by bundled Lato + custom vector glyph drawing.
- Terminal cell grid and resized-terminal minimum 54×18: replaced by responsive pixel layout with 1280×720 minimum.
- External playback/decoder subprocesses (paplay, ffplay, openmpt123, vgmstream-cli, etc.): prohibited in UWP; native/in-process decoders only.
- C# `.csproj`, XAML pages, Win2D, Vortice, Serilog, SQLite and unused UWP framework references in scaffold: removed in M0.

## 4. Delivery Status Table

| Scope | Features | Status at plan time |
|---|---|---|
| M0 platform | build, boot, package, input skeleton, logs | Not started |
| M1 parity core | F-01..F-09, F-20..F-33, F-40..F-50, F-60..F-65, F-67 base, F-71, F-72 base, F-81 | Not started |
| M2 parity finish | F-66/68/69/70/73/74 polish, F-80, F-72 suspend/resume, responsive/a11y pass | Not started |
| M3 format depth | F-10, F-12, F-13, native decoder expansion | Not started |
| M4 backlog | L-01..M4-13 selected only after M3 | Deferred |

Feature IDs are referenced by requirement IDs and tests; update this file only when behavior changes.
