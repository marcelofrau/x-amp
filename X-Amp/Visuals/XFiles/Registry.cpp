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
    if (name == "CircularRadialSpectrum")
        return MakeCircularRadialSpectrum();
    if (name == "ClassicVUMeter")
        return MakeClassicVUMeter();
    if (name == "Comanche")
        return MakeComanche();
    if (name == "CrystalCave")
        return MakeCrystalCave();
    if (name == "FeedbackTrail")
        return MakeFeedbackTrail();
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
    if (name == "Lissajous")
        return MakeLissajous();
    if (name == "LowPolyMountains")
        return MakeLowPolyMountains();
    if (name == "MirrorTunnel")
        return MakeMirrorTunnel();
    if (name == "NeonGlare")
        return MakeNeonGlare();
    if (name == "NeonHarbor")
        return MakeNeonHarbor();
    if (name == "NightCity")
        return MakeNightCity();
    if (name == "OrbitingCircles")
        return MakeOrbitingCircles();
    if (name == "ParticleBurst")
        return MakeParticleBurst();
    if (name == "Plasma")
        return MakePlasma();
    if (name == "RadialSpectrum")
        return MakeRadialSpectrum();
    if (name == "RealTunnel")
        return MakeRealTunnel();
    if (name == "RetroOscilloscope")
        return MakeRetroOscilloscope();
    if (name == "RipplePulse")
        return MakeRipplePulse();
    if (name == "SpiralSpectrum")
        return MakeSpiralSpectrum();
    if (name == "Starfield")
        return MakeStarfield();
    if (name == "SynthwaveVuMeter")
        return MakeSynthwaveVuMeter();
    if (name == "TerrainGenerator")
        return MakeTerrainGenerator();
    if (name == "ThreeDO")
        return MakeThreeDO();
    if (name == "ThreeDOClassic")
        return MakeThreeDOClassic();
    if (name == "ThreeDWave")
        return MakeThreeDWave();
    if (name == "VoxelCanyon")
        return MakeVoxelCanyon();
    if (name == "VoxelMatrix")
        return MakeVoxelMatrix();
    if (name == "Waveform")
        return MakeWaveform();
    if (name == "WaveformTunnel")
        return MakeWaveformTunnel();
    if (name == "Xbox360Boot")
        return MakeXbox360Boot();
    return nullptr;
}
}
