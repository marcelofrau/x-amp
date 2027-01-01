// Written by scripts/port-xfiles-visualizers.py.
#include "Registry.h"

namespace XAmp::Visuals
{
std::unique_ptr<IAudioVisualizer> MakeXFilesVisualizer(std::string_view name)
{
    if (name == "AnalogVUMeter")
        return MakeAnalogVUMeter();
    if (name == "BokehDusk")
        return MakeBokehDusk();
    if (name == "Comanche")
        return MakeComanche();
    if (name == "FireParticles")
        return MakeFireParticles();
    if (name == "FireflyBokeh")
        return MakeFireflyBokeh();
    if (name == "FloatingVoxelIsland")
        return MakeFloatingVoxelIsland();
    if (name == "Geiss")
        return MakeGeiss();
    if (name == "InfernoCore")
        return MakeInfernoCore();
    if (name == "InvertedBars")
        return MakeInvertedBars();
    if (name == "IsometricEqualizer")
        return MakeIsometricEqualizer();
    if (name == "Kaleidoscope")
        return MakeKaleidoscope();
    if (name == "LightTrails")
        return MakeLightTrails();
    if (name == "MirrorTunnel")
        return MakeMirrorTunnel();
    if (name == "NeonGlare")
        return MakeNeonGlare();
    if (name == "NeonHarbor")
        return MakeNeonHarbor();
    if (name == "Plasma")
        return MakePlasma();
    if (name == "RadialSpectrum")
        return MakeRadialSpectrum();
    if (name == "RealTunnel")
        return MakeRealTunnel();
    if (name == "Starfield")
        return MakeStarfield();
    if (name == "TerrainGenerator")
        return MakeTerrainGenerator();
    if (name == "ThreeDOClassic")
        return MakeThreeDOClassic();
    if (name == "Waveform")
        return MakeWaveform();
    if (name == "WaveformTunnel")
        return MakeWaveformTunnel();
    return nullptr;
}
}
