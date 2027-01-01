# X-Amp — Session Handoff

**Last updated:** 2026-04-17  
**Current installed & running Xbox build:** `X-Amp.Xbox_0.2.7.0_x64__p1t7ev8a7k0b2` (`10.0.0.98`, live probe on `:8765`)  
**Branch:** `master` (uncommitted working tree from `v0.2.2.1` → `v0.2.7.0`; commit/split into clean atomic commits whenever ready; NEVER stage or delete pre-existing untracked `X-Amp/Assets/LockScreenLogo.scale-200.png` or `X-Amp/Assets/tiles/`).

---

## 1. Current State (Built, Tested & Verified Live on Xbox Series X/S)

- **Stack:** Native C++20 UWP x64 (`X-Amp`) + Direct3D 12 + Dear ImGui (`v1.89.5 WIP` vendored) + XAudio2 + FFmpeg 8.1.2 (`FFmpegInteropX.UWP.FFmpeg.8.1.2`) + WGI Gamepad + Winsock2 HTTP Diagnostic Probe.
- **Quality gate:**
  - `pwsh -NoProfile -File .\scripts\build.ps1 -Configuration Release` compiles with **0 C++ warnings** (`/W4`).
  - **45/45** unit tests pass (`X-Amp.Tests.exe` — including probe helpers, perf metrics, playlist batch remove/sort, and SRT/VTT/ASS subtitle parsing + Windows-1252 PT-BR decoding).
  - Signed Release MSIX (`AppPackages/Release/X-Amp_0.2.7.0_x64_Test/X-Amp_0.2.7.0_x64.msix`) installs & launches cleanly on Xbox Dev Mode (`10.0.0.98`, Game mode, `5120 MB` RAM limit, `1920x1080`).

---

## 2. Major Milestones Completed This Session (`v0.2.2.1` → `v0.2.7.0`)

### A. Live HTTP Diagnostic Probe & Per-Stage Telemetry
- **Core:** `X-Amp/Core/ProbeHelpers.h`, `X-Amp/Core/PerfMetrics.h/.cpp` (ring-buffered per-stage latency p50/p95/max + dominant bottleneck detection).
- **Platform:** `X-Amp/Platform/ProbeServer.h/.cpp` — Winsock2 HTTP server on TCP `8765` (fallback `8766..8768`), capabilities `internetClient`, `internetClientServer`, `privateNetworkClientServer` in `X-Amp/Package.appxmanifest`.
  - **GET:** `/status`, `/perf[?reset=1]`, `/logs[?lines=N]`, `/config`, `/playlist`, `/files[?path=...]`, `/mode`, `/dump` (raw BMP of last decoded video frame).
  - **POST** (requires header `X-XAmp-Control: 1`): `/play`, `/pause`, `/stop`, `/next`, `/prev`, `/seek?sec=...`, `/fullscreen`, `/message`, `/mode`.
- **Scripts:** `scripts/probe.ps1` and `scripts/xbox.ps1` (stop/launch/status via Device Portal `:11443` using `.env`).

### B. Xbox Video Pipeline & HDR10 Color Fixes
- **Decoupled packet queues & ahead-of-clock video pump (`X-Amp/Audio/FFmpegDecoder.h/.cpp`, `AudioEngine.h/.cpp`):**
  - Separate `m_audioPktQueue` (512) & `m_videoPktQueue` (256) + `PumpVideoUntilPts(masterPts + 0.15)` fixed Xbox playback from **4.3 FPS → locked 24.0 FPS** on 1080p HDR10 HEVC & 1080p x265, and **29.4 FPS** on 29.97 FPS H.264, with `0` drops, `0` underruns, `av_sync_lag ~ 0ms`.
  - Anchored `m_seekBaseSec` to exact first decoded audio sample PTS (`m_audioClockAnchored`) after Open/Seek/Stop.
- **HDR10 PQ → SDR tone-mapping & colorspace fix (`FFmpegDecoder.cpp`):**
  - Fixed green/washed-out cast on BT.2020 HDR10 MKVs (`A Era do Gelo`) via `sws_setColorspaceDetails` (BT.2020/BT.709/BT.601 + TV/JPEG range), `SWS_BILINEAR`, and LUT-based `ApplyHdr10PqToSdrInPlace` (PQ→linear LUT + BT.2020→Rec.709 matrix + branchless extended Reinhard + 512-entry `sqrt`-indexed sRGB LUT) for `AVCOL_TRC_SMPTE2084`.
