# UI and Visual Design — X-Amp

**Status:** design plan for native ImGui renderer over D3D12, UWP. The reference look is `tui-amp`'s terminal Winamp/AdTracker harness translated to scalable 10-foot vector UI. No terminal grid, no Nerd Font requirement. Theme names/colors, labels, hierarchy, and density intent come from `tui-amp` source (`themes.zig`, `ui.zig`); exact palettes are ported as theme data and verified side-by-side with tui screenshots during implementation.

## 1. Design Language

- **Winamp rack meets 90s tracker console:** dark gunmetal/charcoal chassis, inset LCD panels, beveled sliders/buttons, metallic horizontal title-bar striping (rendered as vector lines, not box-drawing glyphs), amber/green/cyan LCD phosphor themes, crisp pixel-inspired separators.
- **Immediate-mode layout with keyboard-level clarity:** every widget is visually distinct as focusable, selected, disabled, active-playing. Use consistent focus ring regardless of theme (theme focus accent bar/outline; >=4 px thick, high contrast).
- **10-foot typography:** bundled Lato Medium/Bold (SIL OFL) for UI; 7-segment-style big digits for main LCD time drawn with custom vector/canvas paths, not ASCII art; monospace-style pixel digits also custom drawn path so no font dependency. Fixed virtual reference 1920×1080, scaled uniformly with safe insets (5% horizontal, 4% vertical? Define: 3.5% margin ~64px at 1080p for TV safe area) and centered rack.
- All product strings in English (parity with tui), documented in source table. No emoji/icon font dependency: draw glyphs/button hints with vector primitives or simple labels.

### UWP package artwork

The package artwork is derived from the [emblem](assets/Gemini_Generated_Image_e8eae94eca5f66fc.png), [waveform background](assets/Gemini_Generated_Image_f9ad1217db567004.jpeg) and [transparent wordmark composition](assets/Gemini_Generated_Image_f9ad1217db567004.png). Small shell icons use the emblem alone on transparency. Square tiles layer the emblem on the waveform; the wide tile combines the wordmark artwork with the waveform. The splash uses only the wordmark artwork on a transparent PNG canvas. UWP supplies the surrounding `#101820` color separately, matching the app's first frame.

The manifest refers to the base images under `X-Amp/Assets`; the package also includes 200% assets and unplated shell icons at 16, 24, 32, 48 and 256 px. The splash is 620×300 at 100% and 1240×600 at 200%.

## 2. Virtual Layout and Scaling

- Reference canvas 1920×1080 logical units. Scale `S = min(W/1920, H/1080)`; offset center `(W - 1920*S)/2, (H - 1080*S)/2`; minimum supported resolution 1280×720 (scale 0.667). At 720p scaled body text minimum legible? Reference body 24 px → 16 px at 720p, 10-foot held at 720p rare; minimum supported 1280×720 as spec; primary labels reference 32 px→21px. 1080p primary time at 96–112 px units; track title 40–44; labels 24–28; hints 22–24. Test exact readable sizes on TV.
- 4K (2160p): same layout scaled 2×; fonts rendered at actual pixel size (not upscaled texture?) ImGui font atlas rebuild at 2× or draw at virtual glyph atlas with bilinear scaling ensuring sharp; custom vector digits crisp at any scale. Plan: rasterize Lato atlas at `fontScale = S * DPI?` UWP logical vs physical handle; rebuild on resize. Use window raw physical pixels? CoreWindow bounds logical DIPs; D3D12 swap chain is physical pixels. Compute S with actual backbuffer pixels relative to 1920×1080.
- Safe area: outer padding 40 units scaled; interactive content inside TV-safe rectangle; nothing important within 2% edge.

Vertical rack structure at 1080p reference (within 40 px margins, full width 1840, height ~1000):

