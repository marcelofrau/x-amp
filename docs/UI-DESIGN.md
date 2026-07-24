# UI Design — X-Amp

## Design Philosophy

X-Amp combines **Winamp's density** with **console UX patterns**. The goal is a compact, information-rich interface readable from 10 feet away on a TV.

## Visual Language

### Color Palette

| Name | Hex | Usage |
|------|-----|-------|
| Background Dark | `#1A1A2E` | Primary background |
| Background Mid | `#16213E` | Secondary panels |
| Background Light | `#0F3460` | Controls, headers |
| Accent Red | `#E94560` | Primary accent, active states |
| Accent Cyan | `#00D2FF` | Secondary accent, links |
| Text Primary | `#EAEAEA` | Main text |
| Text Secondary | `#8892B0` | Labels, hints |
| Text Muted | `#5A6270` | Disabled states |

### Typography

| Font | Weight | Usage |
|------|--------|-------|
| Oxanium | Bold | Headers, track title |
| Oxanium | Regular | Body text, labels |
| Inconsolata | Regular | Code, technical info |

### Spacing

| Element | Size |
|---------|------|
| Page margin | 16px |
| Section gap | 12px |
| Item gap | 8px |
| Touch target | 48px minimum |

## Layout System

### 10-Foot UI Rules

1. **Minimum text size:** 16pt (21px at 1080p)
2. **High contrast:** Light text on dark backgrounds
3. **Large hit targets:** 48px minimum for gamepad focus
4. **Focus indicators:** Visible border/highlight on focused element
5. **No small text:** Avoid labels under 12pt

### Navigation Pattern: Overlay

```
┌─────────────────────────────────────────────┐
│                NOW PLAYING                  │
│  ┌─────────────┐                            │
│  │             │  Track Title               │
│  │  Album Art  │  Artist Name               │
│  │   (large)   │  Album Name                │
│  │             │  ─────────────             │
│  └─────────────┘  ♪ 2:34 / 4:12            │
│                                            │
│  ┌──────────────────────────────────────┐   │
│  │      VISUALIZER (Milkdrop/2D)       │   │
│  └──────────────────────────────────────┘   │
│                                            │
│  ◄◄  ▶ ║  ►►    🔊 ████████░░  72%        │
│  ───────────────────────────────•───────   │
└─────────────────────────────────────────────┘
```

**Navigation Overlay (D-Pad Left):**
```
┌──────────┬──────────────────────────────────┐
│ ▶ NOW    │                                  │
│ 🎵 PLAYLIST│     (content changes here)      │
│ 📁 BROWSER│                                  │
│ 🎛 EQ    │                                  │
│ ⚙ SETTINGS│                                │
└──────────┴──────────────────────────────────┘
```

### Focus Management

- **XYFocus navigation:** Built-in UWP gamepad focus
- **Focus visual:** 2px accent-colored border
- **Initial focus:** First interactive element
- **Focus trap:** Modal dialogs trap focus

## Views

### Now Playing (Main)

```
┌────────────────────────────────────────────────────┐
│  [≡] X-AMP                              [⚙]       │  ← Header (48px)
├────────────────────────────────────────────────────┤
│                                                    │
│   ┌──────────────────┐                             │
│   │                  │  Song Title                 │
│   │    Album Art     │  Artist Name                │
│   │    (300x300)     │  Album Name                 │
│   │                  │  ──────────────             │
│   └──────────────────┘  ♪ 2:34 / 4:12             │
│                                                    │
│   ┌────────────────────────────────────────────┐   │
│   │                                            │   │
│   │           VISUALIZER AREA                  │   │
│   │         (400x200 or full width)            │   │
│   │                                            │   │
│   └────────────────────────────────────────────┘   │
│                                                    │
│  ─────────────────────────●─────────────────────   │  ← Seek bar
│                                                    │
│   ◄◄      ▶ ║      ►►     🔊 ████████░░  72%     │  ← Transport
│                                                    │
│  [LB] Prev  [A] Play  [RB] Next  [RS] Volume     │  ← Hints
└────────────────────────────────────────────────────┘
```

### Playlist

```
┌────────────────────────────────────────────────────┐
│  [←] PLAYLIST                    [ Shuffle ] [ ↻ ] │
├────────────────────────────────────────────────────┤
│  ┌──────────────────────────────────────────────┐  │
│  │ ▶ 1. Song Title - Artist           3:42     │  │
│  │   2. Another Song - Artist          4:15     │  │
│  │   3. Third Song - Artist            2:58     │  │
│  │   4. Fourth Song - Artist           5:01     │  │
│  │   5. Fifth Song - Artist            3:33     │  │
│  │   6. Sixth Song - Artist            4:47     │  │
│  │   7. Seventh Song - Artist          3:21     │  │
│  │   8. Eighth Song - Artist           4:02     │  │
│  │                                              │  │
│  └──────────────────────────────────────────────┘  │
│                                                    │
│  8 tracks · 29:39 total                           │
│                                                    │
│  [A] Play  [Y] Options  [B] Back                  │
└────────────────────────────────────────────────────┘
```

### Equalizer

```
┌────────────────────────────────────────────────────┐
│  [←] EQUALIZER                 [ Preset: Rock ▼ ]  │
├────────────────────────────────────────────────────┤
│                                                    │
│   31   62  125  250  500   1K  2K   4K  8K  16K   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│   ▓    ▓    ▓    ▓    ▓    ▓    ▓    ▓    ▓    ▓   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│   ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃    ┃   │
│  +12  +12  +12  +12  +12  +12  +12  +12  +12  +12  │
│  ─────────────────●─────────────────────────────   │  ← Preamp
│                                                    │
│  [A] Select Band  [RS] Adjust  [Y] Save Preset    │
└────────────────────────────────────────────────────┘
```

### Browser

```
┌────────────────────────────────────────────────────┐
│  [←] BROWSER                     Music/Rock/       │
├────────────────────────────────────────────────────┤
│  📁 Album1/                                        │
│  📁 Album2/                                        │
│  📁 Album3/                                        │
│  🎵 Song1.mp3                   3:42              │
│  🎵 Song2.flac                  4:15              │
│  🎵 Song3.mp3                   2:58              │
│  📁 Folder/                                        │
│  🎵 Song4.wav                   5:01              │
│                                                    │
│  4 folders · 4 files                              │
│                                                    │
│  [A] Enter/Play  [Y] Options  [B] Back            │
└────────────────────────────────────────────────────┘
```

## Themes

### AmpDark (Default)

Dark background, red accent, high contrast. Inspired by Winamp 2.x.

### AmpNeon (Future)

Neon colors on dark background. Synthwave/retrowave aesthetic.

## Animations

| Element | Animation | Duration |
|---------|-----------|----------|
| Navigation overlay | Slide in from left | 200ms |
| Track change | Crossfade album art | 300ms |
| Visualizer | Smooth transitions | 60fps |
| Focus indicator | Pulse glow | 100ms |
| Progress bar | Smooth fill | Real-time |

## Accessibility

- **High contrast:** All text meets WCAG AA (4.5:1 ratio)
- **Focus indicators:** Visible on all interactive elements
- **Screen reader:** Basic support via AutomationProperties
- **Color-blind:** No color-only information conveyance
