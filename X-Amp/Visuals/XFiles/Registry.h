// Written by scripts/port-xfiles-visualizers.py.
#pragma once

#include "../AudioVisualizer.h"

#include <string_view>

namespace XAmp::Visuals
{
std::unique_ptr<IAudioVisualizer> MakeAnalogVUMeter();
std::unique_ptr<IAudioVisualizer> MakeBokehDusk();
std::unique_ptr<IAudioVisualizer> MakeComanche();
std::unique_ptr<IAudioVisualizer> MakeFireParticles();
std::unique_ptr<IAudioVisualizer> MakeFireflyBokeh();
std::unique_ptr<IAudioVisualizer> MakeFloatingVoxelIsland();
std::unique_ptr<IAudioVisualizer> MakeGeiss();
std::unique_ptr<IAudioVisualizer> MakeInfernoCore();
std::unique_ptr<IAudioVisualizer> MakeInvertedBars();
std::unique_ptr<IAudioVisualizer> MakeIsometricEqualizer();
std::unique_ptr<IAudioVisualizer> MakeKaleidoscope();
std::unique_ptr<IAudioVisualizer> MakeLightTrails();
std::unique_ptr<IAudioVisualizer> MakeMirrorTunnel();
std::unique_ptr<IAudioVisualizer> MakeNeonGlare();
std::unique_ptr<IAudioVisualizer> MakeNeonHarbor();
std::unique_ptr<IAudioVisualizer> MakePlasma();
std::unique_ptr<IAudioVisualizer> MakeRadialSpectrum();
std::unique_ptr<IAudioVisualizer> MakeRealTunnel();
std::unique_ptr<IAudioVisualizer> MakeStarfield();
std::unique_ptr<IAudioVisualizer> MakeTerrainGenerator();
std::unique_ptr<IAudioVisualizer> MakeThreeDOClassic();
std::unique_ptr<IAudioVisualizer> MakeWaveform();
std::unique_ptr<IAudioVisualizer> MakeWaveformTunnel();

// The X-Files visualizer of this class name without its ending (`NeonHarbor`), or null.
std::unique_ptr<IAudioVisualizer> MakeXFilesVisualizer(std::string_view name);
}