```text
┌─────────────────────────────────────────────────────────────────────┐
│ TITLE BAR: ▓ stripes  [X-AMP / DECK]                [theme name]   │ 56
├─────────────────────────────────────────────────────────────────────┤
│  DECK (always, ~320–360 tall depending panels/vis layout)           │
│  ┌────────────┐  ┌──────────────────────────────────────────────┐  │
│  │ VISUALIZER │  │ LCD TIME  [playing glyph]  marquee title      │  │
│  │ (FFT/TRK/  │  │ TECH CHIPS: codec · rate · bitrate · ch · src │  │
│  │ CRT/WFL)   │  │ [VIS chips] [EQ preset] [SUB] [shuffle/repeat]│  │
│  └────────────┘  │ SEEK BAR  elapsed ──────── remaining/elapsed   │  │
│                  │ VOL slider      BAL slider    [mute]          │  │
│                  │ TRANSPORT: |<  >/||  ||(stop)  >>|             │  │
│                  └──────────────────────────────────────────────┘  │
├─────────────────────────────────────────────────────────────────────┤
│  PANELS ROW (visible panels side by side when width allows):       │
│   ┌ GRAPHIC EQUALIZER (show_eq) ─┐ ┌ PLAYTRACKS (show_pl) ─────────┐ │
│   │ ON [preset name]  curve      │ │ 1. Artist - Title    3:42      │ │
│   │ PREAMP + 10 vertical faders  │ │ > 2. ... selected highlight   │ │
│   └──────────────────────────────┘ └───────────────────────────────┘ │
├─────────────────────────────────────────────────────────────────────┤
│  HINTS BAR: D-pad Select · A Play · B Back · X Browser · Y Actions │ 40
└─────────────────────────────────────────────────────────────────────┘
```

Panel layout responsive:
- Both panels visible (default) and width reference 1840: EQ ~56% width left, Playlist ~44% right. At aspect ratios narrower than 16:9 (not expected on Xbox/PC but window resize), stack EQ above playlist only if minimum heights fit; else compact playlist rows? Enforce minimum 720p 16:9: panels each min 320 px height at 720p logical scaled ~213px; faders remain usable. 1280×720 actual = same 16:9; scales uniformly to 0.667 so internal virtual layout identical; no need reflow except non-16:9 aspect ratios. For wider/taller arbitrary, S uniform and extra bars background; layout fixed virtual 1920×1080 with no clipping; at 4:3 with S=min gives black/bars around (letterbox) acceptable, avoids broken layout. Requirement responsive scaling met via uniform scale + letterbox at odd aspect ratios.
- Only EQ visible: EQ expands full row width? Keep two-panel grid where solo panel uses ~70% width centered or full width; visually deliberate, no dead hole. Define: solo panel max width 1400 centered; or stretch? Stretch full max width 1840 for consistent. Prefer full content width for solo panel.
- Both hidden: Deck grows with a larger central visualizer? Visualizer stays in deck; bottom area shows ambient themed texture/hero logo? Keep deck vertical center with bottom area filled by subtle chassis grip texture and a large "No panels — Y Actions to show EQ/Playlist" hint text subdued. Deck + visualizer can expand to use space: make visualizer larger; simpler fixed rack top + empty dark area with decorative vent grille and center hint. No fake controls. Document.
- Visualizer always present on deck left (or top if narrow? Fixed left ~420×300 reference when both panels? tui layout visualizer always right? In our deck define preview 480×280 left, info right; active Visualizer focus region gives this panel an accent border and enables mode cycling; full-screen visualizer is not stated in tui so not added). Actually reference: visualizer is main centerpiece; making it only 480×280 might undersell. Alternative layout: Deck top has LCD horizontal full width, then below split: visualizer ~55% width × 300px and controls ~45%; bottom panels. That yields more visualizer room. Let's define:
  - Title bar 48
  - Top LCD strip full width (~210): left time 32% / big digits "1:23" 112 px, right: marquee title 40px, tech chips 24, vis mode/EQ/sub chips, seek below.
  - Mid deck row (~280): left visualizer panel 56% width (~1030×270) with border; right controls (volume/balance vertical/horizontal sliders, transport buttons, mute, shuffle/repeat badges, track index) 44%.
  - Panels row (~400): EQ left / playlist right.
  - Hint bar 44.
  Sum 48+210+280+400+44=982 + gaps/padding ~1000 fits 1080 with 40 margins. At 720 equivalent scaled. This highlights visualizer and LCD. On EQ focus, focus ring on EQ; visualizer ring when focus there. In panels row heights shrink if one hidden; remaining fills.
Good.

## 3. Regions & Component Anatomy

### Title bar
Themed bar with horizontal grip stripes (vector 2 px lines) left/right; center-left primary pill/title "X-AMP"; right pill shows active theme name + version? Version in About/Prefs; theme chip only. Focus state not shown here; title stays.

