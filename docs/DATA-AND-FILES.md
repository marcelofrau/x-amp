# Data, Files, Config, and Persistence — X-Amp

**Status:** design plan. Persistence paths resolve via UWP `ApplicationData.Current.LocalFolder()`; no AppData roaming/desktop path dependence on Xbox.

## 1. LocalState Layout

| Path (LocalFolder relative) | Contents | When written |
|---|---|---|
| `config.ini` | Preferences, playback/EQ state, last session pointers | Settings change + autosave every 10 s + suspend + graceful close |
| `playlist.m3u8` | Saved Winamp M3U8 playlist | Mutation/autosave + suspend + close |
| `logs/xamp.log` | Append UTF-8 diagnostics | Continuously buffered/flushed per event |
| `logs/xamp.1.log` | Previous rotated log | On rotation at 2 MB |
| `logs/crash-<utc>.log` (M2 optional) | Unhandled crash boundary record | On fatal boundary if catchable |

No hidden database/cache in v2. Resolve absolute path once via `LocalFolder.Path()`; show in Preferences for support.

## 2. Config Compatibility

Format: UTF-8 INI-style `key=value` lines, one per line, no sections required, comments only if tui compatible? Read tolerant: trim whitespace, ignore blank/unknown/malformed lines, `#`/`;` comment lines ignored for forward compatibility. Write in tui-compatible order and key names, newline `\n`.

- Parser clamps ranges and falls back per-key on invalid value, matching `tui-amp/src/config.zig`; never reject whole file for one bad key.
- Missing file → defaults. Corrupt file → parse known keys best-effort; log warning; preserve overwritten copy as `config.bad.ini` before next write so user data not silently lost; toast once "Settings reset (corrupt config backup saved)".
- Unknown future keys ignored on read; do not delete from a copy? Writer writes known schema only (matching tui writer). Backup unknown keys? Document caveat: x-amp writes its schema; unknown keys from newer versions are dropped on save. Preserve in memory and write through would be nicer forward compatibility; requirement says old configs migrate forward gracefully. Implement unknown key preservation in an `extra` map and write at end? Minimal robust: yes, preserve unknown `key=value` lines, log count. This avoids breaking newer tui fields. Document.
- tui config discovery on PC (`~/.config/tui-amp/config.ini`?) not auto-imported into UWP sandbox. Preferences Help section documents manual copy; M4 could add explicit "Import tui-amp config" file picker. On Xbox no import path.
- Atomic write: write `config.ini.tmp` in LocalFolder, flush, then `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)`/Win32 FromApp equivalent; on failure retain previous file, log reason, toast "Could not save settings" once per minute max.

## 3. Config Keys and Defaults

| Key | Type / range | Default | Meaning |
|---|---|---|---|
| `theme_idx` | int mod 6 | 0 | Theme (0 Gunmetal Preview, 1 Winamp Classic 2.9x, 2 AdTracker II, 3 RAD Amber CRT, 4 Neon Synthwave Rack, 5 P31 Phosphor Scope) |
| `vis_mode` | int mod 4 | 1 | 0 FFT, 1 AdTracker, 2 CRT Oscilloscope, 3 Waterfall |
| `show_eq` | bool | true | EQ panel visible |
| `show_pl` | bool | true | Playlist panel visible |
| `show_remaining` | bool | false | Deck LCD shows remaining instead of elapsed |
| `vu_peak_hold` | bool | false | VU peak hold enabled |
| `marquee_speed` | int 0–24 | 6 | Title scroll speed; 0 static |
| `fps_cap` | 30/60/120 | 60 | Frame pacing target (actual bounded by display) |
| `auto_resume` | bool | true | Restore last track on startup |
| `remember_position` | bool | true | Restore last seek position |
| `remember_playlist` | bool | true | Load/save playlist.m3u8 |
| `auto_load_demos` | bool | true | Seed demos when no playlist on startup |
| `seek_step_sec` | int 1–60 | 5 | D-pad seek step |
| `midi_engine` | int mod 6 | 2 | MIDI engine index (names from tui midi `MidiEngine`; verify order before M3) |
| `volume` | int 0–100 | 82 | Output volume |
| `balance` | int −100..100 | 0 | Stereo balance |
| `muted` | bool | false | Mute state |
| `shuffle` | bool | false | Shuffle enabled |
| `repeat` | int 0–2 | 2 | 0 Off, 1 One, 2 All (tui default All=2; confirm enum during port) |
| `eq_enabled` | bool | true | Equalizer processing (bypass when false) |
| `eq_preset` | int mod 10 | 0 | Last preset index (Flat=0) |
| `eq_custom`? | not in tui | — | Do not add; preset idx stays, custom state indicated when bands deviate; on save/load compare bands against preset? tui may write selected preset only. Port tui save semantics exactly after reading writer. |
| `eq_preamp` | float −12..12 (write 2 decimals) | 0.00 | Preamp dB |
| `eq_band_0`..`eq_band_9` | float −12..12 | 0.00 | Band gains dB (frequency list in PLAYBACK) |
| `last_track_idx` | int ≥−1 | −1 | Last track in playlist |
| `last_pos_sec` | float ≥0 | 0.00 | Last position |
| `was_playing` | bool | false | Whether playing at last save |
| `last_browser_dir` | UTF-8 path | empty | Saved browser directory; missing/inaccessible falls back to drives |
| `welcome_seen` | bool | false | X-Amp onboarding shown (X-Amp addition) |
| `nerd_font_notice_seen` | bool | false | tui legacy key read as alias for `welcome_seen`; x-amp writes `welcome_seen`; keep reading old key |

