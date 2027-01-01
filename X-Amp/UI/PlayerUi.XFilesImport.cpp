#include "PlayerUi.h"
#include "UI/Visualizers.h"
#include "UI/WinampWidgets.h"

#include <array>

namespace XAmp::UI
{
namespace
{
constexpr std::array kScopes{
    Platform::XFilesScope::Locations,
    Platform::XFilesScope::LocationsWithPasswords,
    Platform::XFilesScope::MediaPreferences,
};
constexpr std::array kScopeLabels{
    "Network locations only",
    "Network locations and saved passwords",
    "Media preferences",
};

std::optional<VisualizerMode> ImportVisualizer(const winrt::hstring& name)
{
    if (name == L"Default") return VisualizerMode::WinampFft;
    if (name == L"RadialSpectrum") return VisualizerMode::XfRadialSpectrum;
    if (name == L"Waveform") return VisualizerMode::XfWaveform;
    if (name == L"Plasma") return VisualizerMode::XfPlasma;
    if (name == L"Starfield") return VisualizerMode::XfStarfield;
    if (name == L"SpiralSpectrum") return VisualizerMode::XfSpiralSpectrum;
    if (name == L"MirrorTunnel") return VisualizerMode::XfMirrorTunnel;
    if (name == L"FireParticles") return VisualizerMode::XfFireParticles;
    if (name == L"Lissajous") return VisualizerMode::XfLissajous;
    if (name == L"TerrainGenerator") return VisualizerMode::XfTerrainGenerator;
    if (name == L"OrbitingCircles") return VisualizerMode::XfOrbitingCircles;
    if (name == L"IsometricEqualizer") return VisualizerMode::XfIsometricEqualizer;
    if (name == L"NeonGlare") return VisualizerMode::XfNeonGlare;
    if (name == L"Kaleidoscope") return VisualizerMode::XfKaleidoscope;
    if (name == L"ParticleBurst") return VisualizerMode::XfParticleBurst;
    if (name == L"RipplePulse") return VisualizerMode::XfRipplePulse;
    if (name == L"FeedbackTrail") return VisualizerMode::XfFeedbackTrail;
    if (name == L"VoxelMatrix") return VisualizerMode::XfVoxelMatrix;
    if (name == L"AnalogVUMeter") return VisualizerMode::XfAnalogVuMeter;
    if (name == L"CircularRadialSpectrum") return VisualizerMode::XfCircularRadialSpectrum;
    if (name == L"RetroOscilloscope") return VisualizerMode::XfRetroOscilloscope;
    if (name == L"InfernoCore") return VisualizerMode::XfInfernoCore;
    if (name == L"WaveformTunnel") return VisualizerMode::XfWaveformTunnel;
    if (name == L"GeissFluid") return VisualizerMode::XfGeiss;
    if (name == L"Xbox360Boot") return VisualizerMode::XfXbox360Boot;
    if (name == L"InvertedBars") return VisualizerMode::XfInvertedBars;
    if (name == L"ThreeDO") return VisualizerMode::XfThreeDO;
    if (name == L"ThreeDWave") return VisualizerMode::XfThreeDWave;
    if (name == L"ComancheTerrain") return VisualizerMode::XfComanche;
    if (name == L"SynthwaveVuMeter") return VisualizerMode::XfSynthwaveVuMeter;
    if (name == L"ClassicVUMeter") return VisualizerMode::XfClassicVuMeter;
    if (name == L"NightCity") return VisualizerMode::XfNightCity;
    if (name == L"NeonHarbor") return VisualizerMode::XfNeonHarbor;
    if (name == L"BokehDusk") return VisualizerMode::XfBokehDusk;
    if (name == L"FireflyBokeh") return VisualizerMode::XfFireflyBokeh;
    if (name == L"LightTrails") return VisualizerMode::XfLightTrails;
    if (name == L"CrystalCave") return VisualizerMode::XfCrystalCave;
    if (name == L"VoxelCanyon") return VisualizerMode::XfVoxelCanyon;
    if (name == L"VoxelArchipelago") return VisualizerMode::XfFloatingVoxelIsland;
    if (name == L"LowPolyPeaks") return VisualizerMode::XfLowPolyMountains;
    if (name == L"ThreeDOClassic") return VisualizerMode::XfThreeDOClassic;
    if (name == L"RealTunnel") return VisualizerMode::XfRealTunnel;
    return std::nullopt;
}
}

void PlayerUi::OpenXFilesImport()
{
    m_modal = ModalKind::XFilesImport;
    m_importStep = ImportStep::Choose;
    m_importScope = 0;
    m_importAfterId = 0;
    m_importMessage.clear();
    try { m_importCaller = Platform::XFilesImport::CallerFamily(); }
    catch (const winrt::hresult_error&) { m_importCaller.clear(); }
}

void PlayerUi::CloseXFilesImport()
{
    m_xfilesImport.Cancel();
    m_importPage = {};
    m_modal = ModalKind::MainMenu;
}

void PlayerUi::AdvanceXFilesImport()
{
    if (m_importStep == ImportStep::Waiting)
        return;

    const auto scope = kScopes[static_cast<std::size_t>(m_importScope)];
    m_importMessage.clear();
    if (m_importStep != ImportStep::Review)
    {
        try
        {
            m_xfilesImport.Start(scope, m_importAfterId);
            m_importStep = ImportStep::Waiting;
        }
        catch (const winrt::hresult_error&)
        {
            m_xfilesImport.Cancel();
            m_importMessage = "Could not open X-Files for import.";
        }
        return;
    }

    if (scope == Platform::XFilesScope::MediaPreferences)
    {
        const auto oldVolume = m_settings.volume;
        const auto oldMode = m_settings.visMode;
        const auto mode = ImportVisualizer(m_importPage.visualizer);
        m_settings.volume = m_importPage.volume;
        if (mode)
            m_settings.visMode = static_cast<std::uint8_t>(*mode);
        if (!SaveConfig(true))
        {
            m_settings.volume = oldVolume;
            m_settings.visMode = oldMode;
            m_importMessage = "Could not save media preferences. Try again or go back.";
            return;
        }
        m_engine.SetVolume(m_settings.volume);
        if (mode && m_settings.visMode != oldMode)
            TriggerVisualizerOsd(VisualizerModeName(*mode));
        CloseXFilesImport();
        ShowToast("Media preferences imported");
        return;
    }

    if (!m_importPage.locations.empty() && !Platform::XFilesImport::SaveLocations(m_importPage.locations))
    {
        m_importMessage = "Could not save the whole page. Some entries may be saved. "
            "Retry this page, or import without passwords if the Credential Locker is full.";
        return;
    }
    m_importAfterId = m_importPage.nextAfterId;
    const bool empty = m_importPage.locations.empty();
    m_importPage = {};
    if (m_importAfterId != 0)
    {
        m_importStep = ImportStep::NextPage;
        return;
    }
    CloseXFilesImport();
    ShowToast(empty ? "No network locations to import" : "Network locations imported");
}

void PlayerUi::PollXFilesImport()
{
    if (m_modal != ModalKind::XFilesImport || m_importStep != ImportStep::Waiting)
        return;
    if (auto page = m_xfilesImport.Poll())
    {
        if (!page->error.empty())
        {
            m_importMessage = std::move(page->error);
            m_importStep = m_importAfterId == 0 ? ImportStep::Choose : ImportStep::NextPage;
            return;
        }
        m_importPage = std::move(*page);
        m_importStep = ImportStep::Review;
    }
}

void PlayerUi::RenderXFilesImport(float width, float height, float scale)
{
    const Theme& theme = ActiveTheme();
    const ImVec2 size{ 780.0f * scale, 495.0f * scale };
    const ImVec2 pos{ (width - size.x) * 0.5f, (height - size.y) * 0.45f };
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##XFilesImport", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav))
    {
        auto* draw = ImGui::GetWindowDrawList();
        Widgets::DrawRackChassis(draw, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
        Widgets::DrawWinampTitleBar(draw, pos, { pos.x + size.x, pos.y + 32.0f * scale },
            "IMPORT FROM X-FILES", theme, true, scale);
        ImGui::SetCursorScreenPos({ pos.x + 20.0f * scale, pos.y + 49.0f * scale });

        const char* action = nullptr;
        switch (m_importStep)
        {
        case ImportStep::Choose:
            ImGui::TextWrapped("In X-Files, open Settings > App import access and enter:");
            ImGui::TextColored(theme.lcdAccent.ToImVec4(1.0f), "%s",
                m_importCaller.empty() ? "(package family unavailable)" : m_importCaller.c_str());
            ImGui::Text("Target: %s", Platform::XFilesImport::TargetFamily());
            ImGui::Spacing();
            ImGui::TextWrapped("Choose what to request. In X-Files, press X to share or B to cancel.");
            for (std::size_t i = 0; i < kScopeLabels.size(); ++i)
            {
                if (ImGui::Selectable(kScopeLabels[i], m_importScope == static_cast<int>(i)))
                    m_importScope = static_cast<int>(i);
            }
            action = "Open X-Files";
            break;
        case ImportStep::Waiting:
            ImGui::TextWrapped("Waiting for X-Files. Press X there to share, or B to cancel.");
            break;
        case ImportStep::NextPage:
            ImGui::TextWrapped("The previous page is saved. X-Files requires approval again for the next page.");
            action = "Request next page";
            break;
        case ImportStep::Review:
            if (kScopes[static_cast<std::size_t>(m_importScope)] == Platform::XFilesScope::MediaPreferences)
            {
                ImGui::Text("Volume: %u%% -> %u%%", m_settings.volume, m_importPage.volume);
                const auto mode = ImportVisualizer(m_importPage.visualizer);
                if (mode)
                    ImGui::Text("Visualizer: %s -> %s",
                        VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)),
                        VisualizerModeName(*mode));
                else
                    ImGui::TextWrapped("No matching visualizer in X-Amp. Your current visualizer will stay selected.");
                action = "Apply media preferences";
            }
            else
            {
                ImGui::Text("%zu network location(s) in this page", m_importPage.locations.size());
                for (const auto& location : m_importPage.locations)
                {
                    const auto label = Core::TruncateMiddle(winrt::to_string(
                        location.name.empty() ? location.host : location.name), 58);
                    ImGui::BulletText("%s: %s", winrt::to_string(location.protocol).c_str(), label.c_str());
                }
                ImGui::TextWrapped("Locations are saved for future use. Network playback is not available.");
                if (kScopes[static_cast<std::size_t>(m_importScope)] == Platform::XFilesScope::LocationsWithPasswords)
                    ImGui::TextWrapped("Shared passwords may replace existing ones. Missing passwords leave saved ones alone.");
                action = "Save this page";
            }
            break;
        }

        if (!m_importMessage.empty())
            ImGui::TextWrapped("%s", m_importMessage.c_str());
        ImGui::Spacing();
        if (action && ImGui::Button(action))
            AdvanceXFilesImport();
        if (action)
            ImGui::SameLine();
        if (ImGui::Button("Back"))
            CloseXFilesImport();
    }
    ImGui::End();
}
}