### Deck LCD strip
- **Big time:** elapsed `M:SS` (or `H:MM:SS` for ≥1h); `show_remaining` displays `-M:SS` based on duration; unknown duration `--:--`; stopped shows elapsed 0:00 or last? Use current snapshot position; blinking play glyph not flashing excessively (steady icon + subtle pulse allowed? accessibility: no rapid blink; static state icon).
- **Track title:** `Artist - Title` or filename; scrolling marquee at `marquee_speed` px/frame equivalent mapped from tui speed (speed 0 = static, ellipsis truncation); when not focused or scroll 0 fits, ellipsis.
- **Tech chips:** row of small themed pills: category badge (e.g., FLAC), codec (ffmpeg codec name), sample rate kHz, bitrate kbps (or VBR/unknown), channels (stereo), source/backend badge (`FFMPEG` / `SYNTH` / `MIDI`), playing state text (PLAYING / PAUSED / STOPPED / BUFFERING / ERROR) so status explicit. Do not overcrowd: wrap or prioritize; at 1080 all fit with short strings; hide less critical bitrate if width constrained (predetermined priority list).
- **Status badges:** `EQ` (enabled/preset short or BYPASS), `VIS` mode short, `SHUF`, `REP ALL/ONE`, `SUB x/y` if multisub, EQ panel toggles not shown as badges.
- **Seek bar:** horizontal with focus/scrub not directly editable except D-pad seek and LT/RT; clicking on PC sets seek; shows elapsed left/remaining right? Time already big left; seek bar row shows elapsed small start and duration right. Draggable with mouse.

### Visualizer panel
Rectangular inset LCD with theme vis palette; border emphasizes when Visualizer focused. Mode tabs as chips over/under panel: FFT · TRK · CRT · WFL with active indicator; A/Left/Right cycles and chips highlight. Draw per [VISUALIZERS.md](VISUALIZERS.md). When focused, bright accent frame; unfocused subdued.

### Transport and mix (right of visualizer)
- Transport row: previous (|◀), play/pause (▶/⏸ combined or separate? tui cockpit has Play/Pause combined hotkey but UI shows? Provide 5 clear buttons: Prev, Play/Pause, Stop, Next, plus Stop separate as F-04; A/space toggles play-pause, B not stop so Stop button is mouse/hint? Controller stop availability: tui keyboard? README no stop key shown; still feature F-04? tui has Stop action maybe not mapped. Need controller access for Stop: add `L3 hold?` conflict mute; Y deck action "Stop"? Add to Deck Actions menu: Stop Playback. Also keyboard `S`? document. Show Stop button clickable and Deck Actions row Stop; controller direct can be LB+? no chord. Better map `View`? no. Keep Y Deck Actions → Stop Playback direct controller path. In transport row Buttons Prev/PlayPause/Stop/Next drawn; A/left click primary toggles play/pause. Focus there not required because A directly toggles; mouse users click others. Prev/Next LB/RB. Stop via Deck Actions or click. Hints floor mentions "Y Actions".)
- Volume slider horizontal 0–100 with numeric, balance slider −100..+100; mute button state; L3 toggles. Focus highlight on Deck frame covers controls; RS changes volume/balance with transient inline callout showing current value (e.g., "VOL 78" HUD toast) so user sees RS effect without focus moving.
- Shuffle / Repeat badges clickable on PC; controller X on Playlist / Deck Actions; visual state active/inactive. Repeat label OFF/ALL/ONE.

### Equalizer panel
Header: `GRAPHIC EQUALIZER` title, `[ON]`/`[BYPASS]` pill, current preset name/dropdown-like (A cycles), small instructions when focused. Curve chart in header/background area: horizontal freq positions 10 bands, dB grid −12..+12, curve from evaluateCurveDb + preamp? Show summed response; port tui chart fidelity intent. Faders: vertical sliders each with freq label (60,170,310,600,1K,3K,6K,12K,14K,16K) and current dB value; preamp fader separated left. Selected column highlighted (strong outline/caret), value readout prominent; editing with Up/Down. Disabled/bypass dims active coloring but still adjustable? Bypassing shouldn't prevent editing values; dim badge only; allow adjusting while bypass to prep. At 720 scaled still readable.
- Curve and faders use theme EQ palette token.
### Playlist panel
Header `PLAYLIST` + count + shuffle/repeat state. Rows virtualized (only draw visible rows; ImGui list clip): number, demo/style badge or format badge maybe, `Artist - Title` (or filename), duration right `M:SS`. Active playing row marker `▶` and accent; selected row focus highlight distinct from playing; if both active+selected both indicated (playing marker plus focus outline). Empty state: centered "Playlist empty — X Browse files or Y Actions for demos". Scrollbar indicator on right. Selecting with D-pad updates visible scroll. Mouse wheel scroll; click selects/play? click select, double-click or A/Enter plays; click current row selects; consistent PC: single click selects, double-click plays; contextual buttons via keyboard.

