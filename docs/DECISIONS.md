# Decisions (ADR Summary) — X-Amp v2

Statuses: Accepted (applies to plan), Tentative (verify in milestone task before relying), Deferred (M4+ research).

## Accepted

| ID | Decision | Rationale / alternatives rejected |
|---|---|---|
| D-01 | Rewrite as native C++20 UWP x64 app, removing C#/XAML scaffold, Win2D, Vortice, Serilog, SQLite | Existing x-amp is only a 5-file scaffold with no implementation; UWP required for Xbox dev mode; C++ delivers FFmpeg/XAudio2/D3D12 and ImGui with small footprint. WinUI 3 rejected (Xbox UWP constraint). |
| D-02 | Use ImGui over Direct3D 12 for all UI; custom vector DrawList widgets; no XAML screens | Immediate-mode controller focus and rapid dense deck UI; proven in UWP sibling sample; avoids Win2D/Vortice. |
| D-03 | `tui-amp` is the functional/behavioral parity reference (commit `69475d3`), documented feature inventory over README marketing | tui has working implementation; README may overstate; port what exists and validate against source. |
| D-04 | Raw FFmpeg libraries from `FFmpegInteropX.UWP.FFmpeg` 8.1.2 NuGet; no managed FFmpegInteropX API; no custom FFmpeg build initially | Fastest proven path to broad codecs in UWP with prebuilt x64 DLLs; license needs notices (LGPL package). If package missing needed decoders, evaluate M3 custom build separately. |
| D-05 | XAudio2 output, 48 kHz float stereo pipeline, fixed 10 ms buffers, SPSC PCM ring, callback allocation/lock-free | OS-native low-latency output; proven Xbox UWP; deterministic DSP platform. WASAPI rejected (UWP/api overhead), AudioGraph kept only as emergency fallback not planned. |
| D-06 | Own port of tui DSP: 10-band peaking biquads, presets, balance/volume, analyzer | Parity and testability; FFmpeg filtergraph adds dependency and diverges from tui values. |
| D-07 | Do not spawn external decoder processes (openmpt123, vgmstream-cli, ffplay, etc.); use in-process FFmpeg/native libs or mark format unsupported | UWP AppContainer/Xbox prohibits process launch pattern; parity of format list is not allowed to become broken silent behavior. |
| D-08 | UI text in English, matching tui; docs/planning in English for shared project record; chat Portuguese per user | User expects English product UI; parity labels; docs keep project durable across sessions. |
| D-09 | Fixed controller mapping for v2 (GAMEPAD.md); no remapping UI | Remapping adds scope and persistence; standard Xbox button names; revisit later only if demand. |
| D-10 | UWP broadFileSystemAccess (`runFullTrust` app) for local media drives; Win32 FromApp APIs first, WinRT storage fallback if blocked | Proven with sibling x-files; Xbox USB storage needs drive enumeration; full-trust UWP allowed in dev mode. |
| D-11 | State stored in UWP LocalFolder: `config.ini`, `playlist.m3u8`, `logs/xamp.log`; atomic writes, 10 s autosave, suspend flush | Explicit app data; mirrors tui file formats for PC portability; UWP sandbox prevents tui desktop path. |
| D-12 | Six tui themes ported as token tables; no custom skin system in v2 | Parity and consistency; skin engine legacy backlog M4+. |
| D-13 | Four tui visualizers ported; old Win2D/Milkdrop/Vortice visualizers deferred M4 | Avoid huge scope; prioritize complete parity first. |
| D-14 | Milestones M0–M3 form v2 scope; M4 backlog separate entitlements | Honest tracking, incremental verification on hardware. |
| D-15 | Keep GPL-3.0; track third-party license notices as build deliverable | tui/x-amp license lineage and FFmpeg/Lato/ImGui requirements. |
| D-16 | Use one installed MSVC v143/VS2022 + SDK 26100 with direct MSBuild scripts and no vcpkg | Avoid new infra; package prebuilt FFmpeg/ImGui vendored source; simpler reproducible build. |

## Tentative (must confirm empirically or in source-read tasks)

| ID | Decision under verification | When / test |
|---|---|---|
| T-01 | XAudio2 behavior for Stop on pause and queued buffers; SamplesPlayed position formula | M1 audio spike; may require buffer retention/resubmit design; adjust PLAYBACK and tests |
| T-02 | FFmpeg DLLs/import libs usable directly in C++ UWP; direct file open allowed under broad FS | M1 first spike; fallback custom AVIO and headers/import lib generation |
| T-03 | Explicit 48 kHz stereo float mastering format accepted on Xbox; else convert final output to device format | M1 log actual format; DSP/analyzer remains 48k |
| T-04 | UWP CoreWindow D3D12 swap chain pattern from sibling sample works on both PC and Xbox; triple/double buffer | M0 skeleton; document exact method |
| T-05 | Whether tui's analyzer taps pre-volume or post-volume, EQ before/after analyzer | Read `audio.zig`/`dsp.zig` during M1; update PLAYBACK if different |
| T-06 | Exact tui keyboard key pair "Z / B Prev/Next" and browser Enter folder/file semantics; repeat default value, playlist dedupe, M3U8 details | M1/M2 source-read slices; update docs before claiming parity |
| T-07 | UWP/Xbox Gamepad delivers Menu/View glyph events consistently | M0/M1 hardware test; if reserved, adjust mapping note |
| T-08 | Native tracker/console decoder libraries compile and work in UWP x64 without unsupported APIs | M3 per-library spike gates before registry availability |

## Deferred (M4+)

- Video playback/subtitles; album art/library database; streaming/DLNA; richer Milkdrop-style visualizers; custom skins; metadata enrichment; remappable controls; localization; background audio/media controls; import of tui desktop config. See FEATURES/STREAMING.

## Rejected / Removed (do not reintroduce without ADR)

| ID | Rejected | Why |
|---|---|---|
| R-01 | Keeping or extending C#/WinUI/XAML stack | Scaffold only; UWP console constraint and native stack selected |
| R-02 | Nerd Font / terminal-cell rendering on console | Requires font install/assets and TV legibility; vector UI replaces |
| R-03 | SQLite/Serilog/Boost/vcpkg for v2 | Unneeded weight; existing config/playlist/log formats suffice |
| R-04 | Win2D/Vortice for parity visualizers | ImGui DrawList over D3D12 sufficient; old visualizers backlog |
| R-05 | External MIDI synth / subprocess decoders | Not available/allowed on Xbox UWP; deterministic in-process engines only |
| R-06 | Auto-downloading FFmpeg at build time from internet | Use pinned NuGet package with restore; reproducible offline once restored |
