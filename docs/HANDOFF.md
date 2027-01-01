# X-Amp — Session Handoff

**Last updated:** 2026-04-16 (repo HEAD `fdbe5d9`)  
**Current installed Xbox build:** `X-Amp.Xbox_0.2.2.0_x64__p1t7ev8a7k0b2`  
**Branch:** `master` (clean working tree; pre-existing untracked legacy assets `X-Amp/Assets/LockScreenLogo.scale-200.png` and `X-Amp/Assets/tiles/` intentionally left untracked)

---

## 1. Current State (What Is Built & Working)

- **Stack:** Native C++20 UWP x64 (`X-Amp`) + Direct3D 12 + Dear ImGui (`v1.89.5 WIP` vendored) + XAudio2 + FFmpeg 8.1.2 (`FFmpegInteropX.UWP.FFmpeg.8.1.2` with `avcodec-62`, `avformat-62`, `avutil-60`, `swresample-6`, `swscale-9`) + WGI Gamepad.
- **Quality gate:** `pwsh ./scripts/build.ps1 -Configuration Release` compiles with **0 C++ warnings** (`/W4`), **30/30** unit tests pass (`X-Amp.Tests.exe`), signed MSIX (`AppPackages/Release/X-Amp_0.2.2.0_x64_Test/X-Amp_0.2.2.0_x64.msix`) packages cleanly and deploys to Xbox Dev Mode via `pwsh ./scripts/deploy-xbox.ps1 -SkipCertificateCheck`.
- **Recent commits:**
  - `0d6e38c` — M1 core: FFmpeg/XAudio2 audio engine, 10-band EQ + 10 presets, studio VU/FFT/CRT/Waterfall/AdTracker analyzer, 12 built-in OPL3/Tracker demos, Win32 AppContainer file browser, INI + M3U8 persistence.
  - `8c674ec` — Console 2/3 full-bleed visualizer stage + 1/3 right dock (Winamp Deck + Playlist) + floating Equalizer overlay + bottom vector Xbox glyph bar + `VisualFx` animations.
  - `8c1da9e` — FFmpeg video playback inside the 2/3 stage + Fullscreen Cinema mode (`View` / `F` / `F11`) with auto-hiding HUD.
  - `301d71c` — Classic tactile Winamp transport buttons (`|< << > || [] >> >| ^` + `EQ / SHUFFLE / REP / MUTE`) with physical press/sink animation triggered by gamepad, Google Fonts **Chakra Petch** (`SemiBold` + `Bold`), optically centered Xbox glyphs.
  - `fdbe5d9` — First video perf pass (deferred `sws_scale`, `SWS_FAST_BILINEAR`, zero-copy swap, skip VU/Analyzer/VisualFx on video), 100% global gamepad controls (removed focus regions), playlist & browser auto-scroll, removed top stage pills, reordered visualizers (`0=Winamp FFT` default, `1=CRT Scope`, `2=Waterfall`, `3=AdTracker II` last).

---

## 2. Priority #1 for Next Session — Video Performance on Xbox (Still Slow!)

The user tested `v0.2.2.0` on real Xbox hardware and reported that **video playback is still slow**.

