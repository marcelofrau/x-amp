# Visualizers — X-Amp

**Status:** design plan. Four parity modes from `tui-amp` (FFT, TRK/AdTracker, CRT, WFL/Waterfall) are implemented in M1 with custom ImGui/DrawList vector rendering over analyzer snapshots. Legacy Win2D/Milkdrop/Vortice ideas are deferred to M4 and not part of v2 parity.

## 1. Shared Analyzer Snapshot

Audio decode thread updates `AnalyzerState` from post-EQ stream at 48 kHz; UI copies immutable `AnalyzerFrame` once per rendered frame:

| Field | Size / meaning |
|---|---|
| `bands[32]` | Magnitude 0..1 per logarithmic band (port tui computation from `dsp.zig`; includes smoothing/decay applied in analyzer, not renderer) |
| `band_peaks[32]` | Peak values with hold/decay honoring `vu_peak_hold` |
| `vu_l`, `vu_r` | dB or normalized values per tui; clamp to theme meter range |
| `vu_peak_l/r` | Peak holds per mode |
| `scope_l[512]`, `scope_r[512]` | Latest waveform samples, scaled/clipped according to tui |
| `phase_corr` | −1..+1 smoothed stereo correlation |
| `rows[24][32]` | Waterfall history ring newest first? Define newest at top/bottom matching tui; shift per FFT hop |
| `tracker` | 8 channels: name, note, instrument, volume, row/pattern, level/peak; active flag; pattern rows text data/hex grid supplied by synth engines; current pattern/row/BPM |
| `active` / `silent` | whether audio engine is running and producing signal |
| `sample_rate=48000`, `fft_size=1024` | fixed config |

Port exact formulas/constants from tui (`dsp.zig` FFT, band mapping, decay) in a platform-neutral `Core/Dsp/Analyzer`; unit tests with generated tones verify bands/VU/phase before UI work. Renderer never computes FFT.

## 2. Layout and Theming

- Visualizer renders inside deck inset LCD rectangle (~1030×280 logical at 1080p, more if panels hidden? stays deck row) with clipped area; theme supplies `vis_*` tokens. Border/padding ~10 units; CRT themes add scanline overlay (subtle horizontal lines alpha) and optional vignette drawn as cheap gradient/rects; avoid heavy shader dependency for M1.
- All four modes have distinct composition but share top-left mode tag? Mode chips sit under/over panel (FFT/TRK/CRT/WFL) drawn as UI tabs, not inside visualization. The visualizer view itself is 100% content + theme background/grid. Idle when stopped shows static baseline/grid, not random animation.
- Resolution independent: coordinates normalized [0,1] scaled to panel pixel rect, rounded lines crisp, no per-frame heap allocation (fixed arrays).

## 3. Mode 1 — FFT (Winamp-style Spectrum)

Parity behavior from tui FFT view:
- 32 vertical bars spanning panel width (minus side dB/frequency axis margin ~52 units scaled), baseline at bottom, each bar height from smoothed band magnitude mapped to dB/linear scale ported from tui. Bars separated 2–4 px; width computed. Plasma/segment styling: prefer discrete LED segments (e.g., stacked blocks with 2px gap) or smooth bars? Reference tui likely block-character spectrum with gradient colored foreground. Vector adaptation: segmented bars of 12–16 cells with per-cell color ramp from theme tokens (low→high accent) and darker unlit cells, preserving retro hardware look. Keep peak markers (small cap line/triangle) at `band_peaks` with hold/decay. Axis labels at bottom: `60`, `250`, `1K`, `4K`, `16K` (or tui equivalent frequencies) in small dim text; dB scale maybe side labels `0`, `-12`, `-24`, `-36`? Only if fits and matches tui; choose frequency axis plus subtle horizontal grid at −12/−24 dB. Keep implementation drawing unclipped bars >=0 height; clamp band values.
- When audio silent, bars fall/peak holds decay according to analyzer; renderer draws values only.
- Verify tui exact bar color ramp/highlight; port palette usage.

## 4. Mode 2 — AdTracker (TRK)

