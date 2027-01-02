#pragma once

#include "Audio/AudioEngine.h"
#include "Core/BrowserModel.h"
#include "Core/Config.h"
#include "Core/FirstRunAutoplay.h"
#include "Core/GamepadLogic.h"
#include "Core/Playlist.h"
#include "Core/WinampSkin.h"
#include "Platform/XFilesImport.h"
#include "UI/M0DebugOverlay.h"
#include "UI/Theme.h"
#include "UI/VisualFx.h"

#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace XAmp::UI
{
enum class ModalKind : std::uint8_t
{
    None,
    MainMenu,
    AudioTracks,
    SubtitleTracks,
    Equalizer,
    Browser,
    RecursivePrompt,
    PlaylistActions,
    Preferences,
    M0Diagnostics,
    XFilesImport,
    VisualizerPicker,
    About,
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
    bool openVisPicker = false;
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
    void SetAvailableUpdate(std::string tag);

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

    void SetPackagedSkinsDir(std::string dir);
    [[nodiscard]] bool ConsumeSkinAtlasDirty() noexcept;
    [[nodiscard]] const Core::WinampSkin* ActiveWinampSkin() const noexcept;
    void SetSkinAtlasTextureId(std::uintptr_t textureId) noexcept;

    // Whether the About screen or the Emblem visualizer is up and needs its pictures.
    [[nodiscard]] bool EmblemShown() const noexcept;

    // Thread-safe hooks for Platform::ProbeServer
    struct ProbeUiState
    {
        bool fullscreen = false;
        bool preferVideo = true;
        std::uint8_t visMode = 0;
        std::uint8_t themeIdx = 0;
        std::uint8_t modalKind = 0;
        std::size_t playlistCount = 0;
        std::int32_t currentTrackIndex = -1;
    };

    enum class ProbeCommandKind : std::uint8_t
    {
        PlayIndex,
        PlayPath,
        Play,
        Pause,
        Stop,
        Next,
        Prev,
        Seek,
        SetFullscreen,
        ShowMessage,
    };

    struct ProbeCommand
    {
        ProbeCommandKind kind = ProbeCommandKind::Play;
        std::size_t index = 0;
        double seconds = 0.0;
        int flag = -1; // -1 toggle, 0 off, 1 on
        std::string text;
    };

    [[nodiscard]] ProbeUiState SnapshotProbeUiState() const;
    [[nodiscard]] std::string BuildPlaylistJsonForProbe() const;
    void EnqueueProbeCommand(ProbeCommand cmd);

private:
    void DrainProbeCommands();
    void SyncProbeSnapshot();
    void LoadPersistence();
    bool SaveConfig(bool force);
    void SavePlaylist(bool force);
    void PushSettingsToEngine();
    void ShowToast(std::string text, bool isError = false, float durationSec = 3.2f);

    void PlayTrackAt(std::size_t index, bool autoPlay = true, double startPosSec = 0.0);
    void PlayNext(bool autoAdvance);
    void PlayPrev();
    void SeekByDelta(double deltaSec);

    void HandleGlobalInput(const Core::GamepadFrameState& pad, const KeyActions& keys, const Audio::PlaybackSnapshot& snap, float dt);
    void HandleModalInput(const Core::GamepadFrameState& pad, const KeyActions& keys);
    void OpenXFilesImport();
    void AdvanceXFilesImport();
    void CloseXFilesImport();
    void PollXFilesImport();
    void RenderXFilesImport(float width, float height, float scale);

    void OpenAbout();
    void HandleAboutInput(const Core::GamepadFrameState& pad, const KeyActions& keys);
    void RenderAbout(float dt, float width, float height, float scale);

    void OpenVisualizerPicker();
    void HandleVisualizerPickerInput(const Core::GamepadFrameState& pad, const KeyActions& keys);
    void RenderVisualizerPicker(std::uint32_t width, std::uint32_t height, float scale);
    void PickRandomVisualizer(int categoryIdx = -1);
    void CycleVisAutoCycleInterval();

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

    void ToggleFullscreenStage();
    void CycleStageView(bool hasVideo, int direction);
    void TriggerVisualizerOsd(std::string text);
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
    void RenderWinampClassicDeck(ImDrawList* draw, ImVec2 origin, float winampScale, const Audio::PlaybackSnapshot& snap);
    bool DrawWinampPlaylistChrome(ImDrawList* draw, ImVec2 min, ImVec2 max, float winampScale, ImVec2& outListMin, ImVec2& outListMax) const;
    void RenderPlaylistDock(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderEqualizerOverlay(std::uint32_t width, std::uint32_t height, float scale);
    void RenderWinampEqualizerOverlay(std::uint32_t width, std::uint32_t height, float scale);
    void RenderMainMenuFlyout(std::uint32_t width, std::uint32_t height, float scale);
    void RenderAudioTracksFlyout(std::uint32_t width, std::uint32_t height, float scale);
    void RenderSubtitleTracksFlyout(std::uint32_t width, std::uint32_t height, float scale);
    void RenderPlaylistMenuFlyout(std::uint32_t width, std::uint32_t height, float scale);
    void RenderVideoSubtitlesOverlay(
        ImDrawList* draw,
        ImVec2 videoMin,
        ImVec2 videoMax,
        const Audio::PlaybackSnapshot& snap,
        float hudAlpha,
        float scale);
    void RefreshFolderSubtitles(const std::string& videoPath, bool force);
    void ExecutePlaylistMenuItem(int itemIndex);
    void RemoveMultiSelectedTracks();
    void RenderLegendFooter(ImDrawList* draw, ImVec2 min, ImVec2 max, const Audio::PlaybackSnapshot& snap, float scale);
    void RenderFullscreenPlaybackOsd(ImDrawList* draw, std::uint32_t width, std::uint32_t height, const Audio::PlaybackSnapshot& snap, float hudAlpha, float scale);
    void RenderActiveModal(const M0OverlayContext& diagCtx, const Core::GamepadFrameState& pad, float dt, std::uint32_t width, std::uint32_t height, float scale);
    void RenderToastOverlay(ImDrawList* draw, std::uint32_t width, float scale);

    Audio::AudioEngine& m_engine;
    Core::Settings m_settings{};
    Core::Playlist m_playlist;
    M0DebugOverlay m_m0Overlay;

    ModalKind m_modal = ModalKind::None;
    enum class ImportStep { Choose, Waiting, Review, NextPage };
    ImportStep m_importStep = ImportStep::Choose;
    Platform::XFilesImport m_xfilesImport;
    Platform::XFilesPage m_importPage;
    int m_importScope = 0;
    std::int32_t m_importAfterId = 0;
    std::string m_importCaller;
    std::string m_importMessage;
    struct AboutState
    {
        float time = 0.0f;
        float scroll = 0.0f;
        float scrollTarget = 0.0f;
        float autoScrollWait = 0.0f;
    };
    AboutState m_about{};
    int m_eqCursor = 0; // 0=PRE, 1..10=bands 0..9
    bool m_playlistScrollNeeded = true;
    bool m_browserScrollNeeded = false;

    // Browser state
    bool m_browserInDrives = true;
    std::string m_browserDir;
    std::vector<Core::BrowserEntry> m_browserEntries;
    std::size_t m_browserSelected = 0;
    std::string m_browserStatus;
    void BrowserGoUp();
    std::string m_pendingRecursiveFolder;

    // Modal menus cursor & playlist multi-select mode (initiated from Manage Playlist menu)
    int m_mainMenuCursor = 0;
    int m_menuCursor = 0;
    int m_prefsCursor = 0;
    int m_trackMenuCursor = 0;
    int m_visPickerCategory = 0;
    int m_visPickerCursor = 0;
    bool m_visPickerScrollNeeded = false;
    std::uint8_t m_visPickerInitialMode = 0;
    bool m_visPickerInitialPreferVideo = false;
    float m_visAutoCycleTimer = 0.0f;
    std::uint32_t m_visRng = 0xC0FFEE42u;
    bool m_multiSelectMode = false;
    std::set<std::size_t> m_multiSelected;

    // External folder subtitle discovery cache for the active video
    std::string m_folderSubScanPath;
    std::vector<std::string> m_folderSubFiles;

    // Stepped trigger seek & analog volume helpers
    float m_triggerHoldSec = 0.0f;
    float m_triggerRepeatTimer = 0.0f;
    double m_pendingSeekPos = 0.0;
    float m_pendingSeekTimer = 0.0f;
    Core::FirstRunAutoplay m_firstRunAutoplay;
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

    // Milkdrop-style transient visualizer name OSD
    std::string m_visOsdText;
    float m_visOsdTimer = 0.0f;
    float m_visOsdAlpha = 0.0f;

    // Toast banner & smooth UI animation state
    VisualFxState m_fx{};
    ModalKind m_lastModal = ModalKind::None;
    float m_modalAnim = 0.0f;
    float m_dockLeft = 0.0f;
    float m_dockSlide = 0.0f; // 0..1, player dock moved left to sit beside a right-hand flyout
    float m_stageFlash = 0.0f;
    float m_toastAlpha = 0.0f;
    std::string m_toastText;
    std::string m_availableUpdate;
    bool m_toastIsError = false;
    float m_toastRemaining = 0.0f;

    // Thread-safe bridge for live HTTP probe server
    mutable std::mutex m_probeMutex;
    ProbeUiState m_probeState{};
    std::vector<Core::Track> m_probePlaylistCopy;
    std::deque<ProbeCommand> m_probeCommands;

    // Winamp Classic (.wsz) skin catalog & active skin state
    struct SkinCatalogEntry
    {
        std::string id;
        std::string displayName;
        std::string fullPath;
    };
    void DiscoverSkins();
    void CycleThemeOrSkin(int step);
    [[nodiscard]] bool RightFlyoutOpen() const noexcept;
    [[nodiscard]] bool PlayerStaysActive() const noexcept;
    [[nodiscard]] float WinampScale(float uiScale) const noexcept;
    void CycleSkinDisplay(int step);
    bool ApplyWinampSkinById(std::string_view skinId, bool showToast);

    std::string m_packagedSkinsDir;
    std::vector<SkinCatalogEntry> m_skinCatalog;
    std::optional<Core::WinampSkin> m_activeSkin;
    Theme m_activeSkinTheme{};
    std::string m_activeSkinThemeName;
    std::uintptr_t m_activeSkinTextureId = 0;
    bool m_skinAtlasDirty = false;
};
}
