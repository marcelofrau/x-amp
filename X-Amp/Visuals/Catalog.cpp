#include "Pulsr/PulsrStage.h"
#include "Visual.h"
#include "XFiles/Registry.h"
#include "XFilesStage.h"

namespace XAmp::Visuals
{
namespace
{
// The player's ids for the X-Files visualizers, and the class each was there.
constexpr std::pair<std::string_view, std::string_view> kXFiles[] = {
    { "radial-spectrum", "RadialSpectrum" },
    { "inverted-bars", "InvertedBars" },
    { "isometric-eq", "IsometricEqualizer" },
    { "waveform", "Waveform" },
    { "waveform-tunnel", "WaveformTunnel" },
    { "analog-vu", "AnalogVUMeter" },
    { "geiss-fluid", "Geiss" },
    { "plasma", "Plasma" },
    { "kaleidoscope", "Kaleidoscope" },
    { "neon-harbor", "NeonHarbor" },
    { "fire-particles", "FireParticles" },
    { "inferno-core", "InfernoCore" },
    { "neon-glare", "NeonGlare" },
    { "bokeh-dusk", "BokehDusk" },
    { "firefly-bokeh", "FireflyBokeh" },
    { "light-trails", "LightTrails" },
    { "threedo-classic", "ThreeDOClassic" },
    { "comanche", "Comanche" },
    { "terrain-generator", "TerrainGenerator" },
    { "floating-voxel-island", "FloatingVoxelIsland" },
    { "mirror-tunnel", "MirrorTunnel" },
    { "real-tunnel", "RealTunnel" },
    { "starfield", "Starfield" },
};

// The same for pulsrweb's looks, each by its preset's name.
constexpr std::pair<std::string_view, std::string_view> kPulsr[] = {
    { "pulsr-stowage", "stowage" },
    { "pulsr-indigo", "indigo" },
    { "pulsr-idkfa", "idkfa" },
    { "pulsr-spaghettify", "spaghettify" },
    { "pulsr-spines", "spines" },
    { "pulsr-clearwater", "clearwater" },
    { "pulsr-motocross", "motocross" },
    { "pulsr-bside", "bside" },
    { "pulsr-og", "og" },
    { "pulsr-p100", "p100" },
    { "pulsr-vapor", "vapor" },
};
}

std::unique_ptr<Visual> MakeVisual(std::string_view id)
{
    for (const auto& [ours, theirs] : kXFiles)
    {
        if (id != ours)
            continue;
        if (auto made = MakeXFilesVisualizer(theirs))
            return std::make_unique<XFilesStage>(std::move(made));
    }
    for (const auto& [ours, theirs] : kPulsr)
    {
        if (id == ours)
            return std::make_unique<Pulsr::Stage>(std::string(theirs));
    }
    return nullptr;
}
}
