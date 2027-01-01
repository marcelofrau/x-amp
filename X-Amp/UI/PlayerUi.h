#pragma once

#include "Audio/AudioEngine.h"
#include "Core/BrowserModel.h"
#include "Core/Config.h"
#include "Core/GamepadLogic.h"
#include "Core/Playlist.h"
#include "UI/M0DebugOverlay.h"
#include "UI/Theme.h"
#include "UI/VisualFx.h"

#include <cstdint>
#include <string>
#include <vector>

namespace XAmp::UI
{
enum class FocusRegion : std::uint8_t
{
    Deck,
    Playlist,
    Visualizer,
};

enum class ModalKind : std::uint8_t
{
    None,
    Equalizer,
    Browser,
    RecursivePrompt,
    PlaylistActions,
    Preferences,
    M0Diagnostics,
};

struct VideoSurfaceInfo
{
    std::uintptr_t textureId = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct KeyActions
{
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool accept = false;
    bool back = false;
    bool playPause = false;
    bool stopPlayback = false;
    bool prevTrack = false;
    bool nextTrack = false;
    bool mute = false;
    bool cycleTheme = false;
    bool cycleVis = false;
    int selectVis = -1; // 0..3
    bool toggleFullscreen = false;
    bool toggleEqOverlay = false;
    bool cycleEqPreset = false;
    bool openBrowser = false;
    bool openPrefs = false;
    bool cycleFocus = false;
    bool toggleDiagnostics = false;
    bool addSelected = false;
    bool openActions = false;
};

class PlayerUi
{
public:
    explicit PlayerUi(Audio::AudioEngine& engine);

    void Initialize();
    void FlushPersistenceSync();
    void OnSuspend();
    void OnResume();

    void UpdateAndRender(
        const M0OverlayContext& diagCtx,
        const Core::GamepadFrameState& pad,
        const KeyActions& keys,
        const VideoSurfaceInfo& video,
        float deltaSeconds,
        std::uint32_t width,
        std::uint32_t height,
        float uiScale);

    [[nodiscard]] const Theme& ActiveTheme() const noexcept;
    [[nodiscard]] bool ConsumeThemeChanged() noexcept;

private:
    void LoadPersistence();
    void SaveConfig(bool force);
    void SavePlaylist(bool force);
    void PushSettingsToEngine();
    void ShowToast(std::string text, bool isError = false, float durationSec = 3.2f);

    void PlayTrackAt(std::size_t index, bool autoPlay = true, double startPosSec = 0.0);
    void PlayNext(bool autoAdvance);
    void PlayPrev();
    void SeekByDelta(double deltaSec);

    void HandleGlobalInput(const Core::GamepadFrameState& pad, const KeyActions& keys, const Audio::PlaybackSnapshot& snap, float dt);
    void HandleRegionInput(const Core::GamepadFrameState& pad, const KeyActions& keys, const Audio::PlaybackSnapshot& snap, float dt);
    void HandleModalInput(const Core::GamepadFrameState& pad, const KeyActions& keys);

    enum class DeckButton : std::size_t
    {
        Prev = 0,
        Rewind,
        Play,
        Pause,
        Stop,
        FastForward,
        Next,
        Eject,
        Eq,
        Shuffle,
        Repeat,
        Mute,
        Count,
    };

    void TriggerDeckPress(DeckButton btn, float holdSec = 0.16f);
    [[nodiscard]] float DeckPressDepth(DeckButton btn) const noexcept;
    void UpdateDeckPressAnim(float dt);

    void CycleFocusRegion();
    void ToggleFullscreenStage();
    void CycleStageView(bool hasVideo, int direction);
    void OpenBrowserModal();
    void RefreshBrowserDir();
    void EnterBrowserSelected();
    void AddBrowserSelected();
    void CommitFolderScan(const std::string& folderPath, bool recursive);

    void RenderVisualizerCanvas(
        ImDrawList* draw,
        ImVec2 min,
        ImVec2 max,
        const Audio::PlaybackSnapshot& snap,
        const VideoSurfaceInfo& video,
        float hudAlpha,
        float scale);
    void RenderCompactDeck(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderPlaylistDock(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderEqualizerOverlay(std::uint32_t width, std::uint32_t height, float scale);
    void RenderLegendFooter(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderActiveModal(const M0OverlayContext& diagCtx, const Core::GamepadFrameState& pad, float dt, std::uint32_t width, std::uint32_t height, float scale);
    void RenderToastOverlay(ImDrawList* draw, std::uint32_t width, float scale);

    Audio::AudioEngine& m_engine;
    Core::Settings m_settings{};
    Core::Playlist m_playlist;
    M0DebugOverlay m_m0Overlay;

    FocusRegion m_focus = FocusRegion::Deck;
    ModalKind m_modal = ModalKind::None;
    int m_eqCursor = 0; // 0=PRE, 1..10=bands 0..9

    // Browser state
    bool m_browserInDrives = true;
    std::string m_browserDir;
    std::vector<Core::BrowserEntry> m_browserEntries;
    std::size_t m_browserSelected = 0;
    std::string m_browserStatus;
    std::string m_pendingRecursiveFolder;

    // Modal menus cursor
    int m_menuCursor = 0;
    int m_prefsCursor = 0;

    // Continuous analog/trigger helpers
    float m_triggerHoldSec = 0.0f;
    float m_volAccum = 0.0f;
    float m_balAccum = 0.0f;
    float m_marqueeOffset = 0.0f;

    // Autosave / playback sync
    bool m_configDirty = false;
    bool m_playlistDirty = false;
    bool m_themeChanged = true;
    float m_autosaveTimer = 0.0f;
    std::uint64_t m_lastTrackEndedSeq = 0;
    std::string m_lastShownAudioError;

    // Tactile Winamp deck button depression state (sinks when triggered by gamepad/keyboard!)
    std::array<float, static_cast<std::size_t>(DeckButton::Count)> m_deckPressDepth{};
    std::array<float, static_cast<std::size_t>(DeckButton::Count)> m_deckPressHold{};

    // Fullscreen cinema & video stage state
    bool m_fullscreenStage = false;
    bool m_preferVideoView = true;
    float m_fullscreenAnim = 0.0f;
    float m_fullscreenHudTimer = 0.0f;
    float m_fullscreenHudAlpha = 1.0f;
    float m_lastPointerX = -1.0f;
    float m_lastPointerY = -1.0f;
    std::string m_lastVideoPath;

    // Toast banner & smooth UI animation state
    VisualFxState m_fx{};
    ModalKind m_lastModal = ModalKind::None;
    float m_modalAnim = 0.0f;
    float m_stageFlash = 0.0f;
    float m_toastAlpha = 0.0f;
    std::string m_toastText;
    bool m_toastIsError = false;
    float m_toastRemaining = 0.0f;
};
}
