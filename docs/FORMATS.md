# Format Support Plan — X-Amp

**Status:** planning. `tui-amp` registry baseline: 213 extensions across 10 categories (`src/formats.zig`, verified count at `69475d3`). X-Amp preserves the registry surface/classification; actual decoding is tiered by proven UWP-compatible decoder.

## 1. Registry Design (Core)

`Core/Formats` exposes:
- extension (lowercase, without dot) → `FormatInfo { category, display_name, badge/short label, subsong_capable?, decoder_tier }`.
- Categories match tui-amp (`formats.zig`): Modern/Hi-Res Audio, Lossy/Streaming Audio, Tracker, Console/Chiptune, Retro/Computer, MIDI, Playlist? (tui registry likely audio categories only; port exact enum names from source during M1 slice; format count 213 includes all listed).
- API: `formats::lookup(path)`, `is_supported(path)`, `category_of(path)`, `category_label`, `badge`, `supports_subsongs(format)` and registry enumeration for browser/docs/tests. No terminal/UI dependency.
- Browser filter = registry membership; decoder availability still produces visible "Cannot play" if tier not built (never advertise playback that silently does nothing). Better: registry `is_supported` gates browser visibility only for formats whose decoder is present in current build; planned-but-unbuilt formats kept in table with `decoderTier=none` and excluded/hidden or dimmed with badge? Decision: browser lists only decodable formats in current build; format unit tests assert expected shipped set. SDK docs/FEATURES state 213 registry entries preserved but decode tiers differ by milestone. UI tech badge uses category.
- Preserve exact extension list/category mapping from tui, port to C++ data table + automated test reading tui source? Unit test asserts count 213 and specific spot checks; don't depend on H:\Workspace\tui-amp at build time (copy table into repo).

## 2. Decoder Tiers

| Tier | Implementation | Formats (target) | Milestone | Validation |
|---|---|---|---|---|
| A — FFmpeg bundled | FFmpeg 8.1.2 raw libs via NuGet | WAV, AIFF, MP3, FLAC, OGG Vorbis, Opus, M4A/AAC/ALAC, WMA, AC3? WV, APE, MPC, TTA, TAK?, DSF/DFF? — verify FFmpeg configured decoders in package experimentally | M1 core subset proven; expand table as validated | Decode test suite files; inspect package `avcodec` list at runtime/log; each claimed format must have a played fixture on Xbox/PC |
| B — Built-in demo synth | Port tui `synth.zig` | `demo://` entries (12), not extension registry | M1 | Audible test each demo; unit sequences |
| C — Built-in MIDI synth | Port tui MIDI + 6 engines | `.mid .midi .rmi .kar` | M3 | MIDI fixtures across engines; tempo/controls tests |
| D — M3 candidate native libs | libopenmpt (trackers), libgme (console chiptune), vgmstream (console streams), ZXTune core (ZX/retro), libsidplayfp/??, libADLmidi/OPL2 player for RAD/A2M? Licensing+build spike first | Tracker MOD/XM/S3M/IT/etc.; NES/SPC/GB/VGM/PSF/GYM; maybe SID/AY/SAP depending lib feasibility | M3 | Each library spike proves: compiles x64 with MSVC/UWP, no forbidden APIs at runtime, license compatible, fixture plays audibly, binary size acceptable; otherwise format remains unshipped (registry tier none) with docs update |
| E — Unsupported/deferred | Show error if encountered via playlist or browser hidden | RIFF/RAD/OPL2 raw beyond synth, exotic console formats without maintained permissive library (e.g. proprietary PS3/PS4/DSF? check) | M3 docs | Listed explicitly in this doc as unsupported; no false promises |

Note: tui uses external commands for tracker/console formats. Xbox UWP cannot spawn them; if no Tier D library works for a format, it is a documented platform limitation, surfaced as "Cannot play" if a saved playlist contains it. Never re-enable subprocess plan.

## 3. FFmpeg Package Capability Check (first M1 task)

Before claiming format coverage:
1. Inspect NuGet `FFmpegInteropX.UWP.FFmpeg` 8.1.2 package contents/LICENSE/version; confirm raw `avcodec-*.dll`, `avformat`, `avutil`, `swresample` available for x64 UWP and import headers available or generate from matching headers.
2. Build tiny decoder probe/unit or log `avformat_open_input` on fixture files: WAV PCM, MP3, FLAC, OGG Vorbis, Opus in Ogg, M4A AAC, M4A ALAC, WMA, WavPack, Ape, DSF, DSD? Record accepted/rejected list into docs.
3. Verify decoder set from package (FFmpegInteropX builds may drop some decoders). Update Tier A table with actual verified support; hidden unsupported formats must be removed from registry shipped gating (`available` flag) rather than failing on use.
4. For multi-stream formats, choose audio stream; subtitle/video streams ignored M1.

## 4. Subsongs and Multi-track Formats

- FFmpeg containers may expose multiple audio streams; subsong count = audio streams count? Only mark for formats where meaningful and tui marks `subsong` flag; use tui registry metadata ported. Engine exposes `subsong_count`, `subsong_idx`, `set_subsong(from UI prev/next)`; decoder selects stream and reinitializes; UI shows `SUB x/y` chip only when count >1 (or format flagged?). M3 native tracker/console decoders may expose order patterns/subtracks beyond streams; map same API.
- Switch subsong resets position 0, preserves playing state, updates duration/metadata; log change. If unsupported count≤1 controls hidden/disabled via snapshot.

## 5. Validation Matrix

Each format decoder claim needs:
- fixture path/source/license kept outside repo or tiny generated test tones; documented manual hardware playthrough date + logs.
- Play/pause/seek near end; different native sample rate/channel; metadata read; duration; error file truncated/corrupt gives visible error not crash.
- Registry test: supported-in-build lookup matches decoder availability map; no unsupported extension appears in browser.
- Performance: FLAC/MP3 CPU load low enough on Xbox; seek latency logged.

## 6. Categories (port exact names from tui `formats.zig` during slice)

Approximate grouping observed in tui docs: modern/Hi-Res (FLAC/WAV/AIFF/ALAC/WV/APE/TTA/TAK/SHN/DSD/QOA/...), lossy (MP3/OGG/OPUS/M4A/AAC/WMA/MPC/...), trackers (MOD/XM/S3M/IT/MPTM/MED/STM/MTM/669/OKT/FAR/ULT/AMF/UMX/J2B/MO3/PSM/...), consoles (NSF/SPC/GBS/VGM/VGZ/GYM/PSF/XA/STR/VAG/USF/ADX/GSF/2SF/BRSTM/BFSTM/BCSTM/DSP/HPS/...), retro (SID/RAD/A2M/DRO/HSC/D00/HES/KSS/AY/SAP/...), MIDI (MID) etc. Exact 10 categories/short badges copied from source; do not invent or drop extensions without documenting why in FORMATS change list.