### Hints bar
Context hints from focused region/modal using button names text: e.g., Deck: `D-pad Seek · A Play/Pause · X Browse · Y Actions · LB/RB Track · View Panels` (fit one line 24px; shorten tokens; maybe two-line if needed at 1080, no overflow clipping). When modal open, shows modal-specific. Toasts appear above hints bar right/center, stack max 3, 3–5 s fade, error linger 6 s, no overlap with hints (fixed toast zone above bar), theme colors with icon bracket `!` not emoji.

## 4. Themes (Token System)

Port six tui themes verbatim in palette/spirit; define C++ `Theme` struct token roles, no raw color literals in draw code. Exact color values, font weights, border/bevel alphas ported from `tui-amp/src/themes.zig`; table below records identity, not substitutes.

| idx | Name | Character / expected uses | Palette source |
|---|---|---|---|
| 0 | Gunmetal Preview | Brushed dark steel, silver text, cyan/teal accents | Port exact tui tokens |
| 1 | Winamp Classic 2.9x | Charcoal/graphite classic winamp, green/amber LCD, beveled silver controls | Port exact |
| 2 | AdTracker II | Tracker navy/blue-grey, cyan/amber high-contrast pattern colors | Port exact |
| 3 | RAD Amber CRT | Black/brown CRT, amber phosphor, dim amber grid | Port exact |
| 4 | Neon Synthwave Rack | Deep purple/navy, magenta/cyan neon, sunset gradient accent | Port exact |
| 5 | P31 Phosphor Scope | Near-black CRT green phosphor, green scope traces, subdued grid | Port exact |

Required semantic tokens (all themes must define every one):
`bg_app`, `bg_chassis`, `bg_panel`, `bg_panel_alt`, `bg_lcd`, `grid/subtle lines`, `text_primary`, `text_secondary`, `text_disabled`, `text_lcd`, `accent_primary`, `accent_secondary`, `bevel_hi/lo`, `border`, `focus`, `selection_bg`, `playing`, `error`, `warning`, `success`, `toast_bg`, `slider_track`, `slider_fill`, `button_bg/active`, `vis_spectrum[band gradient or ramp]`, `vis_peak`, `vis_scope_l`, `vis_scope_r`, `vis_grid`, `vis_tracker_row/vu`, `eq_curve`, `eq_fader_fill`, `title_bar`, `title_stripe`, `pill_bg/fg`, `scrollbar`.

Contrast gate: check token pair primary text/bg and focus/bg >=4.5:1 body and >=3:1 large; adjust only where tui-sourced palette fails TV contrast; record any accessibility contrast adjustment in theme table notes (prefer preserving hue, lighten/darken value). Automated unit test asserts theme palette pairs meet declared thresholds.

## 5. Overlays and States

- **Modals:** centered panel (Browser 80% width × 78% height; Preferences ~1000×760; Help ~1100×780 scrollable; About ~720×520; Welcome ~820×560; Deck Actions ~520×600 depending rows; Playlist/Browser actions similar). Dimmed backdrop (alpha ~0.55); modal has theme border and title bar pill; focus trap. Draw above HUD/hints; toast still visible? Errors during scan should show within modal status/footer or top above modal; toasts reserve top-right above modal dim level.
- **Toasts:** non-blocking; bounded 3 visible, queue; error style distinct icon/label `ERROR`; status info; no emoji.
- **Empty/loading:** before playlist loaded show "Loading library…" only while blocking initial restore (<ms typically); probing track shows LCD title "Reading <filename>…" and seek disabled with `--:--`; never show playing state before audio starts. Empty playlist deck shows "No track loaded" and transport disabled look (A triggers hint), visualizer idle/ambient baseline (no fake random until? draw zero/flat grid; waterfall empty rows).
- **Controller hint:** top status "Controller disconnected — reconnect or use keyboard/mouse" persistent until pad returns, not blocking modal.
- **Mouse cursor:** visible on PC when mouse moves; auto-hide after 2 s idle and immediately on controller input; controller focus always drawn even if cursor visible.
- **Onboarding/Help/About** content described GAMEPAD and below.

### Preferences screen detail
Two-column? At 1080 modal 1100×760: single vertical list ~14 rows fits with scroll; rows height 52 units reference? 15*44=660 + header/footer 90=750 tight; make 1080×800 or 16 visible rows with scrolling; use scroll. Each row: label left, value control right (cycle arrows `‹ value ›` drawn, toggles `ON/OFF`, numeric `value` with −/+), selected row highlight; actions at bottom as rows or footer hints: X Save, Y Reset, A Change, B Close, About/Help buttons rows. Config path + version at bottom in secondary text (may wrap). All settings listed [GAMEPAD.md §3.7]. Theme changes live preview behind modal (immediate).

