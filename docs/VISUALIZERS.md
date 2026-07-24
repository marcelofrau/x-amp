# Visualizers — X-Amp

## Overview

X-Amp includes 23+ audio-reactive visualizations with Milkdrop-style post-processing effects. Visualizers are rendered via Win2D (2D) with future support for Vortice (3D).

## Architecture

```
VisualizerRegistry
├── IAudioVisualizer (interface)
├── AudioVisualizerBase (base class)
├── AudioData (frame snapshot)
├── PostProcessPipeline (Milkdrop effects)
└── Visualizers/
    ├── 2D (Win2D Canvas)
    └── 3D (Vortice, future)
```

## IAudioVisualizer Interface

```csharp
public interface IAudioVisualizer : IDisposable
{
    string Name { get; }
    string Description { get; }
    VisualizerCategory Category { get; }

    void ConfigurePipeline(PostProcessPipeline pipeline);
    void Update(AudioData data);
    void Draw(CanvasDrawingSession session);
}
```

## AudioData Model

```csharp
public class AudioData
{
    public float[] BandLevels { get; }     // 26 bands, 0.0–1.0
    public float[] BandPeaks { get; }      // 26 bands, peak hold
    public float[] Magnitudes { get; }     // 1024 FFT magnitudes
    public float[] Waveform { get; }       // 2048 samples
    public bool Beat { get; }              // Beat detected
    public float BassEnergy { get; }       // Low frequency energy
    public float MidEnergy { get; }        // Mid frequency energy
    public float TrebleEnergy { get; }     // High frequency energy
    public TimeSpan Elapsed { get; }       // Time since start
}
```

## Visualizer Categories

### Spectrum Analyzers
| Visualizer | Description |
|------------|-------------|
| RadialSpectrum | Circular spectrum with glow |
| CircularRadialSpectrum | Nested circles |
| SpiralSpectrum | Spiral frequency display |
| AnalogVUMeter | Classic VU meter needles |
| IsometricEqualizer | 3D isometric bars |

### Waveform / Oscilloscope
| Visualizer | Description |
|------------|-------------|
| Waveform | Classic oscilloscope line |
| RetroOscilloscope | CRT-style with phosphor glow |
| Lissajous | XY mode patterns |

### Generative Art
| Visualizer | Description |
|------------|-------------|
| Plasma | Sine wave plasma effect |
| Kaleidoscope | Mirrored symmetry patterns |
| NeonGlare | Neon light trails |
| RipplePulse | Expanding ripples on beat |

### 3D / Pseudo-3D
| Visualizer | Description |
|------------|-------------|
| Starfield | Flying through stars |
| TerrainGenerator | Heightmap terrain |
| VoxelMatrix | 3D voxel grid |
| IsometricEqualizer | Isometric 3D bars |

### Particle Systems
| Visualizer | Description |
|------------|-------------|
| FireParticles | Flame simulation |
| ParticleBurst | Explosions on beat |

### Tunnel / Motion
| Visualizer | Description |
|------------|-------------|
| MirrorTunnel | Infinite mirror tunnel |
| WaveformTunnel | Waveform extruded in 3D |
| OrbitingCircles | Orbital motion |
| FeedbackTrail | Motion blur trails |

### Milkdrop-Inspired
| Visualizer | Description |
|------------|-------------|
| InfernoCore | Fire-like core |
| InfernoCore2 | Enhanced fire core |

## PostProcessPipeline

Milkdrop-style effects applied after visualizer rendering.

### Effects

| Effect | Description | Reactive To |
|--------|-------------|-------------|
| Feedback Trails | Frame blending, zoom, rotation | Beat |
| Bloom | Gaussian blur + screen blend | Bass |
| Vignette | Radial gradient darkening | Bass |
| Chromatic Aberration | R/B channel offset | Treble |
| Scanlines | Horizontal CRT lines | None |
| Film Grain | Random pixel noise | None |

### Configuration

Each visualizer configures the pipeline:

```csharp
public void ConfigurePipeline(PostProcessPipeline pipeline)
{
    pipeline.FeedbackEnabled = true;
    pipeline.FeedbackZoom = 0.98f;
    pipeline.FeedbackRotation = 0.01f;
    pipeline.BloomEnabled = true;
    pipeline.BloomIntensity = 0.5f;
    pipeline.VignetteEnabled = true;
    // ...
}
```

## Rendering Stack

### Win2D (2D)

- `CanvasAnimatedControl` hosts rendering loop
- `CanvasDrawingSession` for primitives (lines, circles, text)
- HLSL shaders for pixel effects

### Vortice (3D, Future)

- `SwapChainPanel` for DirectX rendering
- `Device`, `DeviceContext`, `SwapChain`
- Vertex/pixel shaders for 3D geometry

## Shader Files

Located in `Visualizers/Shaders/`:

| Shader | Purpose |
|--------|---------|
| RadialSpectrum.hlsl | Radial frequency display |
| Waveform.hlsl | Waveform rendering |
| Plasma.hlsl | Plasma effect |
| (future) | 3D shaders for Vortice |

## Performance Targets

| Metric | Target |
|--------|--------|
| 2D FPS | 60fps |
| 3D FPS | 30fps |
| Memory | < 100MB for visualizers |
| GPU | < 50% utilization on Xbox |

## Adding New Visualizers

1. Create class implementing `IAudioVisualizer`
2. Add to `VisualizerRegistry`
3. Set `Name`, `Description`, `Category`
4. Implement `Update()` and `Draw()`
5. Configure pipeline in `ConfigurePipeline()`
6. Add HLSL shader if needed

## Culling / Skip Conditions

- Skip frame if `CanvasDrawingSession` is null
- Skip update if `AudioData` is stale (> 100ms old)
- Skip rendering if app is not in foreground
- Reduce quality if FPS drops below 30