- **LT/RT Video Seek Fix (`FFmpegDecoder.cpp`, `AudioEngine.cpp`, `PlayerUi.cpp`):**
  - Replaced per-frame 60 Hz `+0.033s` continuous trigger seeks (which snapped back to the same prior keyframe on H.264/HEVC) with **discrete stepped trigger seeks** (`±10s` on press, repeating while held with acceleration to `±30s` / `±60s`), `AudioEngine` seek coalescing, and forward keyframe-progress constraint (`avformat_seek_file` with `minTs = currentPos + 0.25s`, fallback to backward near EOF).
  - Verified live on Xbox across all 5 USB test videos (`+10s`, `+30s`, `-10s`, 0 drops/underruns).

### C. Console UX Overhaul (`v0.2.4.0` → `v0.2.7.0`)
- **Xbox Screen Dim / Screensaver Prevention:** `DisplayRequest` keep-awake in `X-Amp/App/App.cpp` (`AcquireDisplayKeepAwake` / `ReleaseDisplayKeepAwake` tied to window visibility & suspend/resume).
- **Compact Deck (`PlayerUi.cpp`, `WinampWidgets.cpp`):**
  - Full-width 24-bar vertical Winamp spectrum analyzer inside LCD (`Widgets::DrawMiniSpectrum`).
  - **Combined single-line Seekbar (~76%) + Compact Volume (≤ 22% with `DrawSpeakerIcon` + LED bar + `%`)**, no draggable thumbs, no Balance control.
  - 7 pure transport buttons (`|< << > || [] >> >|`) + 4 passive LED status pills (`EQ`, `SHUF`, `REP`, `MUTE`).
  - Classic Winamp **3-line brushed titles** (`DrawWinampTitleBar`) without square box around text, and simplified single 1px metallic rack border (`DrawRackChassis`, removed double cyan border).
- **Smoothed Vector Play Glyphs (`WinampWidgets.cpp`, `GamepadGlyphs.cpp`):**
  - `Widgets::DrawSmoothTriangle` (9-point filleted convex polygon) eliminates jagged edges across playlist rows, LCD, transport buttons, fullscreen OSD, and legend bar.
- **Fullscreen Cinema Playback OSD & Milkdrop-style Visualizer Title OSD (`PlayerUi.cpp`):**
  - Auto-hiding cinema playback bar in Fullscreen (`View`), plus transient visualizer name OSD (removed persistent `"WINAMP FFT"` badge on bottom bar).
  - Video files keep clean filenames in playlist/marquee/OSD (embedded MKV `title` tags no longer overwrite filenames).
- **Right-Edge Slide-Out Flyout Menu & Submenus (`PlayerUi.cpp`):**
  - Fixed same-frame modal open/close bug (`modalBeforeGlobal` guard in `UpdateAndRender`).
  - **`X-AMP MENU`** (`Menu` button): Open Files/USB, Equalizer, **Audio Track** (when video), **Subtitles** (when video), Theme, Visualizer, Shuffle, Repeat, Mute, **Manage Playlist**, Preferences.
  - **`MANAGE PLAYLIST`** submenu (Winamp-style): Add File, Add Folder, **Multi-Select Tracks**, Remove Selected Track, Remove Selected Folder, Clear All Tracks, Sort A–Z, Load 12 Demos, Save Playlist (`B` returns to Main Menu).
  - **Menu-Initiated Multi-Select Mode** (`m_multiSelectMode` + `m_multiSelected`): checkboxes on playlist rows (`[A]` toggle, `[X]` all/none, `[Y]` remove checked, `[B]` done).
  - Icon-first bottom legend bar (`[A] ▶‖`, `[B] ■`, `[LB/RB] ⏮⏭`, `[LT/RT] ⏪⏩`, `[D-Pad LR] Vis`, `[View] Full`, `[Menu] Menu`), Right Stick volume kept implicit.

### D. Video Audio Track Switching & Subtitles (`v0.2.7.0`)
- **Pure-C++20 Subtitle Parser (`X-Amp/Core/Subtitles.h/.cpp`):**
  - Supports `.srt`, `.vtt`, `.ass`, `.ssa` (auto-detects valid UTF-8 vs Windows-1252/Latin-1 for PT-BR accents, strips `{\...}` ASS override tags & HTML tags, normalizes `\N`, extracts FFmpeg `AVSubtitleRect::ass` payload).