### About screen
Full screen, opened from **Menu > About X-Amp** (`X-Amp/UI/PlayerUi.About.cpp`). It keeps the social preview's colours under every theme: swaying backdrop, pulsing emblem, live spectrum, and spiked balls that reach out with the music. Version and author are under the wordmark; the credits roll on the right (D-pad scrolls, A plays or pauses, B goes back).

The same scene without the text is the **Emblem** visualizer (`X-Amp/UI/EmblemScene.cpp`). The pictures in `X-Amp/Assets/about` are made from `docs/assets` by `python scripts/make-about-art.py`, and are in GPU memory only while one of the two is shown.

### Help content
Sections: Global, Deck, Visualizer, EQ, Playlist, Browser, Preferences, Actions, Prompts; controller glyph names; files/menu path; no keyboard dependence; B close. May scroll with D-pad/RS. No giant tutorial walls needed.

## 6. Rendering Plan and Performance

- ImGui 1.9x pinned (vendor source, MIT) with D3D12 backend; integrate into UWP swap chain created via DXGI factory (`IDXGIFactory2::CreateSwapChainForComposition` or hwnd? In UWP CoreWindow use `CreateSwapChainForComposition` + `IDXGISwapChain1` with `DirectX` sample pattern / `CoreWindow` content? UWP D3D12 swap chain typically `CreateSwapChainForComposition` and `SetContent`? Actually UWP swap chain for CoreWindow supports `CreateSwapChainForCoreWindow` with `IUnknown* coreWindow`; DirectXTK UWP samples use `CreateSwapChainForCoreWindow`. Use CoreWindow path for D3D12; fallback composition not needed. This is platform M0 task referencing working UWP-ImGui-Frontend sample; record proven pattern there.)
- Own 2D drawing for custom pieces (big seven-segment digits, faders, curves, waveform, title grip stripes, button glyph icons) using ImDrawList primitives + filled polygons; no textures except font atlas and optional generated glow if needed. Avoid bitmap assets besides logo optional. D3D12 clear background and present with vsync (allow tearing? Xbox UWP vsync; fps cap 30/120 via pacing if display matches; if display lower actual capped by vsync). ImGui DrawData rendered through DX12 backend; triple buffering with backbuffer count 2 for UWP? Follow sample; test resize/suspend.
- Frame CPU budget: visible playlist virtualized, no string allocation per frame where avoidable (cache formatted title/time, update on change); ImGui dynamic strings still alloc but steady-state low; avoid per-frame logging/file I/O. FPS meter debug only, not release UI. Pause rendering when app suspended/occluded if supported via CoreWindow visibility events; avoid core issue.
- Text rendering sizes: build ImGui font atlas with Lato Medium/Bold at needed sizes (e.g., 24/28/36/44 px logical scaled, rebuild at resize or use single large baked size scaled? For crisp TV text prefer bake at reference sizes × effective scale, rebuild on resolution change; vector digits bypass). Check ImGui font atlas limits; include custom glyph ranges? Labels English plus a few symbols/latin accents from filenames (Lato covers Latin). Filenames in other scripts (CJK/Cyrillic) not supported by Lato → fallback glyph boxes; document limitation or include Windows system font? UWP can load bundled font only easily; M2 maybe add Noto Sans fallback? Not required by tui? tui uses terminal font with broad coverage. Track titles may be non-Latin; should plan fallback merged font Noto Sans Regular (OFL) to cover common Cyrillic/Greek? CJK huge. For v2 English UI; filenames with unsupported glyphs show replacement; note limitation/acceptance. Better include a modest Noto Sans (Latin Extended/Cyrillic/Greek, ~500KB) merged? Adds asset; optional M2. Document as limitation with fallback box; user did not demand localization. `Lato` may cover Latin Extended. Fine.
- Resize/DPI: handle `SizeChanged`, rebuild swap chain buffers/font atlas; treat CoreWindow logical size vs physical pixel; test 720/1080/4K; use safe margin and letterboxing as above.

## 7. Visual QA Checklist (user acceptance)

1. Screenshot every screen/modal at 1080p with all six themes: no clipped text, no overlapping hints, active focus visible.
2. 720p/1440p/4K smoke: proportional scaling; focus targets stay inside safe area.
3. Empty playlist, stopped, paused, buffering, error, muted, bypassed EQ, repeat off/one/all, shuffle active states visually distinct.
4. During actual playback: time updates, seek bar moves, marquee scrolls at configured speeds (0 and 24 bounds), analyzer animates, text values match config.
5. Contrast check automated token test + eyeball TV.
6. Browser 10k-entry dir scroll smooth; Preferences all rows reachable; modal focus trap no background toggle.
7. No visual debug/FPS overlay in Release.
