#pragma once

#include "Audio/AudioEngine.h"
#include "Core/BrowserModel.h"
#include "Core/Config.h"
#include "Core/GamepadLogic.h"
#include "Core/Playlist.h"
#include "UI/M0DebugOverlay.h"
#include "UI/Theme.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace XAmp::UI
{
enum class FocusRegion : std::uint8_t
{
    Deck,
    Visualizer,
    Eq,
    Playlist,
};

enum class ModalKind : std::uint8_t
{
    None,
    Browser,
    RecursivePrompt,
    DeckActions,
    PlaylistActions,
    Preferences,
    M0Diagnostics,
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
    bool prevTrack = false;
    bool nextTrack = false;
    bool mute = false;
    bool cycleTheme = false;
    bool cycleVis = false;
    int selectVis = -1; // 0..3
    bool toggleEq = false;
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

    void HandleGlobalInput(const Core::GamepadFrameState& pad, const KeyActions& keys, float dt);
    void HandleRegionInput(const Core::GamepadFrameState& pad, const KeyActions& keys, float dt);
    void HandleModalInput(const Core::GamepadFrameState& pad, const KeyActions& keys);

    void CycleFocusRegion();
    void OpenBrowserModal();
    void RefreshBrowserDir();
    void EnterBrowserSelected();
    void AddBrowserSelected();
    void CommitFolderScan(const std::string& folderPath, bool recursive);

    void RenderDeckRack(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderVisualizerRack(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderEqRack(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale);
    void RenderPlaylistRack(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderHintsBar(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale);
    void RenderActiveModal(const M0OverlayContext& diagCtx, const Core::GamepadFrameState& pad, float dt, std::uint32_t width, std::uint32_t height, float scale);
    void RenderToastOverlay(ImDrawList* draw, std::uint32_t width, std::uint32_t height, float scale);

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

    // Toast banner
    std::string m_toastText;
    bool m_toastIsError = false;
    float m_toastRemaining = 0.0f;
};
}
