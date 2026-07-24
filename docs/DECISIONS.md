# Architecture Decision Records — X-Amp

## ADR-001: UWP, not WinUI 3 or WinAppSDK

**Status:** Accepted

**Context:**
X-Amp needs to run on Xbox Series S/X in Developer Mode. Xbox dev mode requires UWP apps deployed via Device Portal.

**Decision:**
Use UWP (Universal Windows Platform) with C# and XAML.

**Consequences:**
- ✅ Xbox dev mode deployment works
- ✅ Mature ecosystem, well-documented
- ✅ Native gamepad focus support
- ❌ Legacy platform, no new features from Microsoft
- ❌ Some modern .NET features unavailable

---

## ADR-002: XAML with custom styles, not Win2D/D2D for UI

**Status:** Accepted

**Context:**
The UI needs to work with gamepad focus navigation on TV (10-foot UI).

**Decision:**
Use XAML for all UI with custom ControlTemplate/Style. Use Win2D only for visualizer rendering.

**Consequences:**
- ✅ Native XYFocus navigation works
- ✅ Accessible, screen reader support
- ✅ Easy to theme and restyle
- ❌ Not pixel-perfect rendering for UI
- ❌ Limited animation capabilities vs raw DirectX

---

## ADR-003: Win2D for 2D visualizers

**Status:** Accepted

**Context:**
Audio visualizers need high-performance 2D rendering with shader support.

**Decision:**
Use Win2D (`CanvasAnimatedControl`) for all 2D visualizer rendering.

**Consequences:**
- ✅ Mature, battle-tested (used in x-files)
- ✅ HLSL shader support
- ✅ Good performance on Xbox
- ❌ Additional dependency
- ❌ 2D only; need separate solution for 3D

---

## ADR-004: Vortice for future 3D visualizers

**Status:** Accepted

**Context:**
3D visualizers (Milkdrop-style) need DirectX access. SharpDX is deprecated.

**Decision:**
Include Vortice.Direct3D11 as a dependency for future 3D visualizer support.

**Consequences:**
- ✅ Modern, maintained DirectX wrapper
- ✅ .NET Standard 2.0 compatible
- ✅ Can interop with Win2D
- ❌ Adds dependency size
- ❌ UWP compatibility not fully validated yet

---

## ADR-005: Pluggable playback architecture

**Status:** Accepted

**Context:**
Different media sources (local, FFmpeg, DLNA) need different playback backends.

**Decision:**
Define `IPlaybackEngine` interface. Implement multiple engines. `PlaybackManager` orchestrates.

**Consequences:**
- ✅ Easy to add new playback sources
- ✅ Can swap implementations without changing UI
- ✅ Testable (mock engine)
- ❌ Extra abstraction layer
- ❌ Need to keep interfaces stable

---

## ADR-006: Overlay UI for TV

**Status:** Accepted

**Context:**
Winamp's compact windowed UI doesn't work on TV. Need dense information but readable at 10 feet.

**Decision:**
Use overlay UI: main view is Now Playing, navigation is slide-in panel from left.

**Consequences:**
- ✅ Maintains compact feel
- ✅ More screen real estate for visualizers
- ✅ Familiar console UX pattern
- ❌ Different from Winamp's windowed metaphor
- ❌ More complex navigation state

---

## ADR-007: SQLite for playlists and metadata

**Status:** Accepted

**Context:**
Playlists and metadata cache need persistent storage that's fast and queryable.

**Decision:**
Use SQLite via sqlite-net-pcl.

**Consequences:**
- ✅ Fast, reliable, well-tested
- ✅ LINQ query support
- ✅ Used successfully in x-files
- ❌ Additional dependency
- ❌ Requires schema migrations

---

## ADR-008: Serilog for logging

**Status:** Accepted

**Context:**
Need structured logging for debugging and diagnostics.

**Decision:**
Use Serilog with File and Debug sinks.

**Consequences:**
- ✅ Structured logging
- ✅ Easy to configure
- ✅ Used in x-files
- ❌ Additional dependency

---

## ADR-009: Gamepad polling, not events

**Status:** Accepted

**Context:**
Gamepad input needs edge detection, repeat logic, and analog stick processing.

**Decision:**
Poll `Gamepad.GetCurrentReading()` at 30fps via DispatcherTimer. Process edge detection in software.

**Consequences:**
- ✅ Consistent input timing
- ✅ Full control over edge detection and repeat
- ✅ Works for all button combinations
- ❌ Uses UI thread time (33ms intervals)
- ❌ More code than event-based approach

---

## ADR-010: GPL-3.0 license

**Status:** Accepted

**Context:**
Project uses open source components (Win2D, Vortice, Serilog) with permissive licenses.

**Decision:**
Use GPL-3.0 license.

**Consequences:**
- ✅ Compatible with all dependencies
- ✅ Open source, community can contribute
- ✅ Same as x-files
- ❌ Cannot be used in proprietary projects
- ❌ Some users may avoid GPL projects

---

## ADR-011: Copy code from x-files, not shared library

**Status:** Accepted

**Context:**
x-files has reusable code (gamepad input, visualizers, audio analysis). X-Amp needs similar code.

**Decision:**
Copy relevant code from x-files into X-Amp. Do not create a shared library.

**Consequences:**
- ✅ Simpler project structure
- ✅ Each project can evolve independently
- ✅ No dependency management between projects
- ❌ Code duplication
- ❌ Bug fixes need to be applied to both projects