### Root-Cause Investigation Plan (Measure First!)
1. **Instrument per-stage timings** in `xamp.log` (or a lightweight debug overlay / 1-second rolling log when playing video) to pinpoint the exact bottleneck on Xbox hardware:
   - `av_read_frame` + `avcodec_receive_frame` (CPU decode time & codec/resolution of the user's test file — e.g. 1080p/4K H.264/HEVC/VP9/AV1)
   - `sws_scale` time (YUV → RGBA conversion on CPU)
   - `D3D12Renderer::UpdateVideoFrame` upload time (`memcpy` + `CopyTextureRegion`)
   - Actual video FPS presented vs target stream FPS + audio/video queue depths.
2. **Architectural bottlenecks still present in `v0.2.2.0`:**
   - **Coupled single-thread audio/video decode in `AudioEngine::WorkerMain()` (`X-Amp/Audio/AudioEngine.cpp`):** Demux & video decode only happen inside the audio buffer fill loop (`QueuedBuffers() < 12` + `wait_for(5ms)`). Heavy video frames stall the audio thread, and conversely audio cadence throttles video frame draining. **Fix:** decouple into a dedicated video decode thread (with bounded packet/frame queue) or dedicated media pipeline.
   - **Software-only decoding (`avcodec_open2` with no hardware acceleration):** On Xbox Series S/X Dev Mode, UWP apps get constrained CPU budget (limited cores/clocks) while **hardware video decode (D3D11VA / DXVA2 / Media Foundation `IMFSourceReader` with DXGI device manager)** runs on dedicated AMD VCN silicon (4K60 H.264/HEVC/VP9/AV1 at <2% CPU!).
     - Check whether `FFmpegInteropX.UWP.FFmpeg.8.1.2` was compiled with `d3d11va` / `dxva2` hwaccel enabled (`av_hwdevice_iterate_types`) — **or** use Windows Media Foundation (`IMFSourceReader` + D3D11/D3D12 shared texture) as hardware fast-path for MP4/MKV/H.264/HEVC with FFmpeg fallback!
   - **CPU `sws_scale` YUV→RGBA + 4 bytes/px upload:** Moving YUV420P/NV12 → RGB conversion to a **D3D12 Pixel Shader** (uploading Y + UV planes directly, 1.5 bytes/px instead of 4 bytes/px) completely eliminates `sws_scale` CPU cost AND cuts PCIe/upload bandwidth by 2.7×!
   - **Check `D3D12Renderer::EndFrame()` / vsync / swap-chain wait:** Confirm `Present(1, 0)` vs video upload isn't causing GPU/CPU sync stalls (`WaitForFrame`) when recreating or copying video textures.

---

## 3. Priority #2 for Next Session — UX Improvements (User Review)

The user also noted there are **important UX adjustments** they want to walk through together at the start of the next session. Before making speculative UX changes:
1. Ask the user for their list of UX feedback items (from testing `v0.2.2.0` on Xbox).
2. Confirm what test video files (codec, resolution, container, source: USB vs LocalState) were slow on Xbox so we benchmark against the exact scenario.
3. Also note for future milestones: the user plans to add **more visualizers** later (one step at a time, after video performance + UX feel solid).

---

## 4. Quick Commands & Environment Notes

```powershell
# Build Release x64 + run 30 unit tests (uses VS2022 pinned in scripts/common.ps1)
pwsh ./scripts/build.ps1 -Configuration Release

# Package signed Release x64 MSIX + ZIP
pwsh ./scripts/package.ps1 -Configuration Release

# Deploy to Xbox Dev Mode (.env is already configured in repo root)
pwsh ./scripts/deploy-xbox.ps1 -SkipCertificateCheck
```

- **Important UWP / Xbox notes:**
  - Keep MTA `winrt::init_apartment()` in `wWinMain` (`X-Amp/App/App.cpp`).
  - Keep `#pragma warning(push) / disable : 4244 / pop` around FFmpeg `extern "C"` includes.
  - Never stage or delete the pre-existing untracked `X-Amp/Assets/LockScreenLogo.scale-200.png` or `X-Amp/Assets/tiles/`.
  - Live PC screenshot validation works by extracting the `.msix` to `build/runtime-check-<ver>`, stripping `AppxSignature.p7x`/`AppxBlockMap.xml`/`[Content_Types].xml`, `Add-AppxPackage -Register AppxManifest.xml`, launching via `explorer.exe "shell:AppsFolder\X-Amp.Xbox_p1t7ev8a7k0b2!App"`, and capturing with `DwmGetWindowAttribute` + `Graphics.CopyFromScreen` (Win32 `keybd_event` for input).
