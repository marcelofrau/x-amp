# M1 Notes — Parity Playback Core

**Status:** not started. Record source-read facts/spikes/evidence per slice here. Never mark parity claims before source-check or hardware observation.

## Visual & Skin Reference (`tui-amp` commit `69475d3`)

Primary visual inspiration inspected directly from `H:\Workspace\tui-amp`:
- **Winamp 2.x skin:** `winamp-skin/preview.png`, `winamp-skin/build_wsz.py`, `winamp-skin/src_bmps/viscolor.txt`, `pledit.txt`
- **Hardware-rack poster:** `social-preview.png`
- **Exact 6-theme token tables:** `src/themes.zig` (`TUI-AMP Gunmetal (Preview)`, `Winamp Classic 2.9x`, `AdTracker II (DOS OPL2)`, `RAD Player Amber CRT`, `Neon Synthwave Rack`, `P31 Phosphor Scope`)

Key visual elements to carry into the ImGui DrawList UI in `M1-11`..`M1-14`:
1. **Brushed gunmetal hardware-rack chassis**: subtle horizontal brushed steel shading, 3D metallic bevels (`bevel_hi` top/left, `bevel_lo` bottom/right), and corner rack screws.
2. **Winamp title bars**: horizontal grip stripes flanking recessed obsidian title plates (`■ X-AMP ■`, `■ EQUALIZER ■`, `■ PLAYLIST ■`) with glowing electric-cyan accent dots.
3. **Sunken CRT Obsidian LCD (`#081014`)**: subtle dot grid (`#122630`), recessed inner bevel, vector 7-segment emerald time digits (`#2EFF7A`) with dim unlit ghost segments (`#123826`), scrolling marquee title, recessed numeric `KBPS` / `KHZ` chips, and `MONO` / `STEREO` indicators.
4. **Segmented LED meters & controls**:
   - Volume slider with green→amber→red LED segments + cyan thumb cap; centered Balance slider; full-width recessed Seek bar with tick marks + cyan thumb.
   - Beveled tactile transport buttons (`⏮ ▶ ⏸ ⏹ ⏭ ⏏`) plus `SHUFFLE`, `REP`, `EQ`, `PL` buttons with glowing top LED active bars.
   - Spectrum / VU bars using the `viscolor.txt` emerald→teal→cyan→amber→orange→crimson ramp with glowing white-cyan (`#ECFAFF`) floating peak caps.
5. **Equalizer rack module**: `ON`/`BYPASS` and `PRESETS` controls, recessed live EQ curve graph with cyan spline over dot grid, plus `PRE` + 10 vertical faders (`60`..`16K`) with center-anchored cyan fill and notched metallic caps.
6. **Playlist rack module**: deep obsidian LCD list (`#081014`), emerald normal rows (`#2EFF7A`), ice-cyan playing row (`#94F5FF`), steel-blue selection bar (`#183E52`), right-aligned durations, metallic scrollbar, and bottom total-time readout (`elapsed / total`).

## Source Semantics Audit (M1-05 / T-06)
| Topic | tui-amp file:line | Fact / decision |
|---|---|---|
| Formats registry | `src/formats.zig:25-261` | Exact 213 entries across 10 categories with badges and `supports_subsong`; ported to `Core/Formats.*` with M1 decodability gating |
| Config schema & defaults | `src/config.zig:10-67` | `vu_peak_hold=true`, `marquee_speed=8`, `repeat=1` (`off=0, all=1, one=2`), `volume=82`, `midi_engine=0`; `resetDefaults()` preserves `last_browser_dir`, `last_track_idx`, `last_pos_sec`, `welcome_seen` (`nerd_font_notice_seen` alias) + unknown keys |
| Playlist & M3U8 | `src/playlist.zig:113-400`, `src/config.zig:313-364` | Deduplicates exact paths case-insensitively; `demo://<idx>` entries; `RemoveSelectedFolder` removes same folder or demo style group |
| EQ & Analyzer | `src/dsp.zig:1-580` | 10 bands (`60..16K`), Q=1.4, 10 exact presets, pre-volume studio IEC VU + adaptive AGC + Hann-compensated 1024-pt FFT + 32 log bars + 8-ch AdTracker matrix (live synth override or FFT note detection) |
| 12 Built-in Demos | `src/synth.zig:36-639` | All 12 RAD FM / OPL2 / FT2 chiptune songs ported to 48 kHz float32 stereo with scaled decay exponents + live tracker snapshot |

## Platform Spikes (M1-01 / T-01..T-04)
- **FFmpeg UWP 8.1.2 (2026-12-31):** Downloaded `FFmpegInteropX.UWP.FFmpeg` `8.1.2` via `scripts/fetch-ffmpeg.ps1` (`packages/FFmpegInteropX.UWP.FFmpeg.8.1.2/`). Headers at `include/`, x64 libs & DLLs at `runtimes/win-x64/native/` (`avcodec-62.dll`, `avformat-62.dll`, `avutil-60.dll`, `swresample-6.dll`). Deployed directly into MSIX root and verified loading cleanly in UWP AppContainer. File access uses custom `AVIOContext` over `CreateFile2FromAppW` + `ReadFile` + `SetFilePointerEx` so `broadFileSystemAccess` and Xbox USB paths work reliably.
- **XAudio2 2.9 (2026-12-31):** Inbox `xaudio2.lib` initializes cleanly in UWP AppContainer (`mastering=192000Hz/8ch`, `source=48000Hz/2ch/f32`, `16x10ms` pool, lock-free `OnBufferEnd` atomic counters, `SamplesPlayed` clock).
- **Win32 FromApp File Browser (2026-12-31):** Uses `<fileapifromapp.h>` (`GetFileAttributesExFromAppW`, `FindFirstFileExFromAppW`, `CreateFile2FromAppW`) probing `C:\`..`Z:\` + `LocalState`, depth-4 recursive scan skipping reparse points, and atomic `MoveFileExW` config/playlist saves.

## Verification Evidence
- **2026-12-31 (`v0.2.0.1`):**
  - `pwsh ./scripts/build.ps1 -Configuration Release` -> 0 C++ warnings across all modules; **29/29** `X-Amp.Tests.exe` tests passed.
  - `pwsh ./scripts/package.ps1 -Configuration Release` -> signed `AppPackages/Release/X-Amp_0.2.0.1_x64_Test/X-Amp_0.2.0.1_x64.msix` and `AppPackages/X-Amp_0.2.0.1_x64.zip` (verified `X-Amp.exe`, `avcodec-62.dll`, `avformat-62.dll`, `avutil-60.dll`, `swresample-6.dll`, `Assets/fonts/Lato-Medium.ttf`, `OFL.txt`).
  - PC UWP runtime verification (`build/runtime-check-0.2.0.1`): launched cleanly inside AppContainer; logged `formats=213`, `XAudio2 initialized`, `loaded demo #0 "Neon Highway (RAD FM)"`, `D3D12 FL 12_1`, `first ImGui frame presented`.
  - **Next:** Deploy `0.2.0.1` to Xbox Developer Mode (`pwsh ./scripts/deploy-xbox.ps1 -SkipCertificateCheck`) to verify audible demo/local playback, controller navigation, Winamp rack UI at TV resolution, USB browsing, and suspend/resume on console.

## Open Issues / Deviations
- Audio soak + USB drive letter check + Xbox hardware verification pending console test (`M1-16` / `M1-17`).