- **Embedded Audio & Subtitle Streams (`FFmpegDecoder.h/.cpp`, `AudioEngine.h/.cpp`):**
  - Enumerates all embedded `AVMEDIA_TYPE_AUDIO` & `AVMEDIA_TYPE_SUBTITLE` streams on `Open()`.
  - Live `SelectAudioStream(streamIndex)` switches track without restarting from 0 (reopens codec + swresample, seeks back to current position).
  - Live `SelectEmbeddedSubtitle(streamIndex)` decodes embedded text subtitle packets via `avcodec_decode_subtitle2` in `DemuxOnePacket()`.
  - Live `SelectExternalSubtitle(path)` reads `.srt`/`.vtt`/`.ass`/`.ssa` from USB via `Win32FileSystem::ReadFileBytesFromApp` (`CreateFile2FromAppW`) and `ListSubtitleFilesInFolder` (matching-stem files sorted first).
  - Verified live on Xbox: detected `2` audio tracks + `1` sub track on `A Era do Gelo`, `2` audio + `1` sub on `Ernest & Celestine`, `2` audio + `2` subs on `Fullmetal Alchemist`.
- **Cinema Subtitle Overlay (`PlayerUi::RenderVideoSubtitlesOverlay`):**
  - Centered word-wrapped bold white text + dark translucent pill + drop shadow at bottom of video rect, automatically lifted above the Fullscreen Playback OSD when `hudAlpha > 0`.

---

## 3. Recommended Next Steps for Incoming Agent

1. **Test & polish Audio Tracks + Subtitles with user feedback:**
   - User has not yet tested `v0.2.7.0` interactively on the Xbox TV (just installed & probe-verified).
   - Potential follow-ups if user asks:
     - **Bitmap subtitles (PGS / VobSub)** — currently detected and labeled `(Bitmap)` as unsupported; can be rendered as RGBA overlay textures via `AVSubtitleRect::data[0]/data[1]` palette blit into a D3D12 texture if needed.
     - **Auto-select preferred audio/subtitle language** (e.g. remember preference for PT-BR or auto-load matching `.srt` file in folder).
     - **Subtitle styling options** in Preferences (font size, vertical offset, sync delay ±ms).
     - **Probe control endpoints for audio/subtitle switching** (`/audio_track?stream=...`, `/subtitle?stream=...` or `?path=...`) if automated QA is desired.
2. **Git commit hygiene:**
   - Working tree currently holds all changes from `v0.2.2.1` → `v0.2.7.0`. Once the user signs off on `v0.2.7.0`, offer to split/commit cleanly (while keeping `X-Amp/Assets/LockScreenLogo.scale-200.png` and `X-Amp/Assets/tiles/` untracked).
3. **Future features previously mentioned by user:**
   - **More visualizers** (Milkdrop-inspired presets / shaders — user mentioned wanting to expand visualizers after video + UX feel solid).
   - **Hardware video decode (`d3d11va`/`d3d12va`) + D3D12 YUV→RGB pixel shader** — only needed if 4K60 HEVC/AV1 is targeted (current 1080p software decode runs at ~0.05 ms/frame decode + ~4.7 ms swscale = locked 24/30 fps on Xbox Zen 2).

---

## 4. Quick Commands & Pitfalls

```powershell
# Build Release x64 + run 45 unit tests (VS2022 pinned in scripts/common.ps1)
pwsh -NoProfile -File .\scripts\build.ps1 -Configuration Release

# Package signed Release x64 MSIX + ZIP
pwsh -NoProfile -File .\scripts\package.ps1 -Configuration Release

# Deploy & launch on Xbox Dev Mode (.env already configured for 10.0.0.98)
pwsh -NoProfile -File .\scripts\xbox.ps1 stop
pwsh -NoProfile -File .\scripts\deploy-xbox.ps1 -SkipCertificateCheck
Start-Sleep -Seconds 2
pwsh -NoProfile -File .\scripts\xbox.ps1 launch

# Live Xbox telemetry probe
pwsh -NoProfile -File .\scripts\probe.ps1 status -Xbox
pwsh -NoProfile -File .\scripts\probe.ps1 measure -Xbox
```

**Important pitfalls to remember:**
- Always wait ~2s between `deploy-xbox.ps1` and `xbox.ps1 launch` (otherwise Device Portal's package list can still report the previous version momentarily).
- Use `CreateFile2FromAppW` / `FindFirstFileExFromAppW` (via `Win32FileSystem`) for any USB (`E:\...`) file access — `std::ifstream` can fail outside UWP `LocalState`.
- Keep MTA `winrt::init_apartment()` in `wWinMain` (`X-Amp/App/App.cpp`) and `#pragma warning(push) / disable : 4244 / pop` around FFmpeg `extern "C"` includes.
- Remember the same-frame modal input guard (`modalBeforeGlobal` in `PlayerUi::UpdateAndRender`) whenever adding new modals triggered by buttons that also close modals.
- Test videos on Xbox USB: `E:\xfiles\videos\` (`A Era do Gelo` 1080p HDR10 HEVC Dual PT-BR, `Ernest & Celestine` MKV, `Fullmetal Alchemist` 1080p x265 Dual + 2 subs, `UNIX.mp4`, `Warriors of the Net` MKV).