Notes:
- Bool writes as `1`/`0` (tui `@intFromBool`); accept `true/false/yes/no/on/off/1/0` case-insensitive for tolerance? Read bool tui parser likely only numeric/true? Accept superset on read, write `1/0` only.
- Floats use `.` decimal independent of locale (format with invariant).
- Theme/fullscreen? Not persisted (display managed by OS).
- `fps_cap` allowed set may include 0 unlimited in tui? Check read code before implementation; doc update from exact clamp. Only write supported values.
- Defaults are reset targets for Preferences Reset. Verify exact tui defaults (read task) before locking tests; this table reflects tui config.zig lines observed (volume 82, defaults true as listed).

## 4. Session Save/Load Semantics

**Save trigger:** every 10 s while app running and state dirty; immediately after discrete config mutations? Debounce 250 ms + 10 s fallback; on suspend synchronously; on graceful exit. Playlist save when mutated (debounced ≤1 s) and at suspend/exit; if `remember_playlist=false`, do not write playlist (tui semantics; verify) and load ignores saved file.

Contents at snapshot: all config settings and runtime pointers above (`last_track_idx`, `last_pos_sec`, `was_playing`) from UI-owned state plus audio snapshot at 10 Hz. Save runs on UI thread only using in-memory copy + small file write (config < 4 KB, playlist write potentially large → worker serialize snapshot then UI blocks before suspend? For suspend, synchronous bounded write required; playlist typical small. Requirement: must complete before suspend; mark atomic).

**Startup load:**
1. Parse config (defaults on missing; backup corrupt).
2. Load playlist if `remember_playlist` and file exists; parse M3U8; skip missing files with logged count and single toast.
3. If playlist empty and `auto_load_demos` and welcome not seen? tui seeds demos if auto_load_demos; define seed whenever empty and enabled (matching tui likely), unless user explicitly cleared playlist? tui Clear persists empty playlist and auto_load_demos might re-seed on next launch if startup sees empty; check tui behavior before implementation. Planned: seed demos only on first run or when saved playlist is absent/empty AND `auto_load_demos` enabled AND welcome not seen; after user clears playlist, saved empty file prevents reseed. Verify against tui; record deviation if platform UX requires.
4. Resume: if `auto_resume` and `last_track_idx` valid and playlist nonempty: select it, probe metadata, set position = `last_pos_sec` if `remember_position` else 0; if `was_playing`, auto-start playback at position; else paused cued at position. If file missing → toast, no play, selected 0? Keep no resume and log.
5. `auto_resume=false`: start with track 0 cued/stopped; `remember_position` irrelevant until save? Preserve semantics: saved pointer stays; matching tui code.
6. If last index invalid (playlist shrank): clamp/no resume with log; playlist still loads.

**Reset Defaults semantics (verify tui):** resets Settings/EQ/shuffle/repeat/theme/vis and config keys to defaults, while preserving `last_browser_dir`, `last_track_idx`, `last_pos_sec`, `was_playing`, `welcome_seen`, unknown keys, and saved playlist/current runtime playlist. Writes config. Does not unmute? Defaults muted=false, volume 82 etc. Toast "Preferences reset to defaults".

## 5. Playlist M3U8 Format