- Header strip: `PAT 0xNN` / `ROW 0xNN` / `BPM 125` (values from tracker snapshot; for non-tracker audio show idle or `PAT -- ROW -- BPM --`? Check tui behavior during normal music: tui AdTracker view with non-synth playback likely displays 8-channel VU/scope? Need read `ui.zig` drawVisualizer AdTracker during implementation; plan: header shows tracker metadata if available, else `PAT -- · ROW -- · BPM --`; channels still show VU/levels from analyzer channels averaged/mapped? tui likely channels show live VU from synth only; for regular audio maybe fallback uses L/R/mix? We must inspect source in M1 slice and port logic, not guess. This doc sets layout.)
- Eight channel strips across width (CH1..CH8): each shows channel name/note/instrument/volume (when tracker data; dim placeholders `---` otherwise), live vertical VU/level bar from channel level/peak; peak hold token.
- Below channels: scrolling hex pattern matrix panel (monospace grid via custom drawn monospace-ish text using Lato? Use built-in font Lato for hex; alignment via fixed cell advance or draw per-char positions; Lato digits monospace-ish not strictly; acceptable legible; alternatively small built-in monospace font? Add "Share Tech Mono"? Avoid extra font; for tracker hex grid using ImGui default ProggyClean? ImGui embedded font (ProggyClean) is monospaced and MIT; can use for hex pattern data only, bundled with ImGui. Or draw using Lato but tabular digit positioning; simpler use ImGui default font atlas at proper size for fixed grid; document. Pattern rows: 8 channels each cell `NOTE INST VOL` hex; row highlight current row; data from synth tracker snapshot, which for M1 demos (RAD/synth) can populate pattern; for normal decoded audio, show blank pattern grid with current position marker? Exact tui logic checked in port; no fabricated row data.
- AdTracker II theme should look native; other themes use token colors.

## 5. Mode 3 — CRT Oscilloscope (CRT)

- Black/inset CRT background with subtle grid lines (theme `vis_grid`) and center axes.
- Dual trace: left channel trace and right channel trace across two vertical halves or overlaid with slight vertical offsets? Requirement says "Dual-trace L/R scope + stereo X-Y Lissajous when wide" (from earlier tui survey). Port tui CRT behavior: likely draws L and R waveforms across panel (upper/lower or overlay colors) and X-Y portion when space allows. Define layout wide panel (>= ~2.2:1): left 60% dual waveform traces (L color primary, R secondary), right 40% square X-Y plot centered, axes; narrower: stack waveform top and X-Y bottom if height allows or only dual traces? Our panel 1030×280 wide (~3.7:1): split 65/35: dual-trace overlaid on same grid using two colored polylines (L accent1, R accent2), draw each from `scope_l/r[512]`, line width 2–3 px scaled, down-to-pixel decimation/resample to width with simple connected polyline; add small L/R legend dots/labels. X-Y box: map (L[i],R[i]) to square with aspect preserved, draw polyline + fading trail? Fixed bright trace and dim glow (draw twice wider lower alpha); center crosshair + border; phase correlation numeric/small bar below/above (`PHASE +0.92`) per tui phase meter? Phase meter may be part CRT view in tui; include in X-Y footer readable.
- CRT effects: 1-px scanlines every 3 px at alpha 0.08–0.15, rounded inner shadow border; subtle persistence via rendering last frame buffer? Keeping history is extra; not required; simple line glow sufficient. Must not reduce trace contrast severely. No shader requirement M1; colors from theme.
- Scope silence flat line center; clamp samples [-1,1]. X-Y draw path as line strips with <=512 points, no smoothing artifacts.

## 6. Mode 4 — Waterfall (WFL)

- Spectrogram scrolling down/up: `rows[24]` columns 32 bands rendered as a grid of cells or filled contours with theme spectrum colormap. Reference waterfall likely colored blocks per band with history newest at top (confirm tui; choose documented newest top, newest row at top, older rows fade/dim or color-map by magnitude).
- Cell geometry fills panel below a slim frequency axis; gap between cells maybe 0 or 1 px; color mapping defined in theme token ramp (e.g., 8-step `vis_spectrum[0..7]` interpolated or discrete). Ensure magnitudes low map to background, high to bright accent; color blind safe? Distinct luminance ramp.
- Optional right/bottom frequency markers matching FFT labels; current level bar? tui waterfall maybe just history matrix; port exact layout intent.
- Shift cadence: analyzer decides hop; UI draws fixed snapshot; no duplicate row shift per frame. Idle: empty dark grid with frequency axis, no fake motion.

## 7. Legacy Visualizers (M4, deferred)

Old x-amp docs listed 23+ Win2D visualizers and Milkdrop-3D; `tui-amp` implements only these four. Not in v2 baseline. M4 may port shader/D3D concepts (plasma, tunnel, bars 3D, milkdrop-like feedback) built for D3D12/ImGui rather than Win2D/Vortice. No requirement/acceptance until M4 scoped; list not active. Technical references must be evaluated for console-safe D3D12.

## 8. Rendering Performance and Verification

- Each DrawList only emits visible primitives; 32 bars + peaks + labels trivial; waterfall 768 rects fine; scope 2×511 segments + X-Y 512 segments fine at 60fps. No texture allocations per frame; reuse buffers/arrays. CRT scanlines as few rects batched not thousands of 1px lines? Up to ~90 lines fine; or shader optional.
- Verify modes with generated test signal and live tracks; switching M1 manual: analyzer values update within ~50 ms of audible beat, peaks hold/decay correct, phase +1 for mono, −1 for inverted test file, VU dB reaches expected labeled zone with reference tone, tracker demo rows advance in sync with audible synth, CRT L/R correct channels (left-only tone only left trace moves), waterfall scrolls at hop rate.
- Idle/stopped: no stale animation moving; no NaN/negative bar sizes (clamp). Resize/scaling crisp.
- Unit test analyzer outputs; visual test screenshots in all six themes at 1080p/720p for each mode.
