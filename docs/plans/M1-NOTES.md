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
| — | — | — |

## Platform Spikes (M1-01 / T-01..T-04)
- Pending.

## Verification Evidence
- Pending.

## Open Issues / Deviations
- Pending.