Winamp-compatible UTF-8, lines end `\n`:
```text
#EXTM3U
#EXTINF:-1,Demo Track Title
demo://0
#EXTINF:243,Artist - Title
E:\Music\Album\track.flac
```
- Preserve tui's exact `#EXTINF` duration convention (seconds rounded as tui writer: integer or `-1` for unknown/demo? verify writer; test fixtures).
- Paths stored absolute as current platform form; x-amp on Xbox saves Xbox paths; portable across PC/Xbox only via manual edit/demo items. Relative paths? Absolute only v2 (parity).
- Parse: `#EXTM3U` header; `#EXTINF:<secs>,<display title>` preceding URL; `demo://N` maps to built-in demo index; other lines paths; ignore comments/blank/unknown `#` directives except preserving? Skip unknown directives gracefully.
- Missing file handling on load: skip with count in log + one toast "Skipped N missing track(s)". Missing drive → same. Keep playlist indices contiguous — persisted `last_track_idx` may shift; tui likely saves index; on load missing skipped could shift index; match tui behavior or save last path? Executable plan: skip missing, then resolve last track by saved path? Config only has index in tui; for parity read tui loader. Document chosen outcome and test.
- Clearing playlist writes empty `#EXTM3U` (with `remember_playlist`).
- Adding duplicate: allowed (no dedupe) unless tui filenames dedupe; check. Tests lock chosen behavior.

## 6. File Access and Browser Traversal

- Win32 FromApp APIs (`CreateFileW`, `FindFirstFileExW`/`FindNextFileW`, `GetLogicalDrives`, `GetDriveTypeW`, `GetDiskFreeSpaceExW`) are used because C++ and broad FS access. Verify UWP support on Xbox in M0/M1; fallback to `StorageFile`/`StorageFolder` WinRT if any call blocked (do not assume). All paths extended-length `\\?\` normalized internally when length nears MAX_PATH; convert to/from Win32 namespace carefully; keep display paths human-friendly without `\\?\`.
- Drives: list fixed and removable readable drives; labels `Local Disk (C:)`, `USB Drive (E:)`, volume label if accessible; CD/optical if any. Ignore A:/B:? Include all `GetLogicalDrives` with readable type; show type badge. On Xbox, test which drives appear: internal dev storage, USB media drives; some system paths protected. User media on USB may appear as multiple partitions; list them.
- Directory scan: worker thread; deterministic sort: directories first (case-insensitive name), then supported files (case-insensitive name); skip hidden/system entries; handle access-denied per entry silently? Count errors; show "Unreadable" toast if whole dir fails. Cancel scan if user navigates away; stale results discarded by generation counter.
- Supported filter uses `Core::Formats` registry (matches tui format check, `.mid` etc.); directories always shown; parent `..` shown except at drive list.
- Recursive add depth limit 4 nested directories (matching tui); symlink/reparse point loops skipped; deterministic order; count added/skipped/errors; final toast/log. On mobile/storage unplugged mid-scan, finish/cancel with error surfaced.
- Browser path display truncates middle with ellipsis preserving tail; full path in tooltip/Help not needed controller; use footer wrap if space.

## 7. Logging

- File: `logs/xamp.log`, UTF-8 text; lines `2026-12-20T14:03:22.123Z I [Audio] message`. Levels D/I/W/E. UTC timestamp with ms; monotonic elapsed optional.
- Startup logs: version/build, OS build/device family, arch, LocalFolder path, config/playlist load summary, display size/refresh, D3D12 device/feature level, XAudio2 mastering format, gamepad count, format registry count, decoder library versions.
- Runtime logs: track start (path/codec/rate/channels/duration), open failure + FFmpeg error string, seek command/result, output device loss/reinit, input hotplug, suspend/resume, config write failure, scan summary. No per-frame logs.
- Rotation: on open/startup if log > 2 MB rename to `xamp.1.log` replacing old; ensure flush. Buffer lines; flush each line or on level ≥W and periodically; never log from audio callback.
- `OutputDebugStringA` mirrored when `XAMP_DEBUG_LOG` or Debug build; release still writes LocalState file. Prevent duplicate initialization.
- Crash handling: top-level guard logs exception code + phase; avoid swallowing errors silently: UI toast + log for recoverable failures; fatal shows brief graceful message if possible then exits; UWP crash reporting remains OS-level.

## 8. Verification Checklist

- Round-trip INI with all keys, unknown keys, malformed lines, out-of-range values, CRLF and no trailing newline.
- Cold start: missing config/playlist → defaults + demos path; corrupt config backup; missing playlist files skipped + toast; drive unplugged.
- Suspend during active playback and during playlist scan: resume restores state/input/audio, scan canceled cleanly.
- Reset defaults preserves listed fields, writes file, reflects immediate UI values.
- Playlist M3U8 diff against tui-produced fixture; load tui fixture and vice versa on PC.
- Browser: 10k-entry directory responsiveness, unreadable folder, deep recursive add cap 4, duplicates, cancel navigation during scan.
- Log rotation at 2 MB; timestamps/paths; no log from audio callback; no per-frame log spam.
