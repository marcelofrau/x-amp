#include "PlayerUi.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Formats.h"
#include "Core/ProbeHelpers.h"
#include "Core/Synth/DemoSynth.h"
#include "Core/Version.h"
#include "Platform/Logger.h"
#include "Platform/Win32FileSystem.h"
#include "UI/GamepadGlyphs.h"
#include "UI/Visualizers.h"
#include "UI/WinampWidgets.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace XAmp::UI
{
static_assert(Core::kDefaultVisualizerMode == static_cast<std::uint8_t>(VisualizerMode::XfIsometricEqualizer));
namespace
{
std::string FormatMmSs(double seconds)
{
    const int total = std::max(0, static_cast<int>(std::floor(seconds)));
    const int mins = total / 60;
    const int secs = total % 60;
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
    return buf;
}

const char* StateBadge(Audio::PlaybackState st) noexcept
{
    switch (st)
    {
    case Audio::PlaybackState::Playing: return "PLAY";
    case Audio::PlaybackState::Paused:  return "PAUSE";
    case Audio::PlaybackState::Stopped: return "STOP";
    case Audio::PlaybackState::Error:   return "ERROR";
    }
    return "STOP";
}

std::string FilenameStemFromPath(std::string_view path)
{
    const std::size_t slash = path.find_last_of("\\/");
    const std::string_view base = (slash == std::string_view::npos) ? path : path.substr(slash + 1);
    const std::size_t dot = base.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return std::string(base);
    return std::string(base.substr(0, dot));
}
}

PlayerUi::PlayerUi(Audio::AudioEngine& engine)
    : m_engine(engine)
{
}

const Theme& PlayerUi::ActiveTheme() const noexcept
{
    if (m_activeSkin.has_value())
        return m_activeSkinTheme;
    return ThemeByIndex(m_settings.themeIdx);
}

bool PlayerUi::ConsumeThemeChanged() noexcept
{
    const bool changed = m_themeChanged;
    m_themeChanged = false;
    return changed;
}

void PlayerUi::SetPackagedSkinsDir(std::string dir)
{
    m_packagedSkinsDir = std::move(dir);
}

bool PlayerUi::ConsumeSkinAtlasDirty() noexcept
{
    const bool dirty = m_skinAtlasDirty;
    m_skinAtlasDirty = false;
    return dirty;
}

const Core::WinampSkin* PlayerUi::ActiveWinampSkin() const noexcept
{
    return m_activeSkin.has_value() ? &(*m_activeSkin) : nullptr;
}

void PlayerUi::SetSkinAtlasTextureId(std::uintptr_t textureId) noexcept
{
    m_activeSkinTextureId = textureId;
}

void PlayerUi::DiscoverSkins()
{
    m_skinCatalog.clear();
    std::set<std::string> seenIds;

    auto scanDir = [&](const std::string& dirPath) {
        if (dirPath.empty() || !Platform::Win32FileSystem::DirectoryExists(dirPath))
            return;
        const auto files = Platform::Win32FileSystem::ListFilesWithExtension(dirPath, ".wsz");
        for (const auto& fullPath : files)
        {
            const std::size_t slash = fullPath.find_last_of("\\/");
            const std::string fname = (slash == std::string::npos) ? fullPath : fullPath.substr(slash + 1);
            if (fname.size() < 5)
                continue;

            std::string key = fname;
            for (char& c : key)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!seenIds.insert(key).second)
                continue;

            SkinCatalogEntry item;
            item.id = fname;
            item.displayName = Core::FormatSkinDisplayName(fname);
            item.fullPath = fullPath;
            m_skinCatalog.push_back(std::move(item));
        }
    };

    scanDir(m_packagedSkinsDir);
    const std::string localDir = Platform::Logger::LocalFolderPath().string();
    if (!localDir.empty())
    {
        const std::string localSkins = Core::JoinWindowsPath(localDir, "skins");
        Platform::Win32FileSystem::EnsureDirectoryExistsFromApp(localSkins);
        scanDir(localSkins);
    }
    if (Platform::Win32FileSystem::DirectoryExists("E:\\"))
    {
        Platform::Win32FileSystem::EnsureDirectoryExistsFromApp("E:\\x-amp\\skins");
        scanDir("E:\\x-amp\\skins");
        scanDir("E:\\skins");
    }

    std::sort(m_skinCatalog.begin(), m_skinCatalog.end(), [](const SkinCatalogEntry& a, const SkinCatalogEntry& b) {
        // Keep TUI-AMP first as the signature bundled skin, then sort alphabetically.
        const bool aTui = (a.displayName == "TUI-AMP");
        const bool bTui = (b.displayName == "TUI-AMP");
        if (aTui != bTui)
            return aTui;
        return a.displayName < b.displayName;
    });

    Platform::Logger::Info("ui", "discovered " + std::to_string(m_skinCatalog.size()) + " Winamp .wsz skins");
}

bool PlayerUi::ApplyWinampSkinById(std::string_view skinId, bool showToast)
{
    if (skinId.empty())
    {
        if (m_activeSkin.has_value() || !m_settings.skinName.empty())
        {
            m_activeSkin.reset();
            m_activeSkinTextureId = 0;
            m_settings.skinName.clear();
            m_skinAtlasDirty = true;
            m_themeChanged = true;
            m_configDirty = true;
            m_stageFlash = 1.0f;
            if (showToast)
                ShowToast(std::string("Winamp Skin: Off (") + ActiveTheme().name + ")", false, 2.5f);
        }
        return true;
    }

    const SkinCatalogEntry* found = nullptr;
    for (const auto& entry : m_skinCatalog)
    {
        if (entry.id == skinId || entry.displayName == skinId || entry.fullPath == skinId)
        {
            found = &entry;
            break;
        }
    }
    if (!found)
    {
        if (showToast)
            ShowToast("Skin not found: " + std::string(skinId), true, 3.0f);
        return false;
    }

    const auto raw = Platform::Win32FileSystem::ReadFileBytesFromApp(found->fullPath, 16u * 1024u * 1024u);
    if (!raw || raw->empty())
    {
        if (showToast)
            ShowToast("Could not read skin: " + found->displayName, true, 3.0f);
        return false;
    }

    Core::WinampSkin loaded;
    std::string err;
    const std::span<const std::uint8_t> bytes(
        reinterpret_cast<const std::uint8_t*>(raw->data()),
        raw->size());
    // 3x sampled at 1.5x (and 2x at 2x) is an exact area filter: crisp pixels, soft only where they meet.
    const std::uint32_t atlasScale = (m_settings.skinSmoothFilter || m_settings.skinScalePct <= 100u)
        ? 1u
        : (m_settings.skinScalePct >= 200u ? 2u : 3u);
    if (!Core::LoadWinampSkinFromBytes(bytes, found->displayName, loaded, &err, atlasScale))
    {
        Platform::Logger::Warn("ui", "failed to load Winamp skin " + found->id + ": " + err);
        if (showToast)
            ShowToast("Invalid skin: " + found->displayName, true, 3.0f);
        return false;
    }

    loaded.sourcePath = found->fullPath;
    m_activeSkinThemeName = loaded.name;
    m_activeSkin = std::move(loaded);
    m_activeSkinTheme = ThemeFromWinampSkin(*m_activeSkin, m_activeSkinThemeName.c_str());
    m_settings.skinName = found->id;
    m_skinAtlasDirty = true;
    m_themeChanged = true;
    m_configDirty = true;
    m_stageFlash = 1.0f;

    Platform::Logger::Info(
        "ui",
        "loaded Winamp skin \"" + m_activeSkin->name + "\" atlas=" +
        std::to_string(m_activeSkin->atlasWidth) + "x" + std::to_string(m_activeSkin->atlasHeight));
    if (showToast)
        ShowToast("Theme: " + m_activeSkin->name + " [WSZ]", false, 2.5f);
    return true;
}

void PlayerUi::CycleThemeOrSkin(int step)
{
    if (m_skinCatalog.empty())
        DiscoverSkins();

    const int nativeCount = static_cast<int>(AllThemes().size());
    const int skinCount = static_cast<int>(m_skinCatalog.size());
    const int total = nativeCount + skinCount;
    if (total <= 0)
        return;

    int cur = static_cast<int>(m_settings.themeIdx % AllThemes().size());
    if (m_activeSkin.has_value() || !m_settings.skinName.empty())
    {
        for (int i = 0; i < skinCount; ++i)
        {
            const auto& entry = m_skinCatalog[static_cast<std::size_t>(i)];
            if (entry.id == m_settings.skinName || entry.displayName == m_settings.skinName)
            {
                cur = nativeCount + i;
                break;
            }
        }
    }

    const int dir = (step >= 0) ? 1 : -1;
    for (int attempt = 0; attempt < total; ++attempt)
    {
        const int next = (cur + total + dir * (attempt + 1) % total + total) % total;
        if (next < nativeCount)
        {
            if (m_activeSkin.has_value() || !m_settings.skinName.empty())
                ApplyWinampSkinById("", false);
            m_settings.themeIdx = static_cast<std::size_t>(next);
            m_themeChanged = true;
            m_configDirty = true;
            m_stageFlash = 1.0f;
            ShowToast(std::string("Theme: ") + ActiveTheme().name, false, 2.5f);
            return;
        }
        if (ApplyWinampSkinById(m_skinCatalog[static_cast<std::size_t>(next - nativeCount)].id, true))
            return;
    }
}

bool PlayerUi::EmblemShown() const noexcept
{
    const bool showingVideo = m_preferVideoView && !m_lastVideoPath.empty();
    return m_modal == ModalKind::About ||
        (!showingVideo && static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount) == VisualizerMode::Emblem);
}

bool PlayerUi::RightFlyoutOpen() const noexcept
{
    return m_modal == ModalKind::MainMenu || m_modal == ModalKind::PlaylistActions ||
        m_modal == ModalKind::AudioTracks || m_modal == ModalKind::SubtitleTracks;
}

bool PlayerUi::PlayerStaysActive() const noexcept
{
    return m_modal == ModalKind::None || m_modal == ModalKind::Preferences ||
        m_modal == ModalKind::VisualizerPicker || RightFlyoutOpen();
}

float PlayerUi::WinampScale(float uiScale) const noexcept
{
    return static_cast<float>(m_settings.skinScalePct) / 100.0f * uiScale;
}

void PlayerUi::CycleSkinDisplay(int step)
{
    // 1x, 1.5x Sharp, 1.5x Smooth, 2x Sharp, 2x Smooth (the filter makes no difference at 1x)
    constexpr int kModes = 5;
    int mode = 0;
    if (m_settings.skinScalePct > 100u)
        mode = (m_settings.skinScalePct >= 200u ? 3 : 1) + (m_settings.skinSmoothFilter ? 1 : 0);
    mode = (mode + kModes + step) % kModes;
    m_settings.skinScalePct = mode == 0 ? 100u : (mode >= 3 ? 200u : 150u);
    m_settings.skinSmoothFilter = mode == 2 || mode == 4;
    m_configDirty = true;
    if (!m_settings.skinName.empty())
        ApplyWinampSkinById(m_settings.skinName, false);
}

void PlayerUi::ShowToast(std::string text, bool isError, float durationSec)
{
    m_toastText = std::move(text);
    m_toastIsError = isError;
    m_toastRemaining = durationSec;
}

void PlayerUi::SetAvailableUpdate(std::string tag)
{
    m_availableUpdate = std::move(tag);
    ShowToast("Update " + m_availableUpdate + " available - see Preferences", false, 12.0f);
}

void PlayerUi::Initialize()
{
    const auto local = Platform::Logger::LocalFolderPath();
    const auto pathUtf8 = [](const std::filesystem::path& path) {
        return Platform::Win32FileSystem::WideToUtf8(path.wstring());
    };
    const bool firstRun = !local.empty() &&
        !Platform::Win32FileSystem::FileExists(pathUtf8(local / "config.ini")) &&
        !Platform::Win32FileSystem::FileExists(pathUtf8(local / "playlist.m3u8"));
    LoadPersistence();
    DiscoverSkins();
    if (!m_settings.skinName.empty())
        ApplyWinampSkinById(m_settings.skinName, false);
    PushSettingsToEngine();

    bool welcomeAdded = false;
    if (firstRun)
    {
        ShowToast("D-Pad Left / Right: Change Visualizer", false, 8.0f);
        constexpr auto kWelcomeFile = "winamp-it-really-whips-the-llamas-ass.mp3";
        const auto source = std::filesystem::path(m_packagedSkinsDir).parent_path() / kWelcomeFile;
        const auto destination = local / kWelcomeFile;
        const auto audio = m_packagedSkinsDir.empty()
            ? std::nullopt
            : Platform::Win32FileSystem::ReadFileBytesFromApp(pathUtf8(source));
        std::string error;
        if (audio && Platform::Win32FileSystem::WriteTextFileAtomic(destination, *audio, &error) &&
            m_playlist.AddFile(pathUtf8(destination), "Winamp - It Really Whips the Llama's Ass"))
        {
            m_playlistDirty = true;
            SavePlaylist(true);
            welcomeAdded = true;
        }
        else
        {
            Platform::Logger::Warn("playlist", "could not add welcome track: " + error);
        }
        // Persist first-run state immediately, even if the welcome file is unavailable.
        SaveConfig(true);
    }

    if (!m_playlist.Tracks().empty())
    {
        std::size_t startIdx = 0;
        double startPos = 0.0;
        bool autoPlay = false;

        if (m_settings.autoResume &&
            m_settings.lastTrackIdx >= 0 &&
            static_cast<std::size_t>(m_settings.lastTrackIdx) < m_playlist.Tracks().size())
        {
            startIdx = static_cast<std::size_t>(m_settings.lastTrackIdx);
            startPos = m_settings.rememberPosition ? m_settings.lastPosSec : 0.0;
            autoPlay = m_settings.wasPlaying;
        }
        m_playlist.selectedIdx = startIdx;
        m_playlistScrollNeeded = true;
        PlayTrackAt(startIdx, autoPlay, startPos);
        if (welcomeAdded)
            m_firstRunAutoplay.Start();
    }

    SyncProbeSnapshot();
    TriggerVisualizerOsd(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount)));
}

PlayerUi::ProbeUiState PlayerUi::SnapshotProbeUiState() const
{
    std::lock_guard lock(m_probeMutex);
    return m_probeState;
}

std::string PlayerUi::BuildPlaylistJsonForProbe() const
{
    std::vector<Core::Track> tracks;
    std::int32_t currentIdx = -1;
    {
        std::lock_guard lock(m_probeMutex);
        tracks = m_probePlaylistCopy;
        currentIdx = m_probeState.currentTrackIndex;
    }

    std::string out = "[";
    for (std::size_t i = 0; i < tracks.size(); ++i)
    {
        const auto& tr = tracks[i];
        if (i > 0)
            out += ',';
        out += "{\"index\":" + std::to_string(i) +
               ",\"title\":\"" + Core::JsonEscape(tr.displayName) +
               "\",\"path\":\"" + Core::JsonEscape(tr.path) +
               "\",\"is_demo\":" + (tr.isDemo ? "true" : "false") +
               ",\"is_video\":" + ((!tr.isDemo && Core::IsVideoFormat(tr.path)) ? "true" : "false") +
               ",\"is_current\":" + (static_cast<std::int32_t>(i) == currentIdx ? "true" : "false") +
               "}";
    }
    out += "]";
    return out;
}

void PlayerUi::EnqueueProbeCommand(ProbeCommand cmd)
{
    std::lock_guard lock(m_probeMutex);
    m_probeCommands.push_back(std::move(cmd));
}

void PlayerUi::DrainProbeCommands()
{
    std::deque<ProbeCommand> pending;
    {
        std::lock_guard lock(m_probeMutex);
        if (m_probeCommands.empty())
            return;
        pending.swap(m_probeCommands);
    }

    for (const auto& cmd : pending)
    {
        if (cmd.kind <= ProbeCommandKind::Seek)
            m_firstRunAutoplay.Cancel();
        switch (cmd.kind)
        {
        case ProbeCommandKind::PlayIndex:
            if (cmd.index < m_playlist.Tracks().size())
                PlayTrackAt(cmd.index, true, 0.0);
            break;
        case ProbeCommandKind::PlayPath:
            if (!cmd.text.empty())
            {
                const auto& tracks = m_playlist.Tracks();
                std::size_t idx = tracks.size();
                for (std::size_t i = 0; i < tracks.size(); ++i)
                {
                    if (tracks[i].path == cmd.text)
                    {
                        idx = i;
                        break;
                    }
                }
                if (idx == tracks.size())
                {
                    m_playlist.AddFile(cmd.text);
                    m_playlistDirty = true;
                    idx = m_playlist.Tracks().size() - 1;
                }
                PlayTrackAt(idx, true, 0.0);
                ShowToast("Probe play: " + m_playlist.Tracks()[idx].displayName, false, 2.5f);
            }
            break;
        case ProbeCommandKind::Play:
            m_engine.Play();
            break;
        case ProbeCommandKind::Pause:
            m_engine.Pause();
            break;
        case ProbeCommandKind::Stop:
            m_engine.Stop();
            break;
        case ProbeCommandKind::Next:
            PlayNext(false);
            break;
        case ProbeCommandKind::Prev:
            PlayPrev();
            break;
        case ProbeCommandKind::Seek:
            m_engine.SeekSeconds(cmd.seconds);
            break;
        case ProbeCommandKind::SetFullscreen:
            if (cmd.flag < 0)
            {
                ToggleFullscreenStage();
            }
            else if (m_fullscreenStage != (cmd.flag != 0))
            {
                ToggleFullscreenStage();
            }
            break;
        case ProbeCommandKind::ShowMessage:
            if (!cmd.text.empty())
                ShowToast(cmd.text, false, 4.0f);
            break;
        }
    }
}

void PlayerUi::SyncProbeSnapshot()
{
    std::lock_guard lock(m_probeMutex);
    m_probeState.fullscreen = m_fullscreenStage;
    m_probeState.preferVideo = m_preferVideoView;
    m_probeState.visMode = static_cast<std::uint8_t>(m_settings.visMode);
    m_probeState.themeIdx = static_cast<std::uint8_t>(m_settings.themeIdx);
    m_probeState.modalKind = static_cast<std::uint8_t>(m_modal);
    m_probeState.playlistCount = m_playlist.Tracks().size();
    m_probeState.currentTrackIndex = m_playlist.currentIdx
        ? static_cast<std::int32_t>(*m_playlist.currentIdx)
        : -1;
    if (m_probePlaylistCopy.size() != m_playlist.Tracks().size() ||
        (!m_playlist.Tracks().empty() && m_probePlaylistCopy.back().path != m_playlist.Tracks().back().path))
    {
        m_probePlaylistCopy = m_playlist.Tracks();
    }
}

void PlayerUi::LoadPersistence()
{
    const auto local = Platform::Logger::LocalFolderPath();
    if (local.empty())
        return;

    const auto cfgPath = local / "config.ini";
    if (const auto text = Platform::Win32FileSystem::ReadTextFile(cfgPath))
    {
        bool hadMalformed = false;
        m_settings = Core::ParseSettings(*text, &hadMalformed);
        if (hadMalformed)
        {
            Platform::Logger::Warn("config", "config.ini contained malformed entries; preserved valid settings");
            (void)Platform::Win32FileSystem::WriteTextFileAtomic(local / "config.bad.ini", *text);
        }
        Platform::Logger::Info("config", "loaded config.ini (theme=" + std::to_string(m_settings.themeIdx) + ")");
    }

    m_playlist.shuffle = m_settings.shuffle;
    m_playlist.repeat = static_cast<Core::RepeatMode>(m_settings.repeat % 3u);

    if (m_settings.rememberPlaylist)
    {
        const auto plPath = local / "playlist.m3u8";
        if (const auto text = Platform::Win32FileSystem::ReadTextFile(plPath))
        {
            std::size_t skipped = 0;
            const std::size_t loaded = Core::ParseM3u8(
                *text,
                m_playlist,
                [](std::string_view p) { return Platform::Win32FileSystem::FileExists(p); },
                &skipped);
            Platform::Logger::Info(
                "playlist",
                "restored playlist.m3u8 (loaded=" + std::to_string(loaded) +
                " skipped_missing=" + std::to_string(skipped) + ")");
            // Always use clean filename for movie/video entries (ignore previously cached MKV title tags)
            for (Core::Track& tr : m_playlist.Tracks())
            {
                if (!tr.isDemo && Core::IsVideoFormat(tr.path))
                {
                    const std::string cleanName = FilenameStemFromPath(tr.path);
                    if (!cleanName.empty() && tr.displayName != cleanName)
                    {
                        tr.displayName = cleanName;
                        tr.artist.clear();
                        m_playlistDirty = true;
                    }
                }
            }
            if (skipped > 0)
                ShowToast("Skipped " + std::to_string(skipped) + " missing track(s)", true, 4.0f);
        }
    }
}

bool PlayerUi::SaveConfig(bool force)
{
    if (!force && !m_configDirty)
        return true;
    const auto local = Platform::Logger::LocalFolderPath();
    if (local.empty())
        return false;

    const auto snap = m_engine.Snapshot();
    m_settings.shuffle = m_playlist.shuffle;
    m_settings.repeat = static_cast<std::uint8_t>(m_playlist.repeat);
    m_settings.lastTrackIdx = m_playlist.currentIdx ? static_cast<std::int32_t>(*m_playlist.currentIdx) : -1;
    m_settings.lastPosSec = snap.positionSec;
    m_settings.wasPlaying = (snap.state == Audio::PlaybackState::Playing);

    std::string err;
    if (Platform::Win32FileSystem::WriteTextFileAtomic(local / "config.ini", Core::SerializeSettings(m_settings), &err))
    {
        m_configDirty = false;
        return true;
    }
    else
    {
        Platform::Logger::Error("config", "failed saving config.ini: " + err);
        ShowToast("Could not save settings", true);
    }
    return false;
}

void PlayerUi::SavePlaylist(bool force)
{
    if (!m_settings.rememberPlaylist)
        return;
    if (!force && !m_playlistDirty)
        return;
    const auto local = Platform::Logger::LocalFolderPath();
    if (local.empty())
        return;

    std::string err;
    if (Platform::Win32FileSystem::WriteTextFileAtomic(local / "playlist.m3u8", Core::SerializeM3u8(m_playlist), &err))
        m_playlistDirty = false;
    else
        Platform::Logger::Error("playlist", "failed saving playlist.m3u8: " + err);
}

void PlayerUi::FlushPersistenceSync()
{
    SaveConfig(true);
    SavePlaylist(true);
}

void PlayerUi::OnSuspend()
{
    FlushPersistenceSync();
    m_engine.OnSuspend();
}

void PlayerUi::OnResume()
{
    m_engine.OnResume();
}

void PlayerUi::PushSettingsToEngine()
{
    m_settings.balance = 0;
    m_engine.SetVolume(m_settings.volume);
    m_engine.SetBalance(0);
    m_engine.SetMuted(m_settings.muted);
    m_engine.SetEq(m_settings.eqEnabled, m_settings.eqPreset, m_settings.eqPreamp, m_settings.eqBands);
    m_themeChanged = true;
}

void PlayerUi::PlayTrackAt(std::size_t index, bool autoPlay, double startPosSec)
{
    if (index >= m_playlist.Tracks().size())
        return;

    m_firstRunAutoplay.Cancel();
    m_playlist.currentIdx = index;
    m_playlist.selectedIdx = index;
    m_playlistScrollNeeded = true;
    m_pendingSeekTimer = 0.0f;
    const Core::Track& tr = m_playlist.Tracks()[index];
    if (tr.isDemo)
        m_engine.LoadDemo(tr.demoIdx, autoPlay, startPosSec);
    else
        m_engine.LoadFile(tr.path, autoPlay, startPosSec);

    m_configDirty = true;
}

void PlayerUi::PlayNext(bool autoAdvance)
{
    if (const auto next = m_playlist.NextIndex(autoAdvance))
        PlayTrackAt(*next, true, 0.0);
    else if (autoAdvance)
        m_engine.Stop();
}

void PlayerUi::PlayPrev()
{
    const auto snap = m_engine.Snapshot();
    if (snap.positionSec > 3.5 && m_playlist.currentIdx)
    {
        m_engine.SeekSeconds(0.0);
        return;
    }
    if (const auto prev = m_playlist.PrevIndex())
        PlayTrackAt(*prev, true, 0.0);
}

void PlayerUi::SeekByDelta(double deltaSec)
{
    const auto snap = m_engine.Snapshot();
    const double basePos = (m_pendingSeekTimer > 0.0f) ? m_pendingSeekPos : snap.positionSec;
    double target = std::max(0.0, basePos + deltaSec);
    if (snap.durationSec > 0.5)
        target = std::clamp(target, 0.0, std::max(0.0, snap.durationSec - 0.5));
    m_pendingSeekPos = target;
    m_pendingSeekTimer = 0.45f;
    m_engine.SeekSeconds(target);
}

void PlayerUi::TriggerDeckPress(DeckButton btn, float holdSec)
{
    const auto idx = static_cast<std::size_t>(btn);
    if (idx >= m_deckPressDepth.size())
        return;
    m_deckPressDepth[idx] = 1.0f;
    m_deckPressHold[idx] = std::max(m_deckPressHold[idx], holdSec);
}

float PlayerUi::DeckPressDepth(DeckButton btn) const noexcept
{
    const auto idx = static_cast<std::size_t>(btn);
    return idx < m_deckPressDepth.size() ? m_deckPressDepth[idx] : 0.0f;
}

void PlayerUi::UpdateDeckPressAnim(float dt)
{
    for (std::size_t i = 0; i < m_deckPressDepth.size(); ++i)
    {
        if (m_deckPressHold[i] > 0.0f)
        {
            m_deckPressHold[i] = std::max(0.0f, m_deckPressHold[i] - dt);
            m_deckPressDepth[i] = 1.0f;
        }
        else if (m_deckPressDepth[i] > 0.0f)
        {
            m_deckPressDepth[i] = std::max(0.0f, m_deckPressDepth[i] - dt * 7.5f);
        }
    }
}

void PlayerUi::ToggleFullscreenStage()
{
    m_fullscreenStage = !m_fullscreenStage;
    m_fullscreenHudTimer = 3.8f;
    m_stageFlash = 0.85f;
    ShowToast(m_fullscreenStage ? "Fullscreen Cinema ON" : "Fullscreen Cinema OFF", false, 2.2f);
}

void PlayerUi::TriggerVisualizerOsd(std::string text)
{
    m_visOsdText = std::move(text);
    m_visOsdTimer = 2.4f;
}

void PlayerUi::CycleStageView(bool hasVideo, int direction)
{
    const int dir = direction >= 0 ? 1 : -1;
    const int totalVis = static_cast<int>(Core::kVisualizerCount);
    if (hasVideo)
    {
        const int totalSlots = totalVis + 1;
        int slot = m_preferVideoView ? 0 : (static_cast<int>(m_settings.visMode % Core::kVisualizerCount) + 1);
        slot = (slot + totalSlots + dir) % totalSlots;
        if (slot == 0)
        {
            m_preferVideoView = true;
            m_stageFlash = 0.9f;
            TriggerVisualizerOsd("VIDEO");
        }
        else
        {
            m_preferVideoView = false;
            m_settings.visMode = static_cast<std::uint8_t>(slot - 1);
            m_configDirty = true;
            m_stageFlash = 1.0f;
            m_visAutoCycleTimer = 0.0f;
            TriggerVisualizerOsd(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
        }
    }
    else
    {
        m_settings.visMode = static_cast<std::uint8_t>((static_cast<int>(m_settings.visMode % Core::kVisualizerCount) + totalVis + dir) % totalVis);
        m_configDirty = true;
        m_stageFlash = 1.0f;
        m_visAutoCycleTimer = 0.0f;
        TriggerVisualizerOsd(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
    }
}

void PlayerUi::OpenBrowserModal()
{
    m_modal = ModalKind::Browser;
    if (!m_settings.lastBrowserDir.empty() && Platform::Win32FileSystem::DirectoryExists(m_settings.lastBrowserDir))
    {
        m_browserInDrives = false;
        m_browserDir = m_settings.lastBrowserDir;
    }
    else
    {
        m_browserInDrives = true;
        m_browserDir.clear();
    }
    RefreshBrowserDir();
}

void PlayerUi::RefreshBrowserDir()
{
    m_browserSelected = 0;
    m_browserScrollNeeded = true;
    m_browserStatus.clear();
    if (m_browserInDrives)
    {
        m_browserEntries = Platform::Win32FileSystem::ListDrives();
        if (m_browserEntries.empty())
            m_browserStatus = "No accessible storage drives found";
    }
    else
    {
        std::string err;
        m_browserEntries = Platform::Win32FileSystem::ListDirectory(m_browserDir, false, &err);
        if (!err.empty())
            m_browserStatus = err;
    }
}

void PlayerUi::BrowserGoUp()
{
    std::string child = m_browserDir;
    const std::string parent = Core::ParentDirectoryPath(m_browserDir);
    if (parent.empty())
    {
        m_browserInDrives = true;
        m_browserDir.clear();
    }
    else
    {
        m_browserDir = parent;
        m_settings.lastBrowserDir = m_browserDir;
        m_configDirty = true;
    }
    RefreshBrowserDir();

    const auto trimSlash = [](std::string& s) {
        while (!s.empty() && (s.back() == '\\' || s.back() == '/'))
            s.pop_back();
    };
    trimSlash(child);
    for (std::size_t i = 0; i < m_browserEntries.size(); ++i)
    {
        const auto& entry = m_browserEntries[i];
        if (entry.kind != Core::BrowserEntryKind::Dir && entry.kind != Core::BrowserEntryKind::Drive)
            continue;
        std::string path = m_browserInDrives ? entry.pathToken : Core::JoinWindowsPath(m_browserDir, entry.pathToken);
        trimSlash(path);
        if (path == child)
        {
            m_browserSelected = i;
            break;
        }
    }
}

void PlayerUi::EnterBrowserSelected()
{
    if (m_browserSelected >= m_browserEntries.size())
        return;

    const auto entry = m_browserEntries[m_browserSelected];
    switch (entry.kind)
    {
    case Core::BrowserEntryKind::Parent:
        BrowserGoUp();
        break;
    case Core::BrowserEntryKind::Drive:
        m_browserInDrives = false;
        m_browserDir = entry.pathToken;
        m_settings.lastBrowserDir = m_browserDir;
        m_configDirty = true;
        RefreshBrowserDir();
        break;
    case Core::BrowserEntryKind::Dir:
        m_browserInDrives = false;
        m_browserDir = Core::JoinWindowsPath(m_browserDir, entry.pathToken);
        m_settings.lastBrowserDir = m_browserDir;
        m_configDirty = true;
        RefreshBrowserDir();
        break;
    case Core::BrowserEntryKind::File:
    {
        const std::string fullPath = Core::JoinWindowsPath(m_browserDir, entry.pathToken);
        std::size_t targetIdx = 0;
        bool found = false;
        for (std::size_t i = 0; i < m_playlist.Tracks().size(); ++i)
        {
            if (!m_playlist.Tracks()[i].isDemo && m_playlist.Tracks()[i].path == fullPath)
            {
                targetIdx = i;
                found = true;
                break;
            }
        }
        if (!found)
        {
            m_playlist.AddFile(fullPath);
            targetIdx = m_playlist.Tracks().size() - 1;
            m_playlistDirty = true;
        }
        PlayTrackAt(targetIdx, true, 0.0);
        m_modal = ModalKind::None;
        ShowToast("Playing: " + entry.name);
        break;
    }
    }
}

void PlayerUi::AddBrowserSelected()
{
    if (m_browserSelected >= m_browserEntries.size())
        return;

    const auto entry = m_browserEntries[m_browserSelected];
    if (entry.kind == Core::BrowserEntryKind::File)
    {
        const std::string fullPath = Core::JoinWindowsPath(m_browserDir, entry.pathToken);
        if (m_playlist.AddFile(fullPath))
        {
            m_playlistDirty = true;
            ShowToast("Added: " + entry.name);
        }
        else
        {
            ShowToast("Already in playlist: " + entry.name);
        }
        return;
    }

    std::string targetFolder;
    if (entry.kind == Core::BrowserEntryKind::Drive)
        targetFolder = entry.pathToken;
    else if (entry.kind == Core::BrowserEntryKind::Dir)
        targetFolder = Core::JoinWindowsPath(m_browserDir, entry.pathToken);
    else if (!m_browserInDrives)
        targetFolder = m_browserDir;

    if (targetFolder.empty())
        return;

    if (Platform::Win32FileSystem::HasSubdirectories(targetFolder))
    {
        m_pendingRecursiveFolder = targetFolder;
        m_modal = ModalKind::RecursivePrompt;
    }
    else
    {
        CommitFolderScan(targetFolder, false);
    }
}

void PlayerUi::CommitFolderScan(const std::string& folderPath, bool recursive)
{
    const auto scan = Platform::Win32FileSystem::ScanDirectoryForAudio(folderPath, recursive, 4);
    std::size_t added = 0;
    for (const std::string& file : scan.files)
    {
        if (m_playlist.AddFile(file))
            ++added;
    }
    if (added > 0)
        m_playlistDirty = true;

    std::string msg = "Added " + std::to_string(added) + " track(s)";
    if (scan.errorCount > 0)
        msg += " (" + std::to_string(scan.errorCount) + " unreadable)";
    ShowToast(msg, added == 0 && scan.errorCount > 0);
    Platform::Logger::Info("browser", "folder scan \"" + folderPath + "\" recursive=" + (recursive ? "1" : "0") + " -> " + msg);
}

void PlayerUi::HandleGlobalInput(
    const Core::GamepadFrameState& pad,
    const KeyActions& keys,
    const Audio::PlaybackSnapshot& snap,
    float dt)
{
    using Core::GamepadButton;
    using Core::HasButton;
    using Core::HasRepeat;
    using Core::RepeatAction;

    if (keys.toggleDiagnostics)
    {
        m_modal = (m_modal == ModalKind::M0Diagnostics) ? ModalKind::None : ModalKind::M0Diagnostics;
        return;
    }

    // Dedicated transport keys work everywhere; pad buttons belong to whatever window is open.
    if (m_modal != ModalKind::M0Diagnostics)
    {
        const bool padDrivesPlayer = m_modal == ModalKind::None && !m_multiSelectMode;
        if ((padDrivesPlayer && HasButton(pad.pressed, GamepadButton::LeftShoulder)) || keys.prevTrack)
        {
            TriggerDeckPress(DeckButton::Prev);
            PlayPrev();
        }
        if ((padDrivesPlayer && HasButton(pad.pressed, GamepadButton::RightShoulder)) || keys.nextTrack)
        {
            TriggerDeckPress(DeckButton::Next);
            PlayNext(false);
        }
        if ((padDrivesPlayer && HasButton(pad.pressed, GamepadButton::LeftThumbstick)) || keys.mute)
        {
            TriggerDeckPress(DeckButton::Mute);
            m_settings.muted = !m_settings.muted;
            m_engine.SetMuted(m_settings.muted);
            m_configDirty = true;
            ShowToast(m_settings.muted ? "Audio muted" : "Audio unmuted");
        }
    }

    // Quick keyboard toggle for Equalizer overlay
    if (keys.toggleEqOverlay)
    {
        TriggerDeckPress(DeckButton::Eq);
        m_modal = (m_modal == ModalKind::Equalizer) ? ModalKind::None : ModalKind::Equalizer;
        return;
    }

    if (m_modal != ModalKind::None)
        return;

    // 100% Global gamepad & keyboard mapping (no confusing focus regions!)
    const bool up = HasRepeat(pad.repeatTriggers, RepeatAction::Up) || keys.up;
    const bool down = HasRepeat(pad.repeatTriggers, RepeatAction::Down) || keys.down;
    const bool left = HasRepeat(pad.repeatTriggers, RepeatAction::Left) || keys.left;
    const bool right = HasRepeat(pad.repeatTriggers, RepeatAction::Right) || keys.right;
    const bool pressA = HasButton(pad.pressed, GamepadButton::A) || keys.accept;
    const bool pressB = HasButton(pad.pressed, GamepadButton::B) || keys.back;
    const bool pressX = HasButton(pad.pressed, GamepadButton::X) || keys.addSelected;
    const bool pressY = HasButton(pad.pressed, GamepadButton::Y) || keys.openActions;

    // Menu-initiated Playlist Multi-Select Mode (isolated from normal playback UX)
    if (m_multiSelectMode)
    {
        const std::size_t n = m_playlist.Tracks().size();
        if (n == 0)
        {
            m_multiSelectMode = false;
            m_multiSelected.clear();
            return;
        }
        if (m_playlist.selectedIdx >= n)
            m_playlist.selectedIdx = n - 1;

        if (up && m_playlist.selectedIdx > 0)
        {
            --m_playlist.selectedIdx;
            m_playlistScrollNeeded = true;
        }
        if (down && m_playlist.selectedIdx + 1 < n)
        {
            ++m_playlist.selectedIdx;
            m_playlistScrollNeeded = true;
        }
        if (pressA)
        {
            const std::size_t idx = m_playlist.selectedIdx;
            if (m_multiSelected.contains(idx))
                m_multiSelected.erase(idx);
            else
                m_multiSelected.insert(idx);
        }
        if (pressX)
        {
            if (m_multiSelected.size() == n)
            {
                m_multiSelected.clear();
                ShowToast("Selection cleared", false, 1.5f);
            }
            else
            {
                m_multiSelected.clear();
                for (std::size_t i = 0; i < n; ++i)
                    m_multiSelected.insert(i);
                ShowToast("Selected all " + std::to_string(n) + " track(s)", false, 1.5f);
            }
        }
        if (pressY)
        {
            RemoveMultiSelectedTracks();
        }
        if (pressB || HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs)
        {
            m_multiSelectMode = false;
            m_multiSelected.clear();
            ShowToast("Exited multi-select", false, 1.5f);
        }
        return;
    }

    if (HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs)
    {
        DiscoverSkins();
        m_modal = ModalKind::MainMenu;
        m_mainMenuCursor = 0;
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::View) || keys.toggleFullscreen)
    {
        ToggleFullscreenStage();
        return;
    }
    if (keys.cycleTheme)
    {
        CycleThemeOrSkin(1);
    }

    if (keys.openVisPicker)
    {
        OpenVisualizerPicker();
        return;
    }

    // D-Pad Left/Right & V key: switch visualizer (or toggle Video/Visualizers when video is loaded)
    if (left)
        CycleStageView(snap.hasVideo, -1);
    if (right || keys.cycleVis)
        CycleStageView(snap.hasVideo, 1);

    if (keys.selectVis >= 0 && keys.selectVis < static_cast<int>(Core::kVisualizerCount))
    {
        m_preferVideoView = false;
        m_settings.visMode = static_cast<std::uint8_t>(keys.selectVis);
        m_configDirty = true;
        m_stageFlash = 1.0f;
        TriggerVisualizerOsd(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
    }
    if (keys.cycleEqPreset)
    {
        const auto presets = Core::Dsp::EqPresets();
        m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
        m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
        m_settings.eqBands = presets[m_settings.eqPreset].gains;
        PushSettingsToEngine();
        m_configDirty = true;
        ShowToast(std::string("EQ Preset: ") + presets[m_settings.eqPreset].name);
    }

    // D-Pad Up/Down: always scroll the Playlist (or Volume in Fullscreen Cinema)
    if (m_fullscreenStage)
    {
        if (up)
        {
            const int nextVol = std::clamp(static_cast<int>(m_settings.volume) + 5, 0, 100);
            m_settings.volume = static_cast<std::uint32_t>(nextVol);
            m_settings.muted = false;
            m_engine.SetVolume(m_settings.volume);
            m_engine.SetMuted(false);
            m_configDirty = true;
            ShowToast("Volume: " + std::to_string(m_settings.volume) + "%", false, 1.5f);
        }
        if (down)
        {
            const int nextVol = std::clamp(static_cast<int>(m_settings.volume) - 5, 0, 100);
            m_settings.volume = static_cast<std::uint32_t>(nextVol);
            m_engine.SetVolume(m_settings.volume);
            m_configDirty = true;
            ShowToast("Volume: " + std::to_string(m_settings.volume) + "%", false, 1.5f);
        }
    }
    else
    {
        const std::size_t n = m_playlist.Tracks().size();
        if (n > 0)
        {
            if (up && m_playlist.selectedIdx > 0)
            {
                --m_playlist.selectedIdx;
                m_playlistScrollNeeded = true;
            }
            if (down && m_playlist.selectedIdx + 1 < n)
            {
                ++m_playlist.selectedIdx;
                m_playlistScrollNeeded = true;
            }
        }
    }

    // Keyboard O / E shortcuts on PC still open Browser / Equalizer directly (gamepad uses Menu flyout!)
    if (keys.openBrowser)
    {
        OpenBrowserModal();
        return;
    }
    if (keys.toggleEqOverlay)
    {
        m_modal = ModalKind::Equalizer;
        return;
    }
    (void)pressX;
    (void)pressY;

    // B: Exit Fullscreen if in cinema mode, otherwise Stop (sinks Stop button!)
    if (pressB)
    {
        if (m_fullscreenStage)
        {
            ToggleFullscreenStage();
            return;
        }
        TriggerDeckPress(DeckButton::Stop);
        m_engine.Stop();
    }
    if (keys.stopPlayback)
    {
        TriggerDeckPress(DeckButton::Stop);
        m_engine.Stop();
    }

    // A: Play newly highlighted playlist track if different from current, otherwise Play/Pause
    if (pressA)
    {
        if (m_playlist.Tracks().empty())
        {
            ShowToast("Playlist empty — Press Menu to open files");
        }
        else if (!m_fullscreenStage && (!m_playlist.currentIdx || *m_playlist.currentIdx != m_playlist.selectedIdx))
        {
            TriggerDeckPress(DeckButton::Play);
            PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        }
        else
        {
            TriggerDeckPress(snap.state == Audio::PlaybackState::Playing ? DeckButton::Pause : DeckButton::Play);
            m_engine.TogglePlayPause();
        }
    }
    else if (keys.playPause)
    {
        if (!m_playlist.currentIdx && !m_playlist.Tracks().empty())
        {
            TriggerDeckPress(DeckButton::Play);
            PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        }
        else
        {
            TriggerDeckPress(snap.state == Audio::PlaybackState::Playing ? DeckButton::Pause : DeckButton::Play);
            m_engine.TogglePlayPause();
        }
    }

    // Modern progressive LT/RT trigger seek:
    // Tap = crisp base step; Hold = fast continuous repeat with smooth speed ramp over time
    // (and scaled safely for short tracks vs long movies so long-GOP H.264/HEVC stays in sync).
    {
        const bool ltHeld = HasButton(pad.held, GamepadButton::LeftTrigger) || pad.leftTrigger > 0.25f;
        const bool rtHeld = HasButton(pad.held, GamepadButton::RightTrigger) || pad.rightTrigger > 0.25f;
        const bool ltPressed = HasButton(pad.pressed, GamepadButton::LeftTrigger);
        const bool rtPressed = HasButton(pad.pressed, GamepadButton::RightTrigger);

        if (ltHeld != rtHeld)
        {
            const bool forward = rtHeld;
            const double baseStep = static_cast<double>(std::max<std::uint32_t>(5u, m_settings.seekStepSec));
            bool fireStep = (forward ? rtPressed : ltPressed);

            if (fireStep)
            {
                m_triggerHoldSec = 0.0f;
                m_triggerRepeatTimer = 0.28f; // short initial hold threshold
            }
            else
            {
                m_triggerHoldSec += dt;
                m_triggerRepeatTimer -= dt;
                if (m_triggerRepeatTimer <= 0.0f)
                {
                    fireStep = true;
                    // Repeat cadence accelerates smoothly from 0.16s down to 0.10s
                    const float ramp01 = std::clamp((m_triggerHoldSec - 0.28f) / 3.0f, 0.0f, 1.0f);
                    m_triggerRepeatTimer = 0.16f - 0.06f * ramp01;
                }
            }

            if (fireStep)
            {
                double step = baseStep;
                if (m_triggerHoldSec > 0.28f)
                {
                    const double hold = static_cast<double>(m_triggerHoldSec - 0.28f);
                    // Progressive curve: 1x -> 2x -> 4x -> 8x -> 12x as you keep holding
                    const double mult = 1.0 + hold * 1.4 + hold * hold * 0.55;
                    const double maxStep = (snap.durationSec > 600.0)
                        ? 60.0
                        : std::max(baseStep, std::min(30.0, snap.durationSec * 0.08));
                    step = std::clamp(std::round(baseStep * mult), baseStep, maxStep);
                }

                TriggerDeckPress(forward ? DeckButton::FastForward : DeckButton::Rewind, 0.14f);
                SeekByDelta(forward ? step : -step);
            }
        }
        else
        {
            m_triggerHoldSec = 0.0f;
            m_triggerRepeatTimer = 0.0f;
        }
    }

    // Right stick analog Volume (always global! Balance removed per console UX)
    if (pad.connected)
    {
        if (std::abs(pad.rightStickFilteredY) > 0.01f)
        {
            m_volAccum += pad.rightStickFilteredY * 45.0f * dt;
            const int delta = static_cast<int>(m_volAccum);
            if (delta != 0)
            {
                m_volAccum -= static_cast<float>(delta);
                const int nextVol = std::clamp(static_cast<int>(m_settings.volume) + delta, 0, 100);
                if (nextVol != static_cast<int>(m_settings.volume) || m_settings.muted)
                {
                    m_settings.volume = static_cast<std::uint32_t>(nextVol);
                    m_settings.muted = false;
                    m_engine.SetVolume(m_settings.volume);
                    m_engine.SetMuted(false);
                    m_configDirty = true;
                }
            }
        }
    }
}

void PlayerUi::HandleModalInput(const Core::GamepadFrameState& pad, const KeyActions& keys)
{
    if (m_modal == ModalKind::None)
        return;

    using Core::GamepadButton;
    using Core::HasButton;
    using Core::HasRepeat;
    using Core::RepeatAction;

    const bool up = HasRepeat(pad.repeatTriggers, RepeatAction::Up) || keys.up;
    const bool down = HasRepeat(pad.repeatTriggers, RepeatAction::Down) || keys.down;
    const bool left = HasRepeat(pad.repeatTriggers, RepeatAction::Left) || keys.left;
    const bool right = HasRepeat(pad.repeatTriggers, RepeatAction::Right) || keys.right;
    const bool pressA = HasButton(pad.pressed, GamepadButton::A) || keys.accept;
    const bool pressB = HasButton(pad.pressed, GamepadButton::B) || keys.back;
    const bool pressX = HasButton(pad.pressed, GamepadButton::X) || keys.addSelected;
    const bool pressY = HasButton(pad.pressed, GamepadButton::Y);
    const bool pressMenu = HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs;

    switch (m_modal)
    {
    case ModalKind::VisualizerPicker:
        HandleVisualizerPickerInput(pad, keys);
        return;
    case ModalKind::MainMenu:
    {
        const auto snap = m_engine.Snapshot();
        const bool showVideoTracks = snap.hasVideo && !snap.isDemo;
        enum class MainAction : std::uint8_t
        {
            OpenFiles,
            Equalizer,
            AudioTrack,
            Subtitles,
            Theme,
            Visualizer,
            Shuffle,
            Repeat,
            Mute,
            ManagePlaylist,
            Preferences,
            ImportXFiles,
            About,
        };
        std::vector<MainAction> actions;
        actions.push_back(MainAction::OpenFiles);
        actions.push_back(MainAction::ManagePlaylist);
        actions.push_back(MainAction::Equalizer);
        if (showVideoTracks)
        {
            actions.push_back(MainAction::AudioTrack);
            actions.push_back(MainAction::Subtitles);
        }
        actions.push_back(MainAction::Theme);
        actions.push_back(MainAction::Visualizer);
        actions.push_back(MainAction::Shuffle);
        actions.push_back(MainAction::Repeat);
        actions.push_back(MainAction::Mute);
        actions.push_back(MainAction::Preferences);
        actions.push_back(MainAction::ImportXFiles);
        actions.push_back(MainAction::About);

        const int rowCount = static_cast<int>(actions.size());
        if (m_mainMenuCursor >= rowCount)
            m_mainMenuCursor = 0;

        if (pressB || pressMenu)
        {
            SaveConfig(false);
            m_modal = ModalKind::None;
            return;
        }
        if (up) m_mainMenuCursor = (m_mainMenuCursor + rowCount - 1) % rowCount;
        if (down) m_mainMenuCursor = (m_mainMenuCursor + 1) % rowCount;

        const int dir = right ? 1 : (left ? -1 : 0);
        if (pressA || dir != 0)
        {
            switch (actions[static_cast<std::size_t>(m_mainMenuCursor)])
            {
            case MainAction::OpenFiles:
                if (pressA) OpenBrowserModal();
                return;
            case MainAction::Equalizer:
                if (pressA) m_modal = ModalKind::Equalizer;
                return;
            case MainAction::AudioTrack:
                if (dir != 0 && snap.audioTracks.size() > 1)
                {
                    int curIdx = 0;
                    for (std::size_t i = 0; i < snap.audioTracks.size(); ++i)
                    {
                        if (snap.audioTracks[i].streamIndex == snap.activeAudioStreamIndex)
                        {
                            curIdx = static_cast<int>(i);
                            break;
                        }
                    }
                    const int n = static_cast<int>(snap.audioTracks.size());
                    const int nextIdx = (curIdx + n + dir) % n;
                    const auto& target = snap.audioTracks[static_cast<std::size_t>(nextIdx)];
                    m_engine.SelectAudioStream(target.streamIndex);
                    ShowToast("Audio: " + target.displayLabel, false, 2.5f);
                }
                else if (pressA)
                {
                    m_trackMenuCursor = 0;
                    for (std::size_t i = 0; i < snap.audioTracks.size(); ++i)
                    {
                        if (snap.audioTracks[i].streamIndex == snap.activeAudioStreamIndex)
                        {
                            m_trackMenuCursor = static_cast<int>(i);
                            break;
                        }
                    }
                    m_modal = ModalKind::AudioTracks;
                }
                return;
            case MainAction::Subtitles:
                if (pressA)
                {
                    RefreshFolderSubtitles(snap.path, true);
                    m_trackMenuCursor = 0;
                    if (snap.activeSubtitleStreamIndex >= 0)
                    {
                        for (std::size_t i = 0; i < snap.subtitleTracks.size(); ++i)
                        {
                            if (snap.subtitleTracks[i].streamIndex == snap.activeSubtitleStreamIndex)
                            {
                                m_trackMenuCursor = static_cast<int>(i + 1);
                                break;
                            }
                        }
                    }
                    else if (!snap.activeExternalSubtitlePath.empty())
                    {
                        for (std::size_t i = 0; i < m_folderSubFiles.size(); ++i)
                        {
                            if (m_folderSubFiles[i] == snap.activeExternalSubtitlePath)
                            {
                                m_trackMenuCursor = static_cast<int>(1 + snap.subtitleTracks.size() + i);
                                break;
                            }
                        }
                    }
                    m_modal = ModalKind::SubtitleTracks;
                }
                return;
            case MainAction::Theme:
            {
                const int step = dir != 0 ? dir : 1;
                CycleThemeOrSkin(step);
                break;
            }
            case MainAction::Visualizer:
            {
                if (dir != 0)
                    CycleStageView(snap.hasVideo, dir);
                else if (pressA)
                    OpenVisualizerPicker();
                break;
            }
            case MainAction::Shuffle:
                m_playlist.shuffle = !m_playlist.shuffle;
                m_configDirty = true;
                break;
            case MainAction::Repeat:
                m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
                m_configDirty = true;
                break;
            case MainAction::Mute:
                m_settings.muted = !m_settings.muted;
                m_engine.SetMuted(m_settings.muted);
                m_configDirty = true;
                break;
            case MainAction::ManagePlaylist:
                if (pressA)
                {
                    m_modal = ModalKind::PlaylistActions;
                    m_menuCursor = 0;
                }
                return;
            case MainAction::Preferences:
                if (pressA)
                {
                    m_modal = ModalKind::Preferences;
                    m_prefsCursor = 0;
                }
                return;
            case MainAction::ImportXFiles:
                if (pressA) OpenXFilesImport();
                return;
            case MainAction::About:
                if (pressA) OpenAbout();
                return;
            }
        }
        break;
    }

    case ModalKind::AudioTracks:
    {
        if (pressMenu) { m_modal = ModalKind::None; return; }
        if (pressB) { m_modal = ModalKind::MainMenu; return; }
        const auto snap = m_engine.Snapshot();
        const int n = static_cast<int>(snap.audioTracks.size());
        if (n <= 0)
            return;
        if (m_trackMenuCursor >= n) m_trackMenuCursor = 0;
        if (up) m_trackMenuCursor = (m_trackMenuCursor + n - 1) % n;
        if (down) m_trackMenuCursor = (m_trackMenuCursor + 1) % n;
        if (pressA)
        {
            const auto& chosen = snap.audioTracks[static_cast<std::size_t>(m_trackMenuCursor)];
            m_engine.SelectAudioStream(chosen.streamIndex);
            ShowToast("Audio: " + chosen.displayLabel, false, 2.8f);
            m_modal = ModalKind::None;
        }
        break;
    }

    case ModalKind::SubtitleTracks:
    {
        if (pressMenu) { m_modal = ModalKind::None; return; }
        if (pressB) { m_modal = ModalKind::MainMenu; return; }
        const auto snap = m_engine.Snapshot();
        const int embCount = static_cast<int>(snap.subtitleTracks.size());
        const int extCount = static_cast<int>(m_folderSubFiles.size());
        const int total = 1 + embCount + extCount;
        if (m_trackMenuCursor >= total) m_trackMenuCursor = 0;
        if (up) m_trackMenuCursor = (m_trackMenuCursor + total - 1) % total;
        if (down) m_trackMenuCursor = (m_trackMenuCursor + 1) % total;
        if (pressA)
        {
            if (m_trackMenuCursor == 0)
            {
                m_engine.DisableSubtitles();
                ShowToast("Subtitles: OFF", false, 2.0f);
                m_modal = ModalKind::None;
            }
            else if (m_trackMenuCursor <= embCount)
            {
                const auto& sub = snap.subtitleTracks[static_cast<std::size_t>(m_trackMenuCursor - 1)];
                if (!sub.isText)
                {
                    ShowToast("Bitmap subtitles (PGS/VobSub) not supported yet", true, 3.0f);
                }
                else
                {
                    m_engine.SelectEmbeddedSubtitle(sub.streamIndex);
                    ShowToast("Subtitle: " + sub.displayLabel, false, 2.8f);
                    m_modal = ModalKind::None;
                }
            }
            else
            {
                const std::size_t fileIdx = static_cast<std::size_t>(m_trackMenuCursor - 1 - embCount);
                if (fileIdx < m_folderSubFiles.size())
                {
                    const std::string& path = m_folderSubFiles[fileIdx];
                    m_engine.SelectExternalSubtitle(path);
                    ShowToast("Subtitle: " + FilenameStemFromPath(path), false, 2.8f);
                    m_modal = ModalKind::None;
                }
            }
        }
        break;
    }

    case ModalKind::Equalizer:
        if (pressB || pressMenu || pressY)
        {
            SaveConfig(false);
            m_modal = ModalKind::None;
            return;
        }
        if (left) m_eqCursor = (m_eqCursor + 10) % 11;
        if (right) m_eqCursor = (m_eqCursor + 1) % 11;
        if (up || down)
        {
            const float delta = up ? 1.0f : -1.0f;
            if (m_eqCursor == 0)
                m_settings.eqPreamp = std::clamp(m_settings.eqPreamp + delta, -12.0f, 12.0f);
            else
                m_settings.eqBands[static_cast<std::size_t>(m_eqCursor - 1)] =
                    std::clamp(m_settings.eqBands[static_cast<std::size_t>(m_eqCursor - 1)] + delta, -12.0f, 12.0f);
            PushSettingsToEngine();
            m_configDirty = true;
        }
        if (pressA)
        {
            const auto presets = Core::Dsp::EqPresets();
            m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
            m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
            m_settings.eqBands = presets[m_settings.eqPreset].gains;
            PushSettingsToEngine();
            m_configDirty = true;
            ShowToast(std::string("EQ Preset: ") + presets[m_settings.eqPreset].name);
        }
        if (pressX)
        {
            m_settings.eqEnabled = !m_settings.eqEnabled;
            PushSettingsToEngine();
            m_configDirty = true;
            ShowToast(m_settings.eqEnabled ? "Equalizer ON" : "Equalizer BYPASS");
        }
        break;

    case ModalKind::M0Diagnostics:
        if (pressB || pressMenu)
            m_modal = ModalKind::None;
        if (HasButton(pad.pressed, GamepadButton::RightThumbstick) || keys.cycleTheme)
            m_m0Overlay.CyclePalette();
        if (pressY)
            m_m0Overlay.ResetCounters();
        break;

    case ModalKind::Browser:
        if (pressMenu)
        {
            m_modal = ModalKind::None;
            return;
        }
        if (pressB)
        {
            if (m_browserInDrives)
            {
                m_modal = ModalKind::None;
            }
            else
            {
                BrowserGoUp();
            }
            return;
        }
        if (!m_browserEntries.empty())
        {
            if (up && m_browserSelected > 0)
            {
                --m_browserSelected;
                m_browserScrollNeeded = true;
            }
            if (down && m_browserSelected + 1 < m_browserEntries.size())
            {
                ++m_browserSelected;
                m_browserScrollNeeded = true;
            }
            if (HasButton(pad.pressed, GamepadButton::LeftTrigger))
            {
                m_browserSelected = m_browserSelected > 8 ? (m_browserSelected - 8) : 0;
                m_browserScrollNeeded = true;
            }
            if (HasButton(pad.pressed, GamepadButton::RightTrigger))
            {
                m_browserSelected = std::min(m_browserEntries.size() - 1, m_browserSelected + 8);
                m_browserScrollNeeded = true;
            }
            if (pressA) EnterBrowserSelected();
            if (pressX) AddBrowserSelected();
        }
        break;

    case ModalKind::RecursivePrompt:
        if (pressA)
        {
            CommitFolderScan(m_pendingRecursiveFolder, true);
            m_modal = ModalKind::Browser;
        }
        else if (pressX)
        {
            CommitFolderScan(m_pendingRecursiveFolder, false);
            m_modal = ModalKind::Browser;
        }
        else if (pressB || pressMenu)
        {
            m_modal = ModalKind::Browser;
        }
        break;

    case ModalKind::PlaylistActions:
    {
        constexpr int kItemCount = 7;
        if (pressMenu) { m_modal = ModalKind::None; return; }
        if (pressB) { m_modal = ModalKind::MainMenu; return; }
        if (up) m_menuCursor = (m_menuCursor + kItemCount - 1) % kItemCount;
        if (down) m_menuCursor = (m_menuCursor + 1) % kItemCount;
        if (pressA)
            ExecutePlaylistMenuItem(m_menuCursor);
        break;
    }

    case ModalKind::About:
        HandleAboutInput(pad, keys);
        return;

    case ModalKind::XFilesImport:
        if (pressB || pressMenu) { CloseXFilesImport(); return; }
        if (m_importStep == ImportStep::Choose)
        {
            if (up) m_importScope = (m_importScope + 2) % 3;
            if (down) m_importScope = (m_importScope + 1) % 3;
        }
        if (pressA) AdvanceXFilesImport();
        return;

    case ModalKind::Preferences:
    {
        constexpr int kPrefRows = 14;
        if (pressB || pressMenu)
        {
            SaveConfig(true);
            m_modal = ModalKind::None;
            return;
        }
        if (pressX)
        {
            SaveConfig(true);
            ShowToast("Preferences saved");
        }
        if (pressY)
        {
            m_settings.ResetDefaults();
            PushSettingsToEngine();
            m_configDirty = true;
            SaveConfig(true);
            ShowToast("Preferences reset to defaults");
        }
        if (up) m_prefsCursor = (m_prefsCursor + kPrefRows - 1) % kPrefRows;
        if (down) m_prefsCursor = (m_prefsCursor + 1) % kPrefRows;

        const int delta = (pressA || right) ? 1 : (left ? -1 : 0);
        if (delta != 0)
        {
            switch (m_prefsCursor)
            {
            case 0:
                CycleThemeOrSkin(delta);
                break;
            case 1:
                CycleSkinDisplay(delta);
                break;
            case 2:
                if (pressA && !left && !right)
                {
                    OpenVisualizerPicker();
                    return;
                }
                m_settings.visMode = static_cast<std::uint8_t>((static_cast<int>(m_settings.visMode % Core::kVisualizerCount) + static_cast<int>(Core::kVisualizerCount) + delta) % static_cast<int>(Core::kVisualizerCount));
                break;
            case 3:
                m_modal = ModalKind::Equalizer;
                return;
            case 4:
                m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
                break;
            case 5:
                m_playlist.shuffle = !m_playlist.shuffle;
                break;
            case 6: m_settings.showRemaining = !m_settings.showRemaining; break;
            case 7: m_settings.vuPeakHold = !m_settings.vuPeakHold; break;
            case 8: m_settings.marqueeSpeed = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.marqueeSpeed) + delta, 0, 24)); break;
            case 9: m_settings.seekStepSec = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.seekStepSec) + delta, 1, 60)); break;
            case 10: m_settings.autoResume = !m_settings.autoResume; break;
            case 11: m_settings.rememberPosition = !m_settings.rememberPosition; break;
            case 12: m_settings.rememberPlaylist = !m_settings.rememberPlaylist; break;
            case 13:
                m_modal = ModalKind::M0Diagnostics;
                return;
            }
            m_configDirty = true;
        }
        break;
    }

    case ModalKind::None:
        break;
    }
}

void PlayerUi::RenderVisualizerCanvas(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    const VideoSurfaceInfo& video,
    float hudAlpha,
    float scale)
{
    const Theme& theme = ActiveTheme();

    std::string title;
    if (snap.hasVideo)
    {
        if (const Core::Track* cur = m_playlist.CurrentTrack())
            title = cur->displayName;
        else if (!snap.path.empty())
            title = FilenameStemFromPath(snap.path);
    }
    else
    {
        title = snap.title;
        if (title.empty())
        {
            if (const Core::Track* cur = m_playlist.CurrentTrack())
                title = cur->displayName;
        }
    }
    if (title.empty())
        title = "X-AMP";

    std::string subtitle = snap.hasVideo ? std::string{} : snap.artist;
    if (snap.hasVideo && snap.videoWidth > 0 && snap.videoHeight > 0)
    {
        if (!subtitle.empty()) subtitle += "  ·  ";
        subtitle += std::to_string(snap.videoWidth) + "x" + std::to_string(snap.videoHeight);
        if (!snap.videoCodec.empty())
            subtitle += " " + snap.videoCodec;
    }
    else if (!snap.codec.empty())
    {
        if (!subtitle.empty()) subtitle += "  ·  ";
        subtitle += snap.codec;
    }

    const bool showingVideo = snap.hasVideo && m_preferVideoView;
    if (showingVideo)
    {
        // Pure deep cinema black backdrop (zero extra FX/glow overhead during video playback!)
        draw->AddRectFilled(min, max, IM_COL32(4, 6, 9, 255));

        if (video.textureId != 0 && video.width > 0 && video.height > 0)
        {
            const float stageW = std::max(1.0f, max.x - min.x);
            const float stageH = std::max(1.0f, max.y - min.y);
            const float vidAspect = static_cast<float>(video.width) / static_cast<float>(video.height);
            const float stageAspect = stageW / stageH;

            float drawW = stageW;
            float drawH = stageH;
            if (vidAspect > stageAspect)
                drawH = stageW / vidAspect;
            else
                drawW = stageH * vidAspect;

            const ImVec2 vMin{ min.x + (stageW - drawW) * 0.5f, min.y + (stageH - drawH) * 0.5f };
            const ImVec2 vMax{ vMin.x + drawW, vMin.y + drawH };
            draw->AddImage(reinterpret_cast<ImTextureID>(video.textureId), vMin, vMax);
            if (!snap.activeSubtitleText.empty())
                RenderVideoSubtitlesOverlay(draw, vMin, vMax, snap, hudAlpha, scale);
        }
        else
        {
            const char* loadingTxt = "DECODING VIDEO...";
            const ImVec2 lTs = ImGui::CalcTextSize(loadingTxt);
            draw->AddText(
                { (min.x + max.x - lTs.x) * 0.5f, (min.y + max.y - lTs.y) * 0.5f },
                theme.lcdAccent.ToImU32(0.85f),
                loadingTxt);
        }
    }
    else
    {
        // Pure full-bleed wallpaper visualizer stage (zero top button clutter!)
        RenderVisualizerStage(
            draw,
            min,
            max,
            static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount),
            m_engine.Analyzer(),
            m_fx,
            theme,
            m_settings.vuPeakHold,
            title,
            subtitle,
            scale);
    }

    // Subtle luminous sweep flash when switching visualizer or theme
    if (m_stageFlash > 0.01f && !showingVideo)
    {
        const float sweepX = min.x + (1.0f - m_stageFlash) * (max.x - min.x);
        const float sweepW = 140.0f * scale;
        draw->AddRectFilledMultiColor(
            { sweepX - sweepW, min.y }, { sweepX, max.y },
            theme.lcdAccent.ToImU32(0.0f), theme.lcdAccent.ToImU32(m_stageFlash * 0.22f),
            theme.lcdAccent.ToImU32(m_stageFlash * 0.22f), theme.lcdAccent.ToImU32(0.0f));
        draw->AddRectFilled(min, max, theme.textHighlight.ToImU32(m_stageFlash * 0.06f));
    }
    // Milkdrop-style transient visualizer/stage title OSD (fades in smoothly & dissolves away)
    if (m_visOsdAlpha > 0.01f && !m_visOsdText.empty())
    {
        ImGuiIO& io = ImGui::GetIO();
        ImFont* font = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float fontSize = std::max(20.0f, ImGui::GetFontSize() * 1.32f);
        const ImVec2 pos{ min.x + 28.0f * scale, min.y + 22.0f * scale };
        const ImU32 shadowCol = IM_COL32(0, 0, 0, static_cast<int>(190.0f * m_visOsdAlpha));
        const ImU32 textCol = theme.textHighlight.ToImU32(0.92f * m_visOsdAlpha);
        draw->AddText(font, fontSize, { pos.x + 2.0f, pos.y + 2.0f }, shadowCol, m_visOsdText.c_str());
        draw->AddText(font, fontSize, pos, textCol, m_visOsdText.c_str());
    }
    (void)hudAlpha;
}

void PlayerUi::RenderCompactDeck(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool activeChrome = PlayerStaysActive();
    Widgets::DrawRackChassis(draw, min, max, theme, activeChrome, scale);

    const float titleH = 28.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "X-AMP", theme, activeChrome, scale);

    const float pad = 12.0f * scale;
    const float x0 = min.x + pad;
    const float x1 = max.x - pad;
    const float w = std::max(100.0f, x1 - x0);
    float y = min.y + titleH + 9.0f * scale;

    // 1. Marquee LCD banner (full width of right dock)
    const float marqH = 30.0f * scale;
    const ImVec2 marqMin{ x0, y };
    const ImVec2 marqMax{ x1, y + marqH };
    Widgets::DrawSunkenLcd(draw, marqMin, marqMax, theme, false, scale);

    std::string trackBanner;
    if (const Core::Track* cur = m_playlist.CurrentTrack())
    {
        const std::size_t num = m_playlist.currentIdx.value_or(0) + 1;
        trackBanner = std::to_string(num) + ". ";
        if (!snap.hasVideo && !snap.artist.empty())
            trackBanner += snap.artist + " - ";
        trackBanner += (!snap.hasVideo && !snap.title.empty()) ? snap.title : cur->displayName;
        trackBanner += "  [" + snap.codec + "]";
    }
    else
    {
        trackBanner = "X-AMP READY — PRESS A TO PLAY OR MENU TO OPEN";
    }

    draw->PushClipRect({ marqMin.x + 7.0f * scale, marqMin.y + 1.0f }, { marqMax.x - 7.0f * scale, marqMax.y - 1.0f }, true);
    const ImVec2 marqTs = ImGui::CalcTextSize(trackBanner.c_str());
    const float marqAvail = (marqMax.x - marqMin.x) - 14.0f * scale;
    float marqX = marqMin.x + 7.0f * scale;
    if (marqTs.x > marqAvail && m_settings.marqueeSpeed > 0)
    {
        const float cycle = marqTs.x + 48.0f * scale;
        const float offset = std::fmod(m_marqueeOffset, cycle);
        marqX -= offset;
        draw->AddText({ marqX + cycle, marqMin.y + (marqH - marqTs.y) * 0.5f }, theme.lcdFg.ToImU32(1.0f), trackBanner.c_str());
    }
    draw->AddText({ marqX, marqMin.y + (marqH - marqTs.y) * 0.5f }, theme.lcdFg.ToImU32(1.0f), trackBanner.c_str());
    draw->PopClipRect();
    y += marqH + 8.0f * scale;

    // 2. Sunken LCD Clock + Classic Winamp Multi-Bar Vertical Spectrum + Tech readout
    const float lcdH = 110.0f * scale;
    const ImVec2 lcdMin{ x0, y };
    const ImVec2 lcdMax{ x1, y + lcdH };
    Widgets::DrawSunkenLcd(draw, lcdMin, lcdMax, theme, true, scale);

    const bool isPlaying = (snap.state == Audio::PlaybackState::Playing);
    const double effectivePos = (m_pendingSeekTimer > 0.0f) ? m_pendingSeekPos : snap.positionSec;
    const float digitH = 36.0f * scale;
    const ImVec2 iconC{ lcdMin.x + 18.0f * scale, lcdMin.y + 9.0f * scale + digitH * 0.5f };
    const float ir = 7.5f * scale;
    if (isPlaying)
        Widgets::DrawSmoothTriangle(draw, iconC, ir, true, theme.lcdFg.ToImU32(1.0f));
    else if (snap.state == Audio::PlaybackState::Paused)
    {
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir }, { iconC.x - ir * 0.15f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f), 1.0f);
        draw->AddRectFilled({ iconC.x + ir * 0.15f, iconC.y - ir }, { iconC.x + ir * 0.7f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f), 1.0f);
    }
    else
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir * 0.7f }, { iconC.x + ir * 0.7f, iconC.y + ir * 0.7f }, theme.textMuted.ToImU32(1.0f), 1.2f);

    const bool showRem = m_settings.showRemaining && snap.durationSec > 0.0;
    const double displaySec = showRem ? std::max(0.0, snap.durationSec - effectivePos) : effectivePos;
    Widgets::DrawSevenSegTime(
        draw,
        { lcdMin.x + (showRem ? 34.0f : 40.0f) * scale, lcdMin.y + 9.0f * scale },
        digitH,
        displaySec,
        showRem,
        theme);

    // Right side of LCD: tech info (resolution/codec for video, KBPS/KHZ for audio)
    char techTop[48]{};
    if (snap.hasVideo && snap.videoWidth > 0 && snap.videoHeight > 0)
        std::snprintf(techTop, sizeof(techTop), "%ux%u  %s", snap.videoWidth, snap.videoHeight, snap.videoCodec.c_str());
    else
        std::snprintf(techTop, sizeof(techTop), "%u KBPS  %u KHZ",
            snap.bitrateKbps > 0 ? snap.bitrateKbps : 1411u,
            snap.sampleRate / 1000u);
    const ImVec2 ttSz = ImGui::CalcTextSize(techTop);
    draw->AddText({ lcdMax.x - ttSz.x - 10.0f * scale, lcdMin.y + 9.0f * scale }, theme.lcdAccent.ToImU32(0.95f), techTop);

    char techBot[48]{};
    std::snprintf(techBot, sizeof(techBot), "%s  ·  %s",
        snap.channels <= 1 ? "MONO" : "STEREO",
        StateBadge(snap.state));
    const ImVec2 tbSz = ImGui::CalcTextSize(techBot);
    draw->AddText({ lcdMax.x - tbSz.x - 10.0f * scale, lcdMin.y + 28.0f * scale },
        snap.state == Audio::PlaybackState::Error ? theme.vuPeak.ToImU32(1.0f) : theme.lcdFg.ToImU32(0.95f),
        techBot);

    // Full-width classic Winamp vertical multi-bar spectrum analyzer inside the LCD
    const auto& an = m_engine.Analyzer();
    Widgets::DrawMiniSpectrum(
        draw,
        { lcdMin.x + 8.0f * scale, lcdMin.y + 54.0f * scale },
        { lcdMax.x - 8.0f * scale, lcdMax.y - 7.0f * scale },
        an.bars.data(),
        an.barPeaks.data(),
        an.bars.size(),
        24,
        m_settings.vuPeakHold,
        theme,
        scale);
    y += lcdH + 9.0f * scale;

    // 3. Combined Seekbar (left ~76%) + Compact Volume (right <= 1/4 line) — no thumbs!
    const float barH = 20.0f * scale;
    const float sepGap = 12.0f * scale;
    const float volTotalW = std::clamp(std::round(w * 0.22f), 108.0f * scale, w * 0.25f);
    const float seekTotalW = std::max(120.0f * scale, w - volTotalW - sepGap);
    const float seekX1 = x0 + seekTotalW;

    // Left: Seekbar with elapsed / total timestamps
    const float timeW = 48.0f * scale;
    const std::string elStr = FormatMmSs(effectivePos);
    const std::string totStr = snap.durationSec > 0.01 ? FormatMmSs(snap.durationSec) : "--:--";
    draw->AddText({ x0, y + (barH - ImGui::GetTextLineHeight()) * 0.5f }, theme.lcdFg.ToImU32(0.95f), elStr.c_str());
    const ImVec2 totSz = ImGui::CalcTextSize(totStr.c_str());
    draw->AddText({ seekX1 - totSz.x, y + (barH - ImGui::GetTextLineHeight()) * 0.5f }, theme.textMuted.ToImU32(0.95f), totStr.c_str());

    float seek01 = (snap.durationSec > 0.01) ? static_cast<float>(std::clamp(effectivePos / snap.durationSec, 0.0, 1.0)) : 0.0f;
    if (Widgets::HorizontalRackSlider("##SeekBar", { x0 + timeW, y }, { std::max(40.0f, seekTotalW - timeW * 2.0f), barH }, seek01, &seek01, false, false, theme, scale, false))
    {
        if (snap.durationSec > 0.01)
        {
            const double t = static_cast<double>(seek01) * snap.durationSec;
            m_pendingSeekPos = t;
            m_pendingSeekTimer = 0.45f;
            m_engine.SeekSeconds(t);
        }
    }

    // Subtle divider between Seekbar and Volume
    const float divX = std::round(seekX1 + sepGap * 0.5f);
    draw->AddLine({ divX, y + 3.0f * scale }, { divX, y + barH - 3.0f * scale }, theme.bevelHi.ToImU32(0.28f), 1.0f);

    // Right: Compact Speaker icon + LED Volume bar + short readout (<= 1/4 width)
    const float volX0 = x1 - volTotalW;
    float vol01 = m_settings.muted ? 0.0f : static_cast<float>(m_settings.volume) / 100.0f;
    const float spkW = 14.0f * scale;
    Widgets::DrawSpeakerIcon(
        draw,
        { volX0 + spkW * 0.5f, y + barH * 0.5f },
        13.0f * scale,
        m_settings.muted,
        vol01,
        theme.textMuted.ToImU32(0.95f),
        theme.vuPeak.ToImU32(1.0f));

    char volPct[12]{};
    if (m_settings.muted) std::snprintf(volPct, sizeof(volPct), "OFF");
    else std::snprintf(volPct, sizeof(volPct), "%u%%", m_settings.volume);
    const ImVec2 vpSz = ImGui::CalcTextSize(volPct);
    const float vpW = std::max(30.0f * scale, vpSz.x + 2.0f * scale);
    draw->AddText(
        { x1 - vpSz.x, y + (barH - ImGui::GetTextLineHeight()) * 0.5f },
        m_settings.muted ? theme.vuPeak.ToImU32(1.0f) : theme.textMuted.ToImU32(0.92f),
        volPct);

    const float vBarX = volX0 + spkW + 5.0f * scale;
    const float vBarW = std::max(28.0f * scale, (x1 - vpW - 4.0f * scale) - vBarX);
    if (Widgets::HorizontalRackSlider("##VolSlider", { vBarX, y }, { vBarW, barH }, vol01, &vol01, true, false, theme, scale, false))
    {
        m_settings.volume = static_cast<std::uint32_t>(std::lround(vol01 * 100.0f));
        m_settings.muted = false;
        m_engine.SetVolume(m_settings.volume);
        m_engine.SetMuted(false);
        m_configDirty = true;
    }
    y += barH + 9.0f * scale;

    // 5. Classic Winamp Tactile Transport Row (7 pure playback buttons: |< << > || [] >> >|)
    const float rowGap = 7.0f * scale;
    const float statusH = 20.0f * scale;
    const float transH = std::clamp(((max.y - pad) - y) - statusH - rowGap, 32.0f * scale, 38.0f * scale);
    const float transY = y;
    const float btnGap = 4.0f * scale;
    const float btnW = (w - btnGap * 6.0f) / 7.0f;

    float bx = x0;
    if (Widgets::TransportButton("##TrPrev", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Prev, false, theme, scale, DeckPressDepth(DeckButton::Prev)))
    {
        TriggerDeckPress(DeckButton::Prev);
        PlayPrev();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrRew", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Rewind, false, theme, scale, DeckPressDepth(DeckButton::Rewind)))
    {
        TriggerDeckPress(DeckButton::Rewind);
        SeekByDelta(-static_cast<double>(m_settings.seekStepSec));
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrPlay", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Play, isPlaying, theme, scale, DeckPressDepth(DeckButton::Play)))
    {
        TriggerDeckPress(DeckButton::Play);
        if (!m_playlist.currentIdx && !m_playlist.Tracks().empty()) PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        else m_engine.Play();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrPause", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Pause, snap.state == Audio::PlaybackState::Paused, theme, scale, DeckPressDepth(DeckButton::Pause)))
    {
        TriggerDeckPress(DeckButton::Pause);
        m_engine.TogglePlayPause();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrStop", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Stop, snap.state == Audio::PlaybackState::Stopped, theme, scale, DeckPressDepth(DeckButton::Stop)))
    {
        TriggerDeckPress(DeckButton::Stop);
        m_engine.Stop();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrFf", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::FastForward, false, theme, scale, DeckPressDepth(DeckButton::FastForward)))
    {
        TriggerDeckPress(DeckButton::FastForward);
        SeekByDelta(static_cast<double>(m_settings.seekStepSec));
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##TrNext", { bx, transY }, { x1 - bx, transH }, Widgets::TransportIcon::Next, false, theme, scale, DeckPressDepth(DeckButton::Next)))
    {
        TriggerDeckPress(DeckButton::Next);
        PlayNext(false);
    }

    // 6. Passive LED status indicators (EQ · SHUFFLE · REPEAT · MUTE — toggled via Menu flyout!)
    const float swY = transY + transH + rowGap;
    const float swGap = 6.0f * scale;
    const float swW = (w - swGap * 3.0f) / 4.0f;

    Widgets::DrawLedStatusPill(draw, { x0, swY }, { x0 + swW, swY + statusH }, "EQ", m_settings.eqEnabled, theme, scale);
    Widgets::DrawLedStatusPill(draw, { x0 + (swW + swGap) * 1.0f, swY }, { x0 + (swW + swGap) * 1.0f + swW, swY + statusH }, "SHUF", m_playlist.shuffle, theme, scale);
    Widgets::DrawLedStatusPill(draw, { x0 + (swW + swGap) * 2.0f, swY }, { x0 + (swW + swGap) * 2.0f + swW, swY + statusH }, Core::RepeatModeLabel(m_playlist.repeat), m_playlist.repeat != Core::RepeatMode::Off, theme, scale);
    Widgets::DrawLedStatusPill(draw, { x0 + (swW + swGap) * 3.0f, swY }, { x1, swY + statusH }, m_settings.muted ? "MUTED" : "MUTE", m_settings.muted, theme, scale);
}

void PlayerUi::RenderPlaylistDock(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool activeChrome = PlayerStaysActive();

    const float pad = 12.0f * scale;
    const float footerH = 30.0f * scale;
    ImVec2 listMin{};
    ImVec2 listMax{};
    const bool winampSkinned = DrawWinampPlaylistChrome(draw, min, max, WinampScale(scale), listMin, listMax);
    if (!winampSkinned)
    {
        Widgets::DrawRackChassis(draw, min, max, theme, activeChrome, scale);

        const float titleH = 28.0f * scale;
        std::string plTitle = "PLAYLIST";
        if (m_multiSelectMode)
            plTitle = "PLAYLIST  ·  SELECT (" + std::to_string(m_multiSelected.size()) + ")";
        Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, plTitle.c_str(), theme, activeChrome || m_multiSelectMode, scale);

        listMin = { min.x + pad, min.y + titleH + 8.0f * scale };
        listMax = { max.x - pad, max.y - pad - footerH - 8.0f * scale };
        Widgets::DrawSunkenLcd(draw, listMin, listMax, theme, false, scale);
    }

    ImGui::SetCursorScreenPos({ listMin.x + 4.0f, listMin.y + 4.0f });
    if (ImGui::BeginChild("##PlaylistScroll", { std::max(40.0f, listMax.x - listMin.x - 8.0f), std::max(40.0f, listMax.y - listMin.y - 8.0f) }, false))
    {
        const bool compact = winampSkinned && m_settings.skinScalePct < 200u;
        const bool tiny = compact && m_settings.skinScalePct <= 100u;
        if (compact)
            ImGui::SetWindowFontScale(tiny ? 0.66f : 0.80f);
        const auto& tracks = m_playlist.Tracks();
        if (tracks.empty())
        {
            ImGui::TextColored(theme.textMuted.ToImU32(1.0f) ? theme.textMuted.ToImVec4(1.0f) : ImVec4(1,1,1,1), "Playlist empty. Press Menu to open files.");
        }
        else
        {
            const float rowH = tiny ? std::max(16.0f, 19.0f * scale) : compact ? std::max(20.0f, 24.0f * scale) : std::max(26.0f, 30.0f * scale);
            const float itemStep = rowH + ImGui::GetStyle().ItemSpacing.y;

            // Automatic scroll whenever the selected playlist row changes via gamepad/keyboard/auto-advance!
            if (m_playlistScrollNeeded)
            {
                m_playlistScrollNeeded = false;
                const float itemTop = static_cast<float>(m_playlist.selectedIdx) * itemStep;
                const float itemBot = itemTop + rowH;
                const float scrollY = ImGui::GetScrollY();
                const float viewH = ImGui::GetWindowHeight();
                if (itemTop < scrollY + rowH * 0.5f)
                    ImGui::SetScrollY(std::max(0.0f, itemTop - rowH * 0.5f));
                else if (itemBot > scrollY + viewH - rowH * 0.5f)
                    ImGui::SetScrollY(std::max(0.0f, itemBot - viewH + rowH * 0.5f));
            }

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(tracks.size()), itemStep);
            while (clipper.Step())
            {
                for (int idx = clipper.DisplayStart; idx < clipper.DisplayEnd; ++idx)
                {
                    const std::size_t i = static_cast<std::size_t>(idx);
                    const Core::Track& tr = tracks[i];
                    const bool isPlayingRow = m_playlist.currentIdx && (*m_playlist.currentIdx == i);
                    const bool isSelected = (m_playlist.selectedIdx == i);
                    const bool isChecked = m_multiSelectMode && m_multiSelected.contains(i);

                    const ImVec2 rPos = ImGui::GetCursorScreenPos();
                    const float rW = ImGui::GetContentRegionAvail().x;
                    char btnId[32]{};
                    std::snprintf(btnId, sizeof(btnId), "##PlRow%zu", i);
                    if (ImGui::InvisibleButton(btnId, { std::max(40.0f, rW), rowH }))
                    {
                        m_playlist.selectedIdx = i;
                        if (m_multiSelectMode)
                        {
                            if (m_multiSelected.contains(i)) m_multiSelected.erase(i);
                            else m_multiSelected.insert(i);
                        }
                    }
                    if (!m_multiSelectMode && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
                        PlayTrackAt(i, true, 0.0);

                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    if (isChecked)
                    {
                        dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH }, theme.lcdAccent.ToImU32(isSelected ? 0.28f : 0.14f), 2.0f);
                    }
                    if (isSelected)
                    {
                        dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH }, theme.selBg.ToImU32(isChecked ? 0.72f : 1.0f), 2.0f);
                        dl->AddRectFilled(rPos, { rPos.x + 3.0f * scale, rPos.y + rowH }, theme.lcdAccent.ToImU32(1.0f));
                    }

                    const ImU32 fg = isPlayingRow
                        ? theme.playingFg.ToImU32(1.0f)
                        : (isSelected ? theme.selFg.ToImU32(1.0f) : theme.lcdFg.ToImU32(0.92f));

                    // Skins choose their own list background, so derive secondary text from the row colour.
                    const ImU32 metaCol = winampSkinned
                        ? ((fg & ~IM_COL32_A_MASK) | (static_cast<ImU32>(isPlayingRow || isSelected ? 220 : 165) << IM_COL32_A_SHIFT))
                        : (isPlayingRow ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f));

                    const std::string durStr = tr.durationSec > 0.0 ? FormatMmSs(tr.durationSec) : "--:--";
                    const std::string rightText = tiny ? durStr : "[" + tr.codec + "] " + durStr;
                    const ImVec2 rTs = ImGui::CalcTextSize(rightText.c_str());

                    char leftText[256]{};
                    std::snprintf(leftText, sizeof(leftText), "%2zu. %s", i + 1, tr.displayName.c_str());

                    float textStartX = rPos.x + 8.0f * scale;
                    const float cy = std::round(rPos.y + rowH * 0.5f);
                    if (m_multiSelectMode)
                    {
                        // Crisp vector checkbox for menu-initiated multi-select mode
                        const float cbSz = std::round(13.0f * scale);
                        const ImVec2 cbMin{ std::round(textStartX + 1.0f * scale), std::round(cy - cbSz * 0.5f) };
                        const ImVec2 cbMax{ cbMin.x + cbSz, cbMin.y + cbSz };
                        if (isChecked)
                        {
                            dl->AddRectFilled(cbMin, cbMax, theme.lcdAccent.ToImU32(1.0f), 2.5f * scale);
                            const ImU32 chkCol = theme.lcdBg.ToImU32(1.0f);
                            dl->AddLine(
                                { cbMin.x + cbSz * 0.22f, cbMin.y + cbSz * 0.54f },
                                { cbMin.x + cbSz * 0.44f, cbMin.y + cbSz * 0.76f },
                                chkCol,
                                std::max(1.8f, 1.8f * scale));
                            dl->AddLine(
                                { cbMin.x + cbSz * 0.44f, cbMin.y + cbSz * 0.76f },
                                { cbMin.x + cbSz * 0.80f, cbMin.y + cbSz * 0.26f },
                                chkCol,
                                std::max(1.8f, 1.8f * scale));
                        }
                        else
                        {
                            dl->AddRect(cbMin, cbMax, metaCol, 2.5f * scale, 0, 1.3f);
                        }
                        textStartX += 20.0f * scale;
                    }
                    else
                    {
                        if (isPlayingRow)
                        {
                            // Smooth filleted play glyph for the currently active track (zero sawtooth!)
                            const float pr = 5.6f * scale;
                            const ImU32 glyphCol = (snap.state == Audio::PlaybackState::Playing)
                                ? theme.lcdFg.ToImU32(1.0f)
                                : theme.lcdAccent.ToImU32(0.92f);
                            Widgets::DrawSmoothTriangle(dl, { textStartX + 6.5f * scale, cy }, pr, true, glyphCol);
                        }
                        textStartX += 18.0f * scale;
                    }

                    dl->PushClipRect(rPos, { rPos.x + std::max(20.0f, rW - rTs.x - 12.0f * scale), rPos.y + rowH }, true);
                    dl->AddText({ textStartX, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f }, fg, leftText);
                    dl->PopClipRect();

                    dl->AddText(
                        { rPos.x + rW - rTs.x - 6.0f * scale, rPos.y + (rowH - rTs.y) * 0.5f },
                        metaCol,
                        rightText.c_str());
                }
            }
        }
    }
    ImGui::EndChild();

    // Gamepad-centric obsidian status footer (native theme only; Winamp skins use pledit.bmp bottom bar!)
    if (winampSkinned)
        return;

    const float fY = listMax.y + 8.0f * scale;
    const ImVec2 footMin{ min.x + pad, fY };
    const ImVec2 footMax{ max.x - pad, fY + footerH };
    Widgets::DrawSunkenLcd(draw, footMin, footMax, theme, false, scale);

    char modeBuf[64]{};
    if (m_multiSelectMode)
    {
        std::snprintf(modeBuf, sizeof(modeBuf), "%zu SELECTED  ·  Y TO REMOVE", m_multiSelected.size());
    }
    else
    {
        std::snprintf(
            modeBuf,
            sizeof(modeBuf),
            "%s  ·  %s",
            m_playlist.shuffle ? "SHUFFLE ON" : "LINEAR",
            Core::RepeatModeLabel(m_playlist.repeat));
    }
    draw->AddText(
        { footMin.x + 10.0f * scale, fY + (footerH - ImGui::GetTextLineHeight()) * 0.5f },
        (m_multiSelectMode || m_playlist.shuffle) ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f),
        modeBuf);

    char timeBuf[64]{};
    std::snprintf(timeBuf, sizeof(timeBuf), "%zu TRACKS  |  %s / %s",
        m_playlist.Tracks().size(),
        FormatMmSs(snap.positionSec).c_str(),
        FormatMmSs(m_playlist.TotalDuration()).c_str());
    const ImVec2 tTs = ImGui::CalcTextSize(timeBuf);
    draw->AddText(
        { footMax.x - tTs.x - 10.0f * scale, fY + (footerH - tTs.y) * 0.5f },
        theme.lcdFg.ToImU32(1.0f),
        timeBuf);
}

void PlayerUi::RenderEqualizerOverlay(std::uint32_t width, std::uint32_t height, float scale)
{
    if (m_activeSkin && m_activeSkinTextureId != 0 &&
        m_activeSkin->Sheet(Core::SkinSheet::EqMain).width >= 275 &&
        m_activeSkin->Sheet(Core::SkinSheet::EqMain).height >= 293)
    {
        RenderWinampEqualizerOverlay(width, height, scale);
        return;
    }
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);
    const float slideY = (1.0f - ease) * 24.0f * scale;
    const ImVec2 size{ std::clamp(w * 0.64f, 640.0f * scale, 1080.0f * scale), std::clamp(h * 0.56f, 360.0f * scale, 540.0f * scale) };
    const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.48f + slideY };

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##EqOverlayModal", nullptr, flags))
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 max{ pos.x + size.x, pos.y + size.y };
        Widgets::DrawRackChassis(draw, pos, max, theme, true, scale);

        const float titleH = 34.0f * scale;
        Widgets::DrawWinampTitleBar(draw, pos, { max.x, pos.y + titleH }, "EQUALIZER", theme, true, scale);

        const float pad = 18.0f * scale;
        const float topY = pos.y + titleH + 14.0f * scale;
        const float ctrlH = 52.0f * scale;

        const float onW = 92.0f * scale;
        if (Widgets::LedToggleButton("##EqModalOn", { pos.x + pad, topY }, { onW, ctrlH }, m_settings.eqEnabled ? "EQ ON" : "BYPASS", m_settings.eqEnabled, theme, scale))
        {
            m_settings.eqEnabled = !m_settings.eqEnabled;
            PushSettingsToEngine();
            m_configDirty = true;
        }

        const float preBtnW = 128.0f * scale;
        const auto presets = Core::Dsp::EqPresets();
        if (Widgets::LedToggleButton("##EqModalPreset", { max.x - pad - preBtnW, topY }, { preBtnW, ctrlH }, "PRESETS", true, theme, scale))
        {
            m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
            m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
            m_settings.eqBands = presets[m_settings.eqPreset].gains;
            PushSettingsToEngine();
            m_configDirty = true;
        }

        // Recessed live EQ response curve LCD
        const ImVec2 curveMin{ pos.x + pad + onW + 14.0f * scale, topY };
        const ImVec2 curveMax{ max.x - pad - preBtnW - 14.0f * scale, topY + ctrlH };
        Widgets::DrawSunkenLcd(draw, curveMin, curveMax, theme, true, scale);

        const auto eqPreview = m_engine.EqCurvePreview();
        const float midY = (curveMin.y + curveMax.y) * 0.5f;
        draw->AddLine({ curveMin.x + 2.0f, midY }, { curveMax.x - 2.0f, midY }, theme.lcdGrid.ToImU32(1.0f), 1.0f);

        const int steps = 72;
        const float cw = std::max(1.0f, curveMax.x - curveMin.x - 8.0f);
        const float ch = std::max(1.0f, (curveMax.y - curveMin.y) * 0.44f);
        const float logMin = std::log(40.0f);
        const float logMax = std::log(18000.0f);
        ImVec2 prevPt{};
        for (int i = 0; i <= steps; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float freq = std::exp(logMin + (logMax - logMin) * t);
            const float db = eqPreview.EvaluateCurveDb(freq);
            const ImVec2 pt{
                curveMin.x + 4.0f + t * cw,
                std::clamp(midY - (db / 14.0f) * ch, curveMin.y + 3.0f, curveMax.y - 3.0f)
            };
            if (i > 0)
            {
                draw->AddLine(prevPt, pt, m_settings.eqEnabled ? theme.lcdAccent.ToImU32(0.32f) : theme.textMuted.ToImU32(0.2f), 5.0f * scale);
                draw->AddLine(prevPt, pt, m_settings.eqEnabled ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.6f), 2.2f);
            }
            prevPt = pt;
        }

        const char* presetLabel = eqPreview.IsCustomPreset() ? "Custom" : presets[m_settings.eqPreset % presets.size()].name;
        draw->AddText({ curveMin.x + 8.0f * scale, curveMin.y + 4.0f * scale }, theme.textHighlight.ToImU32(0.95f), presetLabel);

        // PRE + 10 vertical faders
        const float faderY0 = topY + ctrlH + 16.0f * scale;
        const float faderH = std::max(120.0f, (max.y - pad) - faderY0);
        const float availW = (max.x - pos.x) - pad * 2.0f;
        const float preGap = 24.0f * scale;
        const float colW = (availW - preGap) / 11.0f;

        float preamp = m_settings.eqPreamp;
        if (Widgets::VerticalEqFader(
                "##EqOvPre",
                { pos.x + pad, faderY0 },
                { colW, faderH },
                preamp,
                &preamp,
                m_eqCursor == 0,
                m_settings.eqEnabled,
                "PRE",
                theme,
                scale))
        {
            m_settings.eqPreamp = preamp;
            PushSettingsToEngine();
            m_configDirty = true;
        }

        for (std::size_t i = 0; i < Core::Dsp::kNumEqBands; ++i)
        {
            char id[24]{};
            std::snprintf(id, sizeof(id), "##EqOvBand%zu", i);
            const float x = pos.x + pad + colW + preGap + static_cast<float>(i) * colW;
            float gain = m_settings.eqBands[i];
            if (Widgets::VerticalEqFader(
                    id,
                    { x, faderY0 },
                    { colW, faderH },
                    gain,
                    &gain,
                    m_eqCursor == static_cast<int>(i + 1),
                    m_settings.eqEnabled,
                    Core::Dsp::kEqLabels[i],
                    theme,
                    scale))
            {
                m_settings.eqBands[i] = gain;
                PushSettingsToEngine();
                m_configDirty = true;
            }
        }
    }
    ImGui::End();
}

void PlayerUi::RenderFullscreenPlaybackOsd(
    ImDrawList* draw,
    std::uint32_t width,
    std::uint32_t height,
    const Audio::PlaybackSnapshot& snap,
    float hudAlpha,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float ease = 1.0f - (1.0f - hudAlpha) * (1.0f - hudAlpha);

    const float osdW = std::min(w - 72.0f * scale, 1340.0f * scale);
    const float osdH = 148.0f * scale;
    const float bottomMargin = 26.0f * scale;
    const float slideDown = (1.0f - ease) * (osdH + bottomMargin + 20.0f * scale);

    const float xMin = (w - osdW) * 0.5f;
    const float yMin = h - osdH - bottomMargin + slideDown;
    const ImVec2 pMin{ xMin, yMin };
    const ImVec2 pMax{ xMin + osdW, yMin + osdH };

    // Soft cinema bottom scrim behind the OSD so controls stay legible over bright scenes
    draw->AddRectFilledMultiColor(
        { 0.0f, yMin - 56.0f * scale },
        { w, h + slideDown },
        IM_COL32(4, 6, 10, 0),
        IM_COL32(4, 6, 10, 0),
        IM_COL32(4, 6, 10, static_cast<int>(190.0f * ease)),
        IM_COL32(4, 6, 10, static_cast<int>(190.0f * ease)));

    // Floating Winamp obsidian cinema glass chassis
    draw->AddRectFilled(pMin, pMax, theme.lcdBg.ToImU32(0.90f), 8.0f * scale);
    draw->AddRect(pMin, pMax, theme.bevelHi.ToImU32(0.70f), 8.0f * scale, 0, 1.5f * scale);
    draw->AddLine(
        { pMin.x + 14.0f * scale, pMin.y + 1.0f },
        { pMax.x - 14.0f * scale, pMin.y + 1.0f },
        theme.lcdAccent.ToImU32(0.85f),
        2.0f * scale);

    const float padX = 20.0f * scale;
    const float padY = 14.0f * scale;
    const float ix0 = pMin.x + padX;
    const float ix1 = pMax.x - padX;
    const float iw = ix1 - ix0;
    float y = pMin.y + padY;

    // Row 1: Title (left) + Format / State pill (right)
    std::string title;
    if (snap.hasVideo)
    {
        if (const Core::Track* cur = m_playlist.CurrentTrack())
            title = cur->displayName;
        else if (!snap.path.empty())
            title = FilenameStemFromPath(snap.path);
    }
    else
    {
        title = snap.title;
        if (title.empty())
        {
            if (const Core::Track* cur = m_playlist.CurrentTrack())
                title = cur->displayName;
        }
        if (!snap.artist.empty())
            title = snap.artist + "  —  " + title;
    }
    if (title.empty())
        title = "X-AMP";

    char badgeBuf[80]{};
    if (snap.hasVideo && snap.videoWidth > 0 && snap.videoHeight > 0)
        std::snprintf(badgeBuf, sizeof(badgeBuf), "%ux%u %s  ·  %s", snap.videoWidth, snap.videoHeight, snap.videoCodec.c_str(), StateBadge(snap.state));
    else
        std::snprintf(badgeBuf, sizeof(badgeBuf), "%s  ·  %u KHZ  ·  %s", snap.codec.c_str(), snap.sampleRate / 1000u, StateBadge(snap.state));
    const ImVec2 bTs = ImGui::CalcTextSize(badgeBuf);
    const float badgePillW = bTs.x + 20.0f * scale;
    const float badgePillH = 26.0f * scale;
    const ImVec2 bMin{ ix1 - badgePillW, y };
    const ImVec2 bMax{ ix1, y + badgePillH };
    draw->AddRectFilled(bMin, bMax, theme.chassisAlt.ToImU32(0.95f), 4.0f * scale);
    draw->AddRect(bMin, bMax, theme.lcdAccent.ToImU32(0.65f), 4.0f * scale, 0, 1.0f);
    draw->AddText(
        { bMin.x + 10.0f * scale, bMin.y + (badgePillH - bTs.y) * 0.5f },
        snap.state == Audio::PlaybackState::Playing ? theme.lcdFg.ToImU32(1.0f) : theme.lcdAccent.ToImU32(1.0f),
        badgeBuf);

    // Status icon + Title clipped cleanly before badge
    const bool isPlaying = (snap.state == Audio::PlaybackState::Playing);
    const double effectivePos = (m_pendingSeekTimer > 0.0f) ? m_pendingSeekPos : snap.positionSec;
    const float icY = y + badgePillH * 0.5f;
    const float icR = 6.5f * scale;
    if (isPlaying)
        Widgets::DrawSmoothTriangle(draw, { ix0 + 7.5f * scale, icY }, icR, true, theme.lcdFg.ToImU32(1.0f));
    else if (snap.state == Audio::PlaybackState::Paused)
    {
        draw->AddRectFilled({ ix0 + 2.0f * scale, icY - icR }, { ix0 + 5.5f * scale, icY + icR }, theme.lcdAccent.ToImU32(1.0f), 1.0f);
        draw->AddRectFilled({ ix0 + 8.5f * scale, icY - icR }, { ix0 + 12.0f * scale, icY + icR }, theme.lcdAccent.ToImU32(1.0f), 1.0f);
    }
    else
        draw->AddRectFilled({ ix0 + 2.0f * scale, icY - icR * 0.8f }, { ix0 + 2.0f * scale + icR * 1.6f, icY + icR * 0.8f }, theme.textMuted.ToImU32(1.0f), 1.2f);

    const float titleX = ix0 + 22.0f * scale;
    draw->PushClipRect({ titleX, y }, { bMin.x - 16.0f * scale, y + badgePillH + 4.0f * scale }, true);
    draw->AddText({ titleX, y + (badgePillH - ImGui::GetTextLineHeight()) * 0.5f }, theme.textHighlight.ToImU32(1.0f), title.c_str());
    draw->PopClipRect();
    y += badgePillH + 12.0f * scale;

    // Row 2: Full-width visual Seek progress bar (no thumb!) + elapsed / total time
    const float seekH = 22.0f * scale;
    const float timeW = 64.0f * scale;
    const std::string elStr = FormatMmSs(effectivePos);
    const std::string totStr = snap.durationSec > 0.01 ? FormatMmSs(snap.durationSec) : "--:--";
    draw->AddText({ ix0, y + (seekH - ImGui::GetTextLineHeight()) * 0.5f }, theme.lcdFg.ToImU32(1.0f), elStr.c_str());
    const ImVec2 totSz = ImGui::CalcTextSize(totStr.c_str());
    draw->AddText({ ix1 - totSz.x, y + (seekH - ImGui::GetTextLineHeight()) * 0.5f }, theme.textMuted.ToImU32(1.0f), totStr.c_str());

    float seek01 = (snap.durationSec > 0.01) ? static_cast<float>(std::clamp(effectivePos / snap.durationSec, 0.0, 1.0)) : 0.0f;
    if (Widgets::HorizontalRackSlider("##FsOsdSeek", { ix0 + timeW, y }, { std::max(80.0f, iw - timeW * 2.0f), seekH }, seek01, &seek01, false, false, theme, scale, false))
    {
        if (snap.durationSec > 0.01)
        {
            const double t = static_cast<double>(seek01) * snap.durationSec;
            m_pendingSeekPos = t;
            m_pendingSeekTimer = 0.45f;
            m_engine.SeekSeconds(t);
        }
    }
    y += seekH + 14.0f * scale;

    // Row 3: Tactile Winamp Transport buttons (left) + Visual Volume LED bar (middle) + Gamepad hints (right)
    const float transH = 38.0f * scale;
    const float btnW = 46.0f * scale;
    const float btnGap = 5.0f * scale;
    float bx = ix0;
    if (Widgets::TransportButton("##FsPrev", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Prev, false, theme, scale, DeckPressDepth(DeckButton::Prev)))
    {
        TriggerDeckPress(DeckButton::Prev);
        PlayPrev();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsRew", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Rewind, false, theme, scale, DeckPressDepth(DeckButton::Rewind)))
    {
        TriggerDeckPress(DeckButton::Rewind);
        SeekByDelta(-static_cast<double>(m_settings.seekStepSec));
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsPlay", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Play, isPlaying, theme, scale, DeckPressDepth(DeckButton::Play)))
    {
        TriggerDeckPress(DeckButton::Play);
        if (!m_playlist.currentIdx && !m_playlist.Tracks().empty()) PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        else m_engine.Play();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsPause", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Pause, snap.state == Audio::PlaybackState::Paused, theme, scale, DeckPressDepth(DeckButton::Pause)))
    {
        TriggerDeckPress(DeckButton::Pause);
        m_engine.TogglePlayPause();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsStop", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Stop, snap.state == Audio::PlaybackState::Stopped, theme, scale, DeckPressDepth(DeckButton::Stop)))
    {
        TriggerDeckPress(DeckButton::Stop);
        m_engine.Stop();
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsFf", { bx, y }, { btnW, transH }, Widgets::TransportIcon::FastForward, false, theme, scale, DeckPressDepth(DeckButton::FastForward)))
    {
        TriggerDeckPress(DeckButton::FastForward);
        SeekByDelta(static_cast<double>(m_settings.seekStepSec));
    }
    bx += btnW + btnGap;
    if (Widgets::TransportButton("##FsNext", { bx, y }, { btnW, transH }, Widgets::TransportIcon::Next, false, theme, scale, DeckPressDepth(DeckButton::Next)))
    {
        TriggerDeckPress(DeckButton::Next);
        PlayNext(false);
    }
    bx += btnW + 22.0f * scale;

    // Visual Volume LED bar (no thumb)
    const float volLblW = 72.0f * scale;
    const float volBarW = std::clamp(iw * 0.19f, 120.0f * scale, 220.0f * scale);
    const float volY = y + (transH - 20.0f * scale) * 0.5f;
    char volTxt[20]{};
    if (m_settings.muted) std::snprintf(volTxt, sizeof(volTxt), "MUTE");
    else std::snprintf(volTxt, sizeof(volTxt), "VOL %u%%", m_settings.volume);
    draw->AddText({ bx, volY + (20.0f * scale - ImGui::GetTextLineHeight()) * 0.5f },
        m_settings.muted ? theme.vuPeak.ToImU32(1.0f) : theme.textMuted.ToImU32(1.0f), volTxt);

    float vol01 = m_settings.muted ? 0.0f : static_cast<float>(m_settings.volume) / 100.0f;
    if (Widgets::HorizontalRackSlider("##FsOsdVol", { bx + volLblW, volY }, { volBarW, 20.0f * scale }, vol01, &vol01, true, false, theme, scale, false))
    {
        m_settings.volume = static_cast<std::uint32_t>(std::lround(vol01 * 100.0f));
        m_settings.muted = false;
        m_engine.SetVolume(m_settings.volume);
        m_engine.SetMuted(false);
        m_configDirty = true;
    }

    // Compact Xbox glyph hints aligned to the right side of row 3 (icon-based, Volume implicit on Right Stick)
    const float hintsX0 = bx + volLblW + volBarW + 18.0f * scale;
    if (ix1 - hintsX0 > 180.0f * scale)
    {
        constexpr std::array<LegendHint, 4> kOsdHints = {{
            { XboxGlyph::A, nullptr, LegendActionIcon::PlayPause },
            { XboxGlyph::LtRt, nullptr, LegendActionIcon::RewFF },
            { XboxGlyph::B, "Exit", LegendActionIcon::None },
            { XboxGlyph::Menu, "Menu", LegendActionIcon::None },
        }};
        const float cy = y + transH * 0.5f;
        const float gh = 20.0f * scale;
        float hx = hintsX0;
        draw->PushClipRect({ hintsX0, y }, { ix1, y + transH }, true);
        for (std::size_t i = 0; i < kOsdHints.size(); ++i)
        {
            const float gw = DrawXboxGlyph(draw, { hx, cy - gh * 0.5f }, gh, kOsdHints[i].glyph, theme);
            hx += gw + 6.0f * scale;
            if (kOsdHints[i].icon != LegendActionIcon::None)
            {
                hx += DrawLegendActionIcon(draw, { hx, cy - gh * 0.5f }, gh, kOsdHints[i].icon, theme);
            }
            if (kOsdHints[i].label && *kOsdHints[i].label)
            {
                const ImVec2 lTs = ImGui::CalcTextSize(kOsdHints[i].label);
                draw->AddText({ hx, cy - lTs.y * 0.5f }, theme.textMuted.ToImU32(0.95f), kOsdHints[i].label);
                hx += lTs.x;
            }
            hx += 16.0f * scale;
        }
        draw->PopClipRect();
    }
}

void PlayerUi::RenderMainMenuFlyout(std::uint32_t width, std::uint32_t height, float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float legendH = std::clamp(48.0f * scale, 38.0f, 58.0f);
    const float mainH = std::max(240.0f, h - legendH);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);

    const float panelW = std::clamp(440.0f * scale, 340.0f, w * 0.42f);
    const float xPos = w - panelW * ease;
    const ImVec2 pos{ xPos, 0.0f };
    const ImVec2 size{ panelW, mainH };

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##MainMenuFlyout", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };

        // Sleek obsidian glass drawer with luminous left accent bar
        dl->AddRectFilledMultiColor(
            pos, pMax,
            theme.chassisBg.Scale(0.96f).ToImU32(0.97f),
            theme.lcdBg.Scale(1.08f).ToImU32(0.98f),
            theme.lcdBg.ToImU32(0.98f),
            theme.chassisAlt.Scale(0.88f).ToImU32(0.97f));
        dl->AddLine({ pos.x, pos.y }, { pos.x, pMax.y }, theme.lcdAccent.ToImU32(0.90f), 2.5f * scale);
        dl->AddLine({ pos.x + 2.5f * scale, pos.y }, { pos.x + 2.5f * scale, pMax.y }, theme.bevelHi.ToImU32(0.35f), 1.0f);

        const float padX = 24.0f * scale;
        float y = pos.y + 26.0f * scale;

        // Subtle flyout header (no boxy frame!)
        ImGuiIO& io = ImGui::GetIO();
        ImFont* boldFont = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float headSize = std::max(20.0f, ImGui::GetFontSize() * 1.24f);
        dl->AddText(boldFont, headSize, { pos.x + padX, y }, theme.lcdFg.ToImU32(1.0f), "X-AMP MENU");
        y += headSize + 6.0f * scale;
        dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.35f), 1.0f);
        y += 16.0f * scale;

        const auto snap = m_engine.Snapshot();
        const bool showVideoTracks = snap.hasVideo && !snap.isDemo;
        const auto eqPresets = Core::Dsp::EqPresets();
        const std::string eqVal = m_settings.eqEnabled
            ? (std::string("ON · ") + eqPresets[m_settings.eqPreset % eqPresets.size()].name + "  >")
            : "BYPASS  >";
        const std::string visVal = (snap.hasVideo && m_preferVideoView)
            ? "Video  >"
            : (std::string(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount))) + "  >");

        std::string audioTrackVal = "None";
        if (showVideoTracks)
        {
            for (const auto& tr : snap.audioTracks)
            {
                if (tr.streamIndex == snap.activeAudioStreamIndex)
                {
                    audioTrackVal = tr.language + " · " + tr.codec;
                    break;
                }
            }
            if (snap.audioTracks.size() > 1)
                audioTrackVal += " (" + std::to_string(snap.audioTracks.size()) + ")  >";
            else if (!snap.audioTracks.empty())
                audioTrackVal += "  >";
        }

        std::string subtitleVal = "OFF";
        if (showVideoTracks)
        {
            const std::size_t totalSubs = snap.subtitleTracks.size() + m_folderSubFiles.size();
            if (snap.activeSubtitleStreamIndex >= 0)
            {
                subtitleVal = "ON  >";
                for (const auto& st : snap.subtitleTracks)
                {
                    if (st.streamIndex == snap.activeSubtitleStreamIndex)
                    {
                        subtitleVal = st.language + " [" + st.codec + "]  >";
                        break;
                    }
                }
            }
            else if (!snap.activeExternalSubtitlePath.empty())
            {
                subtitleVal = Core::TruncateMiddle(FilenameStemFromPath(snap.activeExternalSubtitlePath), 18) + "  >";
            }
            else
            {
                subtitleVal = totalSubs > 0
                    ? ("OFF (" + std::to_string(totalSubs) + ")  >")
                    : "OFF (0)  >";
            }
        }

        enum class MenuRowAction : std::uint8_t
        {
            OpenFiles,
            Equalizer,
            AudioTrack,
            Subtitles,
            Theme,
            Visualizer,
            Shuffle,
            Repeat,
            Mute,
            ManagePlaylist,
            Preferences,
            ImportXFiles,
            About,
        };

        struct MenuRow
        {
            MenuRowAction action;
            const char* label;
            std::string value;
            bool accentValue;
            bool sectionBreakBefore;
        };

        const std::string themeVal = m_activeSkin.has_value()
            ? (std::string("< ") + m_activeSkin->name + " [WSZ] >")
            : (std::string("< ") + ActiveTheme().name + " >");

        std::vector<MenuRow> rows;
        rows.push_back({ MenuRowAction::OpenFiles,      "Open Files / USB", "Browse  >", true, false });
        rows.push_back({ MenuRowAction::ManagePlaylist, "Manage Playlist",  std::to_string(m_playlist.Tracks().size()) + " tracks  >", true, false });
        rows.push_back({ MenuRowAction::Equalizer,      "Equalizer",        eqVal, m_settings.eqEnabled, false });
        if (showVideoTracks)
        {
            const bool subActive = (snap.activeSubtitleStreamIndex >= 0 || !snap.activeExternalSubtitlePath.empty());
            rows.push_back({ MenuRowAction::AudioTrack, "Audio Track",      audioTrackVal, snap.audioTracks.size() > 1, true });
            rows.push_back({ MenuRowAction::Subtitles,  "Subtitles",        subtitleVal, subActive, false });
        }
        rows.push_back({ MenuRowAction::Theme,          "Theme",            themeVal, true, true });
        rows.push_back({ MenuRowAction::Visualizer,     "Visualizer",       visVal, true, false });
        rows.push_back({ MenuRowAction::Shuffle,        "Shuffle",          m_playlist.shuffle ? "ON" : "OFF", m_playlist.shuffle, true });
        rows.push_back({ MenuRowAction::Repeat,         "Repeat",           Core::RepeatModeLabel(m_playlist.repeat), m_playlist.repeat != Core::RepeatMode::Off, false });
        rows.push_back({ MenuRowAction::Mute,           "Mute Audio",       m_settings.muted ? "MUTED" : "OFF", m_settings.muted, false });
        rows.push_back({ MenuRowAction::Preferences,    "Preferences",      "Settings  >", false, true });
        rows.push_back({ MenuRowAction::ImportXFiles,   "Import from X-Files", "Open  >", false, false });
        rows.push_back({ MenuRowAction::About,          "About X-Amp",      "Credits  >", false, false });

        const float rowH = showVideoTracks ? 40.0f * scale : 44.0f * scale;
        const float rowGap = 5.0f * scale;
        const float rowW = size.x - padX * 2.0f;

        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
        {
            const auto& row = rows[static_cast<std::size_t>(i)];
            if (row.sectionBreakBefore)
            {
                y += 3.0f * scale;
                dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.18f), 1.0f);
                y += 8.0f * scale;
            }

            const ImVec2 rMin{ pos.x + padX, y };
            const ImVec2 rMax{ pos.x + padX + rowW, y + rowH };
            const bool sel = (i == m_mainMenuCursor);

            ImGui::SetCursorScreenPos(rMin);
            char idBuf[24]{};
            std::snprintf(idBuf, sizeof(idBuf), "##FlyRow%d", i);
            if (ImGui::InvisibleButton(idBuf, { rowW, rowH }))
            {
                m_mainMenuCursor = i;
                switch (row.action)
                {
                case MenuRowAction::OpenFiles: OpenBrowserModal(); break;
                case MenuRowAction::Equalizer: m_modal = ModalKind::Equalizer; break;
                case MenuRowAction::AudioTrack:
                    m_trackMenuCursor = 0;
                    m_modal = ModalKind::AudioTracks;
                    break;
                case MenuRowAction::Subtitles:
                    RefreshFolderSubtitles(snap.path, true);
                    m_trackMenuCursor = 0;
                    m_modal = ModalKind::SubtitleTracks;
                    break;
                case MenuRowAction::Theme:
                    CycleThemeOrSkin(1);
                    break;
                case MenuRowAction::Visualizer: OpenVisualizerPicker(); break;
                case MenuRowAction::Shuffle: m_playlist.shuffle = !m_playlist.shuffle; m_configDirty = true; break;
                case MenuRowAction::Repeat: m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat); m_configDirty = true; break;
                case MenuRowAction::Mute: m_settings.muted = !m_settings.muted; m_engine.SetMuted(m_settings.muted); m_configDirty = true; break;
                case MenuRowAction::ManagePlaylist: m_modal = ModalKind::PlaylistActions; m_menuCursor = 0; break;
                case MenuRowAction::Preferences: m_modal = ModalKind::Preferences; m_prefsCursor = 0; break;
                case MenuRowAction::ImportXFiles: OpenXFilesImport(); break;
                case MenuRowAction::About: OpenAbout(); break;
                }
            }
            if (ImGui::IsItemHovered())
                m_mainMenuCursor = i;

            if (sel)
            {
                dl->AddRectFilled(rMin, rMax, theme.selBg.ToImU32(0.95f), 5.0f * scale);
                dl->AddRect(rMin, rMax, theme.lcdAccent.ToImU32(0.75f), 5.0f * scale, 0, 1.2f);
                dl->AddRectFilled(rMin, { rMin.x + 4.0f * scale, rMax.y }, theme.lcdAccent.ToImU32(1.0f), 2.0f * scale);
            }
            else
            {
                dl->AddRectFilled(rMin, rMax, theme.lcdBg.ToImU32(0.45f), 5.0f * scale);
            }

            const float textY = rMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
            dl->AddText(
                { rMin.x + 14.0f * scale, textY },
                sel ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.92f),
                row.label);

            const ImVec2 vTs = ImGui::CalcTextSize(row.value.c_str());
            dl->AddText(
                { rMax.x - vTs.x - 14.0f * scale, textY },
                row.accentValue ? theme.lcdFg.ToImU32(1.0f) : theme.textMuted.ToImU32(0.92f),
                row.value.c_str());

            y += rowH + rowGap;
        }
    }
    ImGui::End();
}

void PlayerUi::RefreshFolderSubtitles(const std::string& videoPath, bool force)
{
    if (videoPath.empty())
    {
        m_folderSubScanPath.clear();
        m_folderSubFiles.clear();
        return;
    }
    if (!force && m_folderSubScanPath == videoPath)
        return;
    m_folderSubScanPath = videoPath;
    m_folderSubFiles = Platform::Win32FileSystem::ListSubtitleFilesInFolder(videoPath);
}

void PlayerUi::RenderVideoSubtitlesOverlay(
    ImDrawList* draw,
    ImVec2 videoMin,
    ImVec2 videoMax,
    const Audio::PlaybackSnapshot& snap,
    float hudAlpha,
    float scale)
{
    if (snap.activeSubtitleText.empty())
        return;

    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
    const float vidW = std::max(80.0f, videoMax.x - videoMin.x);
    const float fontSize = std::clamp(
        ImGui::GetFontSize() * (m_fullscreenStage ? 1.48f : 1.08f),
        18.0f * scale,
        42.0f * scale);
    const float wrapWidth = std::max(140.0f, vidW * 0.86f);

    std::vector<std::string> lines;
    std::size_t pos = 0;
    while (pos <= snap.activeSubtitleText.size())
    {
        const std::size_t nl = snap.activeSubtitleText.find('\n', pos);
        const std::string line = (nl == std::string::npos)
            ? snap.activeSubtitleText.substr(pos)
            : snap.activeSubtitleText.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? snap.activeSubtitleText.size() + 1 : nl + 1;
        if (!line.empty())
            lines.push_back(line);
    }
    if (lines.empty())
        return;

    const float lineGap = 4.0f * scale;
    std::vector<ImVec2> lineSizes;
    lineSizes.reserve(lines.size());
    float maxLineW = 0.0f;
    float totalH = 0.0f;
    for (const std::string& l : lines)
    {
        const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, wrapWidth, l.c_str());
        lineSizes.push_back(sz);
        maxLineW = std::max(maxLineW, sz.x);
        totalH += sz.y;
    }
    totalH += lineGap * static_cast<float>(lines.size() - 1);

    const float osdLift = m_fullscreenStage ? (hudAlpha * 168.0f * scale) : 0.0f;
    const float bottomPad = (m_fullscreenStage ? 44.0f : 22.0f) * scale + osdLift;
    const float padX = 18.0f * scale;
    const float padY = 9.0f * scale;
    const float centerX = (videoMin.x + videoMax.x) * 0.5f;
    const float boxMaxY = std::max(videoMin.y + totalH + padY * 2.0f + 8.0f, videoMax.y - bottomPad);
    const float boxMinY = boxMaxY - totalH - padY * 2.0f;

    const ImVec2 bgMin{ std::round(centerX - maxLineW * 0.5f - padX), std::round(boxMinY) };
    const ImVec2 bgMax{ std::round(centerX + maxLineW * 0.5f + padX), std::round(boxMaxY) };
    draw->AddRectFilled(bgMin, bgMax, IM_COL32(5, 7, 11, 185), 6.0f * scale);

    float y = bgMin.y + padY;
    const float shadowOff = std::max(1.4f, 1.8f * scale);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const float lx = std::round(centerX - lineSizes[i].x * 0.5f);
        draw->AddText(font, fontSize, { lx + shadowOff, y + shadowOff }, IM_COL32(0, 0, 0, 235), lines[i].c_str(), nullptr, wrapWidth);
        draw->AddText(font, fontSize, { lx, y }, IM_COL32(252, 252, 248, 255), lines[i].c_str(), nullptr, wrapWidth);
        y += lineSizes[i].y + lineGap;
    }
}

void PlayerUi::RenderAudioTracksFlyout(std::uint32_t width, std::uint32_t height, float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float legendH = std::clamp(48.0f * scale, 38.0f, 58.0f);
    const float mainH = std::max(240.0f, h - legendH);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);

    const float panelW = std::clamp(480.0f * scale, 360.0f, w * 0.45f);
    const float xPos = w - panelW * ease;
    const ImVec2 pos{ xPos, 0.0f };
    const ImVec2 size{ panelW, mainH };

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##AudioTracksFlyout", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };
        dl->AddRectFilledMultiColor(
            pos, pMax,
            theme.chassisBg.Scale(0.96f).ToImU32(0.97f),
            theme.lcdBg.Scale(1.08f).ToImU32(0.98f),
            theme.lcdBg.ToImU32(0.98f),
            theme.chassisAlt.Scale(0.88f).ToImU32(0.97f));
        dl->AddLine({ pos.x, pos.y }, { pos.x, pMax.y }, theme.lcdAccent.ToImU32(0.90f), 2.5f * scale);

        const float padX = 24.0f * scale;
        float y = pos.y + 26.0f * scale;
        ImGuiIO& io = ImGui::GetIO();
        ImFont* boldFont = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float headSize = std::max(20.0f, ImGui::GetFontSize() * 1.24f);
        dl->AddText(boldFont, headSize, { pos.x + padX, y }, theme.lcdFg.ToImU32(1.0f), "AUDIO TRACKS");
        y += headSize + 6.0f * scale;
        dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.35f), 1.0f);
        y += 14.0f * scale;

        const auto snap = m_engine.Snapshot();
        ImGui::SetCursorScreenPos({ pos.x + padX, y });
        if (ImGui::BeginChild("##AudioTracksList", { size.x - padX * 2.0f, std::max(60.0f, pMax.y - y - 16.0f * scale) }, false))
        {
            if (snap.audioTracks.empty())
            {
                ImGui::TextColored(theme.textMuted.ToImVec4(1.0f), "No embedded audio tracks found.");
            }
            else
            {
                const float rowH = 44.0f * scale;
                const float rowW = ImGui::GetContentRegionAvail().x;
                ImDrawList* cdl = ImGui::GetWindowDrawList();
                for (int i = 0; i < static_cast<int>(snap.audioTracks.size()); ++i)
                {
                    const auto& tr = snap.audioTracks[static_cast<std::size_t>(i)];
                    const bool sel = (i == m_trackMenuCursor);
                    const bool active = (tr.streamIndex == snap.activeAudioStreamIndex);

                    const ImVec2 rMin = ImGui::GetCursorScreenPos();
                    const ImVec2 rMax{ rMin.x + rowW, rMin.y + rowH };
                    char idBuf[24]{};
                    std::snprintf(idBuf, sizeof(idBuf), "##AudTrk%d", i);
                    if (ImGui::InvisibleButton(idBuf, { std::max(40.0f, rowW), rowH }))
                    {
                        m_trackMenuCursor = i;
                        m_engine.SelectAudioStream(tr.streamIndex);
                        ShowToast("Audio: " + tr.displayLabel, false, 2.8f);
                        m_modal = ModalKind::None;
                    }
                    if (ImGui::IsItemHovered())
                        m_trackMenuCursor = i;

                    if (sel)
                    {
                        cdl->AddRectFilled(rMin, rMax, theme.selBg.ToImU32(0.95f), 5.0f * scale);
                        cdl->AddRect(rMin, rMax, theme.lcdAccent.ToImU32(0.75f), 5.0f * scale, 0, 1.2f);
                        cdl->AddRectFilled(rMin, { rMin.x + 4.0f * scale, rMax.y }, theme.lcdAccent.ToImU32(1.0f), 2.0f * scale);
                    }
                    else
                    {
                        cdl->AddRectFilled(rMin, rMax, theme.lcdBg.ToImU32(0.45f), 5.0f * scale);
                    }

                    const float textY = rMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
                    const char* badge = active ? "ACTIVE" : "";
                    const ImVec2 bTs = ImGui::CalcTextSize(badge);
                    cdl->PushClipRect(rMin, { rMax.x - (active ? bTs.x + 24.0f * scale : 12.0f * scale), rMax.y }, true);
                    cdl->AddText({ rMin.x + 14.0f * scale, textY },
                        sel ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.92f),
                        tr.displayLabel.c_str());
                    cdl->PopClipRect();
                    if (active)
                        cdl->AddText({ rMax.x - bTs.x - 14.0f * scale, textY }, theme.lcdFg.ToImU32(1.0f), badge);
                }
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void PlayerUi::RenderSubtitleTracksFlyout(std::uint32_t width, std::uint32_t height, float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float legendH = std::clamp(48.0f * scale, 38.0f, 58.0f);
    const float mainH = std::max(240.0f, h - legendH);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);

    const float panelW = std::clamp(500.0f * scale, 380.0f, w * 0.46f);
    const float xPos = w - panelW * ease;
    const ImVec2 pos{ xPos, 0.0f };
    const ImVec2 size{ panelW, mainH };

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##SubTracksFlyout", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };
        dl->AddRectFilledMultiColor(
            pos, pMax,
            theme.chassisBg.Scale(0.96f).ToImU32(0.97f),
            theme.lcdBg.Scale(1.08f).ToImU32(0.98f),
            theme.lcdBg.ToImU32(0.98f),
            theme.chassisAlt.Scale(0.88f).ToImU32(0.97f));
        dl->AddLine({ pos.x, pos.y }, { pos.x, pMax.y }, theme.lcdAccent.ToImU32(0.90f), 2.5f * scale);

        const float padX = 24.0f * scale;
        float y = pos.y + 26.0f * scale;
        ImGuiIO& io = ImGui::GetIO();
        ImFont* boldFont = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float headSize = std::max(20.0f, ImGui::GetFontSize() * 1.24f);
        dl->AddText(boldFont, headSize, { pos.x + padX, y }, theme.lcdFg.ToImU32(1.0f), "SUBTITLES");
        y += headSize + 6.0f * scale;
        dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.35f), 1.0f);
        y += 14.0f * scale;

        const auto snap = m_engine.Snapshot();
        ImGui::SetCursorScreenPos({ pos.x + padX, y });
        if (ImGui::BeginChild("##SubTracksList", { size.x - padX * 2.0f, std::max(60.0f, pMax.y - y - 16.0f * scale) }, false))
        {
            const float rowH = 42.0f * scale;
            const float rowW = ImGui::GetContentRegionAvail().x;
            ImDrawList* cdl = ImGui::GetWindowDrawList();

            const auto drawSubRow = [&](int idx, const std::string& label, const char* tag, bool active, bool supported, const auto& onClick) {
                const bool sel = (idx == m_trackMenuCursor);
                const ImVec2 rMin = ImGui::GetCursorScreenPos();
                const ImVec2 rMax{ rMin.x + rowW, rMin.y + rowH };
                char idBuf[24]{};
                std::snprintf(idBuf, sizeof(idBuf), "##SubTrk%d", idx);
                if (ImGui::InvisibleButton(idBuf, { std::max(40.0f, rowW), rowH }))
                {
                    m_trackMenuCursor = idx;
                    onClick();
                }
                if (ImGui::IsItemHovered())
                    m_trackMenuCursor = idx;

                if (sel)
                {
                    cdl->AddRectFilled(rMin, rMax, theme.selBg.ToImU32(0.95f), 5.0f * scale);
                    cdl->AddRect(rMin, rMax, theme.lcdAccent.ToImU32(0.75f), 5.0f * scale, 0, 1.2f);
                    cdl->AddRectFilled(rMin, { rMin.x + 4.0f * scale, rMax.y }, theme.lcdAccent.ToImU32(1.0f), 2.0f * scale);
                }
                else
                {
                    cdl->AddRectFilled(rMin, rMax, theme.lcdBg.ToImU32(0.45f), 5.0f * scale);
                }

                const float textY = rMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
                const char* rightTxt = active ? "ACTIVE" : tag;
                const ImVec2 rTs = ImGui::CalcTextSize(rightTxt);
                const ImU32 labelCol = !supported
                    ? theme.textMuted.ToImU32(0.55f)
                    : (sel ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.92f));
                const ImU32 rightCol = active
                    ? theme.lcdFg.ToImU32(1.0f)
                    : (!supported ? theme.vuPeak.ToImU32(0.75f) : theme.textMuted.ToImU32(0.90f));

                cdl->PushClipRect(rMin, { rMax.x - rTs.x - 24.0f * scale, rMax.y }, true);
                cdl->AddText({ rMin.x + 14.0f * scale, textY }, labelCol, label.c_str());
                cdl->PopClipRect();
                cdl->AddText({ rMax.x - rTs.x - 14.0f * scale, textY }, rightCol, rightTxt);
            };

            const bool noneActive = (snap.activeSubtitleStreamIndex < 0 && snap.activeExternalSubtitlePath.empty());
            drawSubRow(0, "Off (No Subtitles)", "OFF", noneActive, true, [&]() {
                m_engine.DisableSubtitles();
                ShowToast("Subtitles: OFF", false, 2.0f);
                m_modal = ModalKind::None;
            });

            int cursor = 1;
            if (!snap.subtitleTracks.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(theme.lcdAccent.ToImVec4(0.9f), "EMBEDDED IN VIDEO (%zu)", snap.subtitleTracks.size());
                for (const auto& st : snap.subtitleTracks)
                {
                    const bool active = (snap.activeSubtitleStreamIndex == st.streamIndex && snap.activeExternalSubtitlePath.empty());
                    drawSubRow(cursor++, st.displayLabel, st.isText ? "VIDEO" : "BITMAP", active, st.isText, [&]() {
                        if (!st.isText)
                            ShowToast("Bitmap subtitles (PGS/VobSub) not supported yet", true, 3.0f);
                        else
                        {
                            m_engine.SelectEmbeddedSubtitle(st.streamIndex);
                            ShowToast("Subtitle: " + st.displayLabel, false, 2.8f);
                            m_modal = ModalKind::None;
                        }
                    });
                }
            }

            if (!m_folderSubFiles.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(theme.lcdAccent.ToImVec4(0.9f), "IN CURRENT FOLDER (%zu)", m_folderSubFiles.size());
                for (const std::string& path : m_folderSubFiles)
                {
                    const bool active = (snap.activeExternalSubtitlePath == path);
                    const std::size_t slash = path.find_last_of("/\\");
                    const std::string fileName = (slash == std::string::npos) ? path : path.substr(slash + 1);
                    drawSubRow(cursor++, fileName, "FOLDER", active, true, [&, path]() {
                        m_engine.SelectExternalSubtitle(path);
                        ShowToast("Subtitle: " + FilenameStemFromPath(path), false, 2.8f);
                        m_modal = ModalKind::None;
                    });
                }
            }

            if (snap.subtitleTracks.empty() && m_folderSubFiles.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(theme.textMuted.ToImVec4(0.9f), "No embedded or folder subtitles (.srt/.vtt/.ass) found.");
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

void PlayerUi::RemoveMultiSelectedTracks()
{
    if (m_multiSelected.empty())
    {
        ShowToast("Select tracks with A first", false, 1.8f);
        return;
    }

    const bool removingCurrent = m_playlist.currentIdx && m_multiSelected.contains(*m_playlist.currentIdx);
    std::vector<std::size_t> indices(m_multiSelected.begin(), m_multiSelected.end());
    const std::size_t removed = m_playlist.RemoveIndices(indices);
    if (removingCurrent)
        m_engine.Stop();
    if (removed > 0)
        m_playlistDirty = true;

    m_multiSelected.clear();
    m_multiSelectMode = false;
    ShowToast("Removed " + std::to_string(removed) + " track(s)");
}

void PlayerUi::ExecutePlaylistMenuItem(int itemIndex)
{
    switch (itemIndex)
    {
    case 0: // Add File...
        OpenBrowserModal();
        return;
    case 1: // Add Folder...
        OpenBrowserModal();
        ShowToast("Highlight a folder & press X to add all files", false, 3.2f);
        return;
    case 2: // Remove Selected Track
        if (!m_playlist.Tracks().empty())
        {
            const bool removingCurrent = m_playlist.currentIdx && (*m_playlist.currentIdx == m_playlist.selectedIdx);
            m_playlist.RemoveSelected();
            if (removingCurrent)
                m_engine.Stop();
            m_playlistDirty = true;
            ShowToast("Removed selected track");
        }
        m_modal = ModalKind::None;
        return;
    case 3: // Select Tracks to Remove... (Multi-Select)
        if (m_playlist.Tracks().empty())
        {
            ShowToast("Playlist is empty");
            m_modal = ModalKind::None;
            return;
        }
        if (m_fullscreenStage)
            m_fullscreenStage = false;
        m_multiSelectMode = true;
        m_multiSelected.clear();
        m_modal = ModalKind::None;
        ShowToast("Multi-Select: A toggle · X all · Y remove · B cancel", false, 3.5f);
        return;
    case 4: // Clear All Tracks
        m_engine.Stop();
        m_playlist.Clear();
        m_multiSelected.clear();
        m_multiSelectMode = false;
        m_playlistDirty = true;
        ShowToast("Playlist cleared");
        m_modal = ModalKind::None;
        return;
    case 5: // Sort Playlist (A-Z)
        if (m_playlist.Tracks().size() > 1)
        {
            m_playlist.SortByName();
            m_playlistDirty = true;
            m_playlistScrollNeeded = true;
            ShowToast("Playlist sorted A–Z");
        }
        m_modal = ModalKind::None;
        return;
    case 6: // Save Playlist Now
        m_playlistDirty = true;
        SavePlaylist(true);
        ShowToast("Playlist saved");
        m_modal = ModalKind::None;
        return;
    }
}

void PlayerUi::RenderPlaylistMenuFlyout(std::uint32_t width, std::uint32_t height, float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float legendH = std::clamp(48.0f * scale, 38.0f, 58.0f);
    const float mainH = std::max(240.0f, h - legendH);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);

    const float panelW = std::clamp(440.0f * scale, 340.0f, w * 0.42f);
    const float xPos = w - panelW * ease;
    const ImVec2 pos{ xPos, 0.0f };
    const ImVec2 size{ panelW, mainH };

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    if (ImGui::Begin("##PlaylistMenuFlyout", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };

        dl->AddRectFilledMultiColor(
            pos, pMax,
            theme.chassisBg.Scale(0.96f).ToImU32(0.97f),
            theme.lcdBg.Scale(1.08f).ToImU32(0.98f),
            theme.lcdBg.ToImU32(0.98f),
            theme.chassisAlt.Scale(0.88f).ToImU32(0.97f));
        dl->AddLine({ pos.x, pos.y }, { pos.x, pMax.y }, theme.lcdAccent.ToImU32(0.90f), 2.5f * scale);
        dl->AddLine({ pos.x + 2.5f * scale, pos.y }, { pos.x + 2.5f * scale, pMax.y }, theme.bevelHi.ToImU32(0.35f), 1.0f);

        const float padX = 24.0f * scale;
        float y = pos.y + 26.0f * scale;

        ImGuiIO& io = ImGui::GetIO();
        ImFont* boldFont = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float headSize = std::max(20.0f, ImGui::GetFontSize() * 1.24f);
        dl->AddText(boldFont, headSize, { pos.x + padX, y }, theme.lcdFg.ToImU32(1.0f), "MANAGE PLAYLIST");
        const std::string countStr = std::to_string(m_playlist.Tracks().size()) + " tracks";
        const ImVec2 cTs = ImGui::CalcTextSize(countStr.c_str());
        dl->AddText({ pMax.x - padX - cTs.x, y + (headSize - cTs.y) * 0.5f }, theme.textMuted.ToImU32(0.92f), countStr.c_str());
        y += headSize + 6.0f * scale;
        dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.35f), 1.0f);
        y += 16.0f * scale;

        struct PlRow
        {
            const char* label;
            const char* tag;
            bool accentTag;
            bool dangerTag;
            bool sectionBreakBefore;
        };

        const std::array<PlRow, 7> rows = {{
            { "Add File…",                  "ADD FILE >",  true,  false, false },
            { "Add Folder…",                "ADD DIR  >",  true,  false, false },
            { "Remove Selected Track",      "REM SEL",     false, true,  true  },
            { "Select Tracks to Remove…",   "MULTI-SEL",   true,  true,  false },
            { "Clear All Tracks",           "REM ALL",     false, true,  false },
            { "Sort Playlist (A–Z)",        "SORT",        false, false, true  },
            { "Save Playlist Now",          "SAVE M3U8",   false, false, false },
        }};

        const float rowH = 44.0f * scale;
        const float rowGap = 6.0f * scale;
        const float rowW = size.x - padX * 2.0f;

        for (int i = 0; i < static_cast<int>(rows.size()); ++i)
        {
            const auto& row = rows[static_cast<std::size_t>(i)];
            if (row.sectionBreakBefore)
            {
                y += 4.0f * scale;
                dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.18f), 1.0f);
                y += 10.0f * scale;
            }

            const ImVec2 rMin{ pos.x + padX, y };
            const ImVec2 rMax{ pos.x + padX + rowW, y + rowH };
            const bool sel = (i == m_menuCursor);

            ImGui::SetCursorScreenPos(rMin);
            char idBuf[24]{};
            std::snprintf(idBuf, sizeof(idBuf), "##PlFlyRow%d", i);
            if (ImGui::InvisibleButton(idBuf, { rowW, rowH }))
            {
                m_menuCursor = i;
                ExecutePlaylistMenuItem(i);
            }
            if (ImGui::IsItemHovered())
                m_menuCursor = i;

            if (sel)
            {
                dl->AddRectFilled(rMin, rMax, theme.selBg.ToImU32(0.95f), 5.0f * scale);
                dl->AddRect(rMin, rMax, theme.lcdAccent.ToImU32(0.75f), 5.0f * scale, 0, 1.2f);
                dl->AddRectFilled(rMin, { rMin.x + 4.0f * scale, rMax.y }, theme.lcdAccent.ToImU32(1.0f), 2.0f * scale);
            }
            else
            {
                dl->AddRectFilled(rMin, rMax, theme.lcdBg.ToImU32(0.45f), 5.0f * scale);
            }

            const float textY = rMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
            dl->AddText(
                { rMin.x + 14.0f * scale, textY },
                sel ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.92f),
                row.label);

            const ImVec2 vTs = ImGui::CalcTextSize(row.tag);
            const ImU32 tagCol = row.dangerTag
                ? theme.vuPeak.ToImU32(0.92f)
                : (row.accentTag ? theme.lcdFg.ToImU32(1.0f) : theme.textMuted.ToImU32(0.90f));
            dl->AddText({ rMax.x - vTs.x - 14.0f * scale, textY }, tagCol, row.tag);

            y += rowH + rowGap;
        }
    }
    ImGui::End();
}

void PlayerUi::RenderLegendFooter(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    std::string rightBadge;

    if (m_modal == ModalKind::MainMenu)
    {
        constexpr std::array<LegendHint, 4> kHints = {{
            { XboxGlyph::DPadUD, "Navigate" },
            { XboxGlyph::DPadLR, "Change" },
            { XboxGlyph::A, "Select" },
            { XboxGlyph::B, "Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, nullptr, theme, scale);
        return;
    }
    if (m_modal == ModalKind::Equalizer)
    {
        constexpr std::array<LegendHint, 5> kHints = {{
            { XboxGlyph::DPadLR, "Band" },
            { XboxGlyph::DPadUD, "+/-1 dB" },
            { XboxGlyph::A, "Next Preset" },
            { XboxGlyph::X, "On / Bypass" },
            { XboxGlyph::B, "Close EQ" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "EQUALIZER", theme, scale);
        return;
    }
    if (m_modal == ModalKind::Browser)
    {
        std::vector<LegendHint> hints;
        if (m_browserSelected < m_browserEntries.size())
        {
            switch (m_browserEntries[m_browserSelected].kind)
            {
            case Core::BrowserEntryKind::File:
                hints.push_back({ XboxGlyph::A, "Play" });
                hints.push_back({ XboxGlyph::X, "Add to Playlist" });
                break;
            case Core::BrowserEntryKind::Parent:
                hints.push_back({ XboxGlyph::A, "Up One Folder" });
                hints.push_back({ XboxGlyph::X, "Add This Folder" });
                break;
            case Core::BrowserEntryKind::Dir:
                hints.push_back({ XboxGlyph::A, "Open Folder" });
                hints.push_back({ XboxGlyph::X, "Add Folder" });
                break;
            case Core::BrowserEntryKind::Drive:
                hints.push_back({ XboxGlyph::A, "Open Drive" });
                hints.push_back({ XboxGlyph::X, "Add Drive" });
                break;
            }
            hints.push_back({ XboxGlyph::LtRt, "Page" });
        }
        hints.push_back({ XboxGlyph::B, m_browserInDrives ? "Close" : "Up One Folder" });
        if (!m_browserInDrives)
            hints.push_back({ XboxGlyph::Menu, "Close" });
        DrawGamepadLegendBar(draw, min, max, hints, "FILE EXPLORER", theme, scale);
        return;
    }
    if (m_modal == ModalKind::RecursivePrompt)
    {
        constexpr std::array<LegendHint, 3> kHints = {{
            { XboxGlyph::A, "Add Recursively" },
            { XboxGlyph::X, "This Folder Only" },
            { XboxGlyph::B, "Cancel" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "ADD FOLDER", theme, scale);
        return;
    }
    if (m_modal == ModalKind::VisualizerPicker)
    {
        constexpr std::array<LegendHint, 7> kHints = {{
            { XboxGlyph::DPadUD, "Preview" },
            { XboxGlyph::LB, "Prev Cat" },
            { XboxGlyph::RB, "Next Cat" },
            { XboxGlyph::A, "Select" },
            { XboxGlyph::X, "Favorite" },
            { XboxGlyph::Y, "Random" },
            { XboxGlyph::B, "Cancel" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "VISUALIZERS", theme, scale);
        return;
    }
    if (m_modal == ModalKind::About)
    {
        constexpr std::array<LegendHint, 3> kHints = {{
            { XboxGlyph::DPadUD, "Scroll" },
            { XboxGlyph::A, "Play / Pause" },
            { XboxGlyph::B, "Back" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "ABOUT", theme, scale);
        return;
    }
    if (m_modal == ModalKind::XFilesImport)
    {
        constexpr std::array<LegendHint, 3> kHints = {{
            { XboxGlyph::DPadUD, "Choose" },
            { XboxGlyph::A, "Continue" },
            { XboxGlyph::B, "Back" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, nullptr, theme, scale);
        return;
    }
    if (m_modal == ModalKind::Preferences)
    {
        constexpr std::array<LegendHint, 5> kHints = {{
            { XboxGlyph::DPad, "Navigate / Adjust" },
            { XboxGlyph::A, "Toggle / Open" },
            { XboxGlyph::X, "Save Now" },
            { XboxGlyph::Y, "Reset Defaults" },
            { XboxGlyph::B, "Save & Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "PREFERENCES", theme, scale);
        return;
    }
    if (m_modal == ModalKind::AudioTracks || m_modal == ModalKind::SubtitleTracks)
    {
        constexpr std::array<LegendHint, 4> kHints = {{
            { XboxGlyph::DPadUD, "Navigate" },
            { XboxGlyph::A, "Select" },
            { XboxGlyph::B, "Back" },
            { XboxGlyph::Menu, "Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, nullptr, theme, scale);
        return;
    }
    if (m_modal == ModalKind::PlaylistActions)
    {
        constexpr std::array<LegendHint, 4> kHints = {{
            { XboxGlyph::DPadUD, "Navigate" },
            { XboxGlyph::A, "Run Action" },
            { XboxGlyph::B, "Back" },
            { XboxGlyph::Menu, "Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, nullptr, theme, scale);
        return;
    }

    if (m_multiSelectMode)
    {
        constexpr std::array<LegendHint, 5> kHints = {{
            { XboxGlyph::DPadUD, "Move" },
            { XboxGlyph::A, "Toggle" },
            { XboxGlyph::X, "All / None" },
            { XboxGlyph::Y, "Remove Checked" },
            { XboxGlyph::B, "Cancel" },
        }};
        const std::string selBadge = "SELECT (" + std::to_string(m_multiSelected.size()) + ")";
        DrawGamepadLegendBar(draw, min, max, kHints, selBadge.c_str(), theme, scale);
        return;
    }

    if (m_fullscreenStage)
    {
        constexpr std::array<LegendHint, 7> kHints = {{
            { XboxGlyph::A, "Play/Pause" },
            { XboxGlyph::DPadLR, "Visualizer" },
            { XboxGlyph::LbRb, "Track" },
            { XboxGlyph::RightStick, "Vol" },
            { XboxGlyph::Y, "EQ" },
            { XboxGlyph::X, "Open" },
            { XboxGlyph::B, "Exit Full" },
        }};
        if (snap.hasVideo && m_preferVideoView)
        {
            rightBadge = "VIDEO";
            if (snap.videoHeight > 0)
                rightBadge += " " + std::to_string(snap.videoHeight) + "P";
        }
        else
        {
            rightBadge = VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount));
        }
        DrawGamepadLegendBar(draw, min, max, kHints, rightBadge.c_str(), theme, scale);
        return;
    }

    // Minimalist icon-first global legend bar: separate LB/RB glyphs, no LT/RT or D-Pad clutter.
    constexpr std::array<LegendHint, 6> kGlobalHints = {{
        { XboxGlyph::A,    nullptr, LegendActionIcon::PlayPause },
        { XboxGlyph::B,    nullptr, LegendActionIcon::Stop },
        { XboxGlyph::LB,   nullptr, LegendActionIcon::Prev },
        { XboxGlyph::RB,   nullptr, LegendActionIcon::Next },
        { XboxGlyph::View, nullptr, LegendActionIcon::Fullscreen },
        { XboxGlyph::Menu, "Menu",  LegendActionIcon::None },
    }};
    (void)snap;
    (void)rightBadge;
    DrawGamepadLegendBar(draw, min, max, kGlobalHints, nullptr, theme, scale);
}

void PlayerUi::RenderActiveModal(
    const M0OverlayContext& diagCtx,
    const Core::GamepadFrameState& pad,
    float dt,
    std::uint32_t width,
    std::uint32_t height,
    float scale)
{
    if (m_modal == ModalKind::None)
        return;

    if (m_modal == ModalKind::M0Diagnostics)
    {
        m_m0Overlay.Render(diagCtx, pad, dt);
        return;
    }

    if (m_modal == ModalKind::VisualizerPicker)
    {
        RenderVisualizerPicker(width, height, scale);
        return;
    }

    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);
    const auto dimAlpha = static_cast<std::uint8_t>(std::clamp(ease * 165.0f, 0.0f, 165.0f));
    // Dim behind modal smoothly (on root window draw list, NEVER over modal!)
    const float dimRight = (PlayerStaysActive() && !m_fullscreenStage) ? m_dockLeft : w;
    ImGui::GetWindowDrawList()->AddRectFilled({ 0.0f, 0.0f }, { dimRight, h - 50.0f * scale }, IM_COL32(0, 0, 0, dimAlpha));

    if (m_modal == ModalKind::XFilesImport)
    {
        RenderXFilesImport(w, h, scale);
        return;
    }

    if (m_modal == ModalKind::MainMenu)
    {
        RenderMainMenuFlyout(width, height, scale);
        return;
    }

    if (m_modal == ModalKind::AudioTracks)
    {
        RenderAudioTracksFlyout(width, height, scale);
        return;
    }

    if (m_modal == ModalKind::SubtitleTracks)
    {
        RenderSubtitleTracksFlyout(width, height, scale);
        return;
    }

    if (m_modal == ModalKind::PlaylistActions)
    {
        RenderPlaylistMenuFlyout(width, height, scale);
        return;
    }

    if (m_modal == ModalKind::Equalizer)
    {
        RenderEqualizerOverlay(width, height, scale);
        return;
    }

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    if (m_modal == ModalKind::Browser)
    {
        // Papirus Teal flat material vector icon renderer (crisp at 1080p, zero blur)
        auto drawPapirusIcon = [&](ImDrawList* idl, ImVec2 center, float s, Core::BrowserEntryKind kind, const std::string& name) {
            const float r = s * 0.5f;
            const ImU32 tealDark   = IM_COL32(14, 124, 102, 255); // #0E7C66 (Papirus Teal back tab / shadow)
            const ImU32 tealMain   = IM_COL32(22, 160, 133, 255); // #16A085 (Papirus Teal body)
            const ImU32 tealLight  = IM_COL32(72, 201, 176, 255); // #48C9B0 (Papirus Teal top highlight)
            const ImU32 glyphLight = IM_COL32(236, 250, 247, 255);
            const ImU32 dropShadow = IM_COL32(0, 0, 0, 68);

            if (kind == Core::BrowserEntryKind::Drive)
            {
                // Papirus Teal USB / Storage Drive
                const ImVec2 bMin{ center.x - r * 0.88f, center.y - r * 0.58f };
                const ImVec2 bMax{ center.x + r * 0.88f, center.y + r * 0.68f };
                idl->AddRectFilled({ bMin.x, bMin.y + 2.0f }, { bMax.x, bMax.y + 2.0f }, dropShadow, s * 0.16f);
                idl->AddRectFilled(bMin, bMax, tealMain, s * 0.16f);
                idl->AddRectFilled({ bMin.x, bMax.y - s * 0.18f }, bMax, tealDark, s * 0.14f);
                idl->AddLine({ bMin.x + 3.0f, bMin.y + 1.5f }, { bMax.x - 3.0f, bMin.y + 1.5f }, tealLight, 1.5f);
                // Drive slot + status LED
                idl->AddRectFilled({ center.x - r * 0.55f, center.y - r * 0.16f }, { center.x + r * 0.25f, center.y + r * 0.08f }, tealDark, 1.5f);
                idl->AddCircleFilled({ center.x + r * 0.55f, center.y - r * 0.04f }, std::max(2.0f, s * 0.09f), glyphLight, 12);
                return;
            }

            if (kind == Core::BrowserEntryKind::Dir || kind == Core::BrowserEntryKind::Parent)
            {
                // Classic Papirus Teal Folder (raised back tab + rounded front body + highlight + bottom lip)
                const float x0 = center.x - r * 0.90f;
                const float x1 = center.x + r * 0.90f;
                const float y0 = center.y - r * 0.72f;
                const float y1 = center.y + r * 0.74f;
                // Back tab
                idl->AddRectFilled({ x0, y0 }, { x0 + s * 0.42f, y0 + s * 0.30f }, tealDark, s * 0.10f);
                idl->AddRectFilled({ x0, y0 + s * 0.12f }, { x1, y0 + s * 0.42f }, tealDark, s * 0.10f);
                // Drop shadow + front body
                idl->AddRectFilled({ x0, y0 + s * 0.24f + 2.0f }, { x1, y1 + 2.0f }, dropShadow, s * 0.13f);
                idl->AddRectFilled({ x0, y0 + s * 0.24f }, { x1, y1 }, tealMain, s * 0.13f);
                idl->AddLine({ x0 + 3.0f, y0 + s * 0.26f }, { x1 - 3.0f, y0 + s * 0.26f }, tealLight, 1.4f);
                idl->AddRectFilled({ x0 + 1.0f, y1 - s * 0.10f }, { x1 - 1.0f, y1 }, tealDark, s * 0.10f);

                if (kind == Core::BrowserEntryKind::Parent)
                {
                    // Crisp up-arrow inside folder for ".."
                    const float ay = center.y + r * 0.12f;
                    const float aw = r * 0.36f;
                    idl->AddTriangleFilled(
                        { center.x, ay - aw * 0.95f },
                        { center.x - aw, ay + aw * 0.15f },
                        { center.x + aw, ay + aw * 0.15f },
                        glyphLight);
                    idl->AddRectFilled(
                        { center.x - aw * 0.34f, ay + aw * 0.05f },
                        { center.x + aw * 0.34f, ay + aw * 0.92f },
                        glyphLight,
                        1.0f);
                }
                return;
            }

            // File document card (Papirus flat document with folded corner + media emblem)
            const bool isVid = Core::IsVideoFormat(name);
            const ImU32 cardBody = isVid ? IM_COL32(20, 143, 158, 255) : tealMain;
            const ImU32 cardDark = isVid ? IM_COL32(13, 98, 112, 255) : tealDark;
            const ImU32 cardFold = isVid ? IM_COL32(84, 206, 218, 255) : tealLight;

            const float fx0 = center.x - r * 0.70f;
            const float fx1 = center.x + r * 0.70f;
            const float fy0 = center.y - r * 0.84f;
            const float fy1 = center.y + r * 0.84f;
            const float fold = s * 0.26f;

            idl->AddRectFilled({ fx0, fy0 + 2.0f }, { fx1, fy1 + 2.0f }, dropShadow, s * 0.12f);
            idl->AddRectFilled({ fx0, fy0 }, { fx1, fy1 }, cardBody, s * 0.12f);
            idl->AddRectFilled({ fx0, fy1 - s * 0.10f }, { fx1, fy1 }, cardDark, s * 0.08f);
            // Folded top-right corner
            idl->AddTriangleFilled({ fx1 - fold, fy0 }, { fx1, fy0 }, { fx1, fy0 + fold }, cardDark);
            idl->AddTriangleFilled({ fx1 - fold, fy0 }, { fx1 - fold, fy0 + fold }, { fx1, fy0 + fold }, cardFold);

            if (isVid)
            {
                Widgets::DrawSmoothTriangle(idl, { center.x + 1.0f, center.y + r * 0.12f }, r * 0.34f, true, glyphLight);
            }
            else
            {
                // Crisp eighth-note emblem for audio files
                const float nx = center.x - r * 0.10f;
                const float ny = center.y + r * 0.26f;
                idl->AddCircleFilled({ nx, ny }, std::max(2.4f, s * 0.11f), glyphLight, 12);
                idl->AddRectFilled({ nx + s * 0.06f, center.y - r * 0.34f }, { nx + s * 0.16f, ny }, glyphLight, 0.8f);
                idl->AddQuadFilled(
                    { nx + s * 0.06f, center.y - r * 0.34f },
                    { nx + s * 0.36f, center.y - r * 0.44f },
                    { nx + s * 0.36f, center.y - r * 0.26f },
                    { nx + s * 0.06f, center.y - r * 0.16f },
                    glyphLight);
            }
        };

        const ImVec2 size{ w * 0.78f, h * 0.80f };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.46f };
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##BrowserModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, pMax, theme, true, scale);
            const float titleH = 34.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pMax.x, pos.y + titleH }, "FILE EXPLORER", theme, true, scale);

            const float padM = 18.0f * scale;
            const float headerH = 44.0f * scale;
            const ImVec2 hMin{ pos.x + padM, pos.y + titleH + 10.0f * scale };
            const ImVec2 hMax{ pMax.x - padM, hMin.y + headerH };

            // Clean breadcrumb header card with Papirus Teal icon + path + folder/file counter
            dl->AddRectFilled(hMin, hMax, theme.lcdBg.ToImU32(0.95f), 6.0f * scale);
            dl->AddRect(hMin, hMax, IM_COL32(22, 160, 133, 140), 6.0f * scale, 0, 1.2f);
            drawPapirusIcon(
                dl,
                { hMin.x + 22.0f * scale, (hMin.y + hMax.y) * 0.5f },
                24.0f * scale,
                m_browserInDrives ? Core::BrowserEntryKind::Drive : Core::BrowserEntryKind::Dir,
                "");

            // Format path with clean " › " breadcrumb separators
            std::string breadcrumb;
            if (m_browserInDrives)
            {
                breadcrumb = "Storage Drives  (Local / USB)";
            }
            else
            {
                std::string raw = Core::TruncateMiddle(m_browserDir, 74);
                for (char c : raw)
                {
                    if (c == '\\' || c == '/')
                    {
                        if (!breadcrumb.empty() && breadcrumb.back() != ' ')
                            breadcrumb += "  /  ";
                    }
                    else
                    {
                        breadcrumb.push_back(c);
                    }
                }
            }

            std::size_t dirCount = 0;
            std::size_t fileCount = 0;
            for (const auto& entry : m_browserEntries)
            {
                if (entry.kind == Core::BrowserEntryKind::Dir || entry.kind == Core::BrowserEntryKind::Drive)
                    ++dirCount;
                else if (entry.kind == Core::BrowserEntryKind::File)
                    ++fileCount;
            }
            char countBuf[64]{};
            if (m_browserInDrives)
                std::snprintf(countBuf, sizeof(countBuf), "%zu drive%s", dirCount, dirCount == 1 ? "" : "s");
            else
                std::snprintf(countBuf, sizeof(countBuf), "%zu folder%s  ·  %zu file%s",
                    dirCount, dirCount == 1 ? "" : "s", fileCount, fileCount == 1 ? "" : "s");
            const ImVec2 cntSize = ImGui::CalcTextSize(countBuf);
            const float cntPadX = 10.0f * scale;
            const ImVec2 cntMin{ hMax.x - cntSize.x - cntPadX * 2.0f - 10.0f * scale, hMin.y + 8.0f * scale };
            const ImVec2 cntMax{ hMax.x - 10.0f * scale, hMax.y - 8.0f * scale };
            dl->AddRectFilled(cntMin, cntMax, IM_COL32(22, 160, 133, 48), 4.0f * scale);
            dl->AddText(
                { cntMin.x + cntPadX, cntMin.y + ((cntMax.y - cntMin.y) - cntSize.y) * 0.5f },
                theme.textPrimary.ToImU32(0.95f),
                countBuf);

            const float pathX0 = hMin.x + 44.0f * scale;
            const float pathMaxX = cntMin.x - 12.0f * scale;
            dl->PushClipRect({ pathX0, hMin.y }, { pathMaxX, hMax.y }, true);
            dl->AddText(
                { pathX0, hMin.y + (headerH - ImGui::GetTextLineHeight()) * 0.5f },
                theme.lcdFg.ToImU32(1.0f),
                breadcrumb.c_str());
            dl->PopClipRect();

            const ImVec2 lMin{ pos.x + padM, hMax.y + 10.0f * scale };
            const ImVec2 lMax{ pMax.x - padM, pMax.y - padM };
            dl->AddRectFilled(lMin, lMax, theme.lcdBg.ToImU32(0.92f), 6.0f * scale);
            dl->AddRect(lMin, lMax, theme.bevelHi.ToImU32(0.25f), 6.0f * scale, 0, 1.0f);

            ImGui::SetCursorScreenPos({ lMin.x + 8.0f * scale, lMin.y + 8.0f * scale });
            if (ImGui::BeginChild("##BrowserList", { lMax.x - lMin.x - 16.0f * scale, lMax.y - lMin.y - 16.0f * scale }, false))
            {
                if (!m_browserStatus.empty())
                {
                    ImGui::TextColored(theme.vuPeak.ToImVec4(1.0f), "%s", m_browserStatus.c_str());
                    ImGui::Spacing();
                }

                if (m_browserEntries.empty())
                {
                    ImGui::TextColored(theme.textMuted.ToImVec4(0.9f), "No playable media or folders here.");
                }
                else
                {
                    const float rowH = 44.0f * scale;
                    const float itemStep = rowH + ImGui::GetStyle().ItemSpacing.y;
                    if (m_browserScrollNeeded)
                    {
                        m_browserScrollNeeded = false;
                        const float itemTop = static_cast<float>(m_browserSelected) * itemStep;
                        const float itemBot = itemTop + rowH;
                        const float scrollY = ImGui::GetScrollY();
                        const float viewH = ImGui::GetWindowHeight();
                        if (itemTop < scrollY + rowH * 0.5f)
                            ImGui::SetScrollY(std::max(0.0f, itemTop - rowH * 0.5f));
                        else if (itemBot > scrollY + viewH - rowH * 0.5f)
                            ImGui::SetScrollY(std::max(0.0f, itemBot - viewH + rowH * 0.5f));
                    }

                    ImGuiListClipper clipper;
                    clipper.Begin(static_cast<int>(m_browserEntries.size()), itemStep);
                    while (clipper.Step())
                    {
                        for (int idx = clipper.DisplayStart; idx < clipper.DisplayEnd; ++idx)
                        {
                            const std::size_t i = static_cast<std::size_t>(idx);
                            const auto& e = m_browserEntries[i];
                            const bool sel = (i == m_browserSelected);
                            const ImVec2 rPos = ImGui::GetCursorScreenPos();
                            const float rW = ImGui::GetContentRegionAvail().x;
                            char id[24]{};
                            std::snprintf(id, sizeof(id), "##BrRow%zu", i);
                            if (ImGui::InvisibleButton(id, { std::max(40.0f, rW), rowH }))
                                m_browserSelected = i;
                            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
                            {
                                m_browserSelected = i;
                                EnterBrowserSelected();
                            }

                            ImDrawList* cdl = ImGui::GetWindowDrawList();
                            const ImVec2 rMax{ rPos.x + rW, rPos.y + rowH };
                            if (sel)
                            {
                                cdl->AddRectFilled(rPos, rMax, theme.selBg.ToImU32(0.95f), 6.0f * scale);
                                cdl->AddRectFilled(rPos, { rPos.x + 4.5f * scale, rMax.y }, IM_COL32(72, 201, 176, 255), 3.0f * scale);
                            }
                            else if ((i & 1u) != 0)
                            {
                                cdl->AddRectFilled(rPos, rMax, theme.chassisBg.ToImU32(0.18f), 4.0f * scale);
                            }

                            // Papirus Teal icon on left
                            const float iconSize = 26.0f * scale;
                            drawPapirusIcon(cdl, { rPos.x + 24.0f * scale, rPos.y + rowH * 0.5f }, iconSize, e.kind, e.name);

                            // Format pill badge on right
                            const std::string& badgeStr = e.badge;
                            const ImVec2 bTs = ImGui::CalcTextSize(badgeStr.c_str());
                            const float bPadX = 9.0f * scale;
                            const float bH = 22.0f * scale;
                            const ImVec2 bMin{ rMax.x - bTs.x - bPadX * 2.0f - 10.0f * scale, rPos.y + (rowH - bH) * 0.5f };
                            const ImVec2 bMax{ rMax.x - 10.0f * scale, bMin.y + bH };
                            const bool isDirLike = (e.kind != Core::BrowserEntryKind::File);
                            const ImU32 pillBg = sel
                                ? IM_COL32(22, 160, 133, 190)
                                : (isDirLike ? IM_COL32(22, 160, 133, 55) : theme.btnBg.ToImU32(0.75f));
                            cdl->AddRectFilled(bMin, bMax, pillBg, 4.0f * scale);
                            cdl->AddText(
                                { bMin.x + bPadX, bMin.y + (bH - bTs.y) * 0.5f },
                                sel ? IM_COL32(255, 255, 255, 255) : theme.textPrimary.ToImU32(0.90f),
                                badgeStr.c_str());

                            // Entry name cleanly clipped between icon and badge
                            const float nameX = rPos.x + 48.0f * scale;
                            const float nameMaxX = bMin.x - 12.0f * scale;
                            const ImU32 nameCol = sel
                                ? theme.selFg.ToImU32(1.0f)
                                : (isDirLike ? theme.textHighlight.ToImU32(0.96f) : theme.lcdFg.ToImU32(0.95f));
                            cdl->PushClipRect({ nameX, rPos.y }, { nameMaxX, rMax.y }, true);
                            cdl->AddText(
                                { nameX, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f },
                                nameCol,
                                e.name.c_str());
                            cdl->PopClipRect();
                        }
                    }
                }
            }
            ImGui::EndChild();

        }
        ImGui::End();
    }
    else if (m_modal == ModalKind::RecursivePrompt)
    {
        const ImVec2 size{ 540.0f * scale, 210.0f * scale };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.46f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##RecursiveModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "ADD FOLDER", theme, true, scale);

            ImGui::SetCursorScreenPos({ pos.x + 18.0f * scale, pos.y + titleH + 16.0f * scale });
            ImGui::TextWrapped("This folder contains subfolders:\n%s", Core::TruncateMiddle(m_pendingRecursiveFolder, 58).c_str());
        }
        ImGui::End();
    }
    else if (m_modal == ModalKind::Preferences)
    {
        const std::vector<std::pair<std::string, std::string>> rows = {
            { "Theme", ActiveTheme().name },
            { "Winamp Skin Size", m_settings.skinScalePct <= 100u
                ? std::string("1x")
                : std::string(m_settings.skinScalePct >= 200u ? "2x" : "1.5x") + (m_settings.skinSmoothFilter ? " Smooth" : " Sharp") },
            { "Visualizer Mode", std::string(VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % Core::kVisualizerCount))) + " >" },
            { "Open Equalizer Overlay", m_settings.eqEnabled ? "EQ ON >" : "BYPASS >" },
            { "Repeat Mode", Core::RepeatModeLabel(m_playlist.repeat) },
            { "Shuffle", m_playlist.shuffle ? "ON" : "OFF" },
            { "Show Remaining Time", m_settings.showRemaining ? "ON" : "OFF" },
            { "VU Peak Hold", m_settings.vuPeakHold ? "ON" : "OFF" },
            { "Marquee Speed", std::to_string(m_settings.marqueeSpeed) },
            { "Seek Step (sec)", std::to_string(m_settings.seekStepSec) + "s" },
            { "Auto Resume", m_settings.autoResume ? "ON" : "OFF" },
            { "Remember Position", m_settings.rememberPosition ? "ON" : "OFF" },
            { "Remember Playlist", m_settings.rememberPlaylist ? "ON" : "OFF" },
            { "Controller Diagnostics (M0)", "OPEN >" },
        };

        const float rowH = 32.0f * scale;
        const ImVec2 size{ 620.0f * scale, (108.0f * scale) + static_cast<float>(rows.size()) * rowH };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.45f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##PrefsModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "MENU & PREFERENCES", theme, true, scale);

            for (std::size_t i = 0; i < rows.size(); ++i)
            {
                const ImVec2 rPos{ pos.x + 18.0f * scale, pos.y + titleH + 12.0f * scale + static_cast<float>(i) * rowH };
                const float rW = size.x - 36.0f * scale;
                const bool sel = (static_cast<int>(i) == m_prefsCursor);
                if (sel)
                    dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH - 2.0f }, theme.selBg.ToImU32(1.0f), 3.0f * scale);
                dl->AddText({ rPos.x + 10.0f * scale, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f },
                    sel ? theme.selFg.ToImU32(1.0f) : theme.textPrimary.ToImU32(1.0f),
                    rows[i].first.c_str());
                const ImVec2 vTs = ImGui::CalcTextSize(rows[i].second.c_str());
                dl->AddText({ rPos.x + rW - vTs.x - 10.0f * scale, rPos.y + (rowH - vTs.y) * 0.5f },
                    theme.lcdAccent.ToImU32(1.0f),
                    rows[i].second.c_str());
            }

            const std::string footer = m_availableUpdate.empty()
                ? "X-Amp v" + std::string(Core::kAppVersionString) +
                    "  |  " + Core::TruncateMiddle(Platform::Logger::LocalFolderPath().string(), 50)
                : "Update " + m_availableUpdate + ": github.com/marcelofrau/x-amp/releases";
            dl->AddText({ pos.x + 20.0f * scale, pos.y + size.y - 30.0f * scale }, theme.textMuted.ToImU32(1.0f), footer.c_str());
        }
        ImGui::End();
    }
}

void PlayerUi::RenderToastOverlay(ImDrawList* draw, std::uint32_t width, float scale)
{
    if (m_toastAlpha <= 0.01f || m_toastText.empty())
        return;

    const Theme& theme = ActiveTheme();
    const ImVec2 ts = ImGui::CalcTextSize(m_toastText.c_str());
    const float padX = 18.0f * scale;
    const float padY = 10.0f * scale;
    const float boxW = ts.x + padX * 2.0f;
    const float boxH = ts.y + padY * 2.0f;
    const float visSplitX = m_fullscreenStage ? static_cast<float>(width) : (static_cast<float>(width) * 0.645f);
    const float ease = 1.0f - (1.0f - m_toastAlpha) * (1.0f - m_toastAlpha);
    const float yPos = (m_fullscreenStage ? 58.0f : -18.0f) * scale + ease * (m_fullscreenStage ? 6.0f : 36.0f) * scale;
    const ImVec2 min{ (visSplitX - boxW) * 0.5f, yPos };
    const ImVec2 max{ min.x + boxW, min.y + boxH };

    draw->AddRectFilled(min, max, theme.lcdBg.ToImU32(0.92f * ease), 5.0f * scale);
    draw->AddRect(min, max, m_toastIsError ? theme.vuPeak.ToImU32(ease) : theme.lcdAccent.ToImU32(0.95f * ease), 5.0f * scale, 0, 1.8f);
    draw->AddText({ min.x + padX, min.y + padY },
        m_toastIsError ? theme.vuPeak.ToImU32(ease) : theme.textHighlight.ToImU32(ease),
        m_toastText.c_str());
}

void PlayerUi::UpdateAndRender(
    const M0OverlayContext& diagCtx,
    const Core::GamepadFrameState& pad,
    const KeyActions& keys,
    const VideoSurfaceInfo& video,
    float deltaSeconds,
    std::uint32_t width,
    std::uint32_t height,
    float uiScale)
{
    DrainProbeCommands();
    PollXFilesImport();
    m_engine.UpdateAnalyzerForUi(deltaSeconds);
    const auto snap = m_engine.Snapshot();
    SyncProbeSnapshot();

    // Auto-select video view & discover external subtitles in the video's folder whenever a new video loads
    if (snap.hasVideo)
    {
        if (snap.path != m_lastVideoPath)
        {
            m_lastVideoPath = snap.path;
            m_preferVideoView = true;
            m_stageFlash = 0.75f;
            RefreshFolderSubtitles(snap.path, true);
        }
    }
    else
    {
        m_lastVideoPath.clear();
        m_folderSubScanPath.clear();
        m_folderSubFiles.clear();
    }

    if (snap.trackEndedSeq != m_lastTrackEndedSeq)
    {
        m_lastTrackEndedSeq = snap.trackEndedSeq;
        PlayNext(true);
    }

    if (snap.state == Audio::PlaybackState::Error && !snap.errorMessage.empty() && snap.errorMessage != m_lastShownAudioError)
    {
        m_lastShownAudioError = snap.errorMessage;
        ShowToast(snap.errorMessage, true, 5.0f);
    }
    else if (snap.state != Audio::PlaybackState::Error)
    {
        m_lastShownAudioError.clear();
    }

    if (Core::Track* cur = m_playlist.CurrentTrack())
    {
        if (!cur->isDemo && snap.path == cur->path && !cur->probed && snap.durationSec > 0.0)
        {
            const bool isVideoTrack = snap.hasVideo || Core::IsVideoFormat(cur->path);
            cur->durationSec = snap.durationSec;
            cur->bitrateKbps = snap.bitrateKbps;
            cur->sampleRate = snap.sampleRate;
            cur->codec = snap.codec;
            if (!isVideoTrack)
            {
                if (!snap.title.empty()) cur->displayName = snap.title;
                if (!snap.artist.empty()) cur->artist = snap.artist;
            }
            cur->probed = true;
            m_playlistDirty = true;
        }
    }

    if (m_toastRemaining > 0.0f)
    {
        m_toastRemaining = std::max(0.0f, m_toastRemaining - deltaSeconds);
        m_toastAlpha = std::min(1.0f, m_toastAlpha + deltaSeconds * 7.0f);
    }
    else
    {
        m_toastAlpha = std::max(0.0f, m_toastAlpha - deltaSeconds * 4.5f);
    }

    // Skip VisualFx particle/aurora updates completely during video playback!
    if (!snap.hasVideo || !m_preferVideoView || m_modal == ModalKind::About)
        m_fx.Update(deltaSeconds, m_engine.Analyzer(), snap.state == Audio::PlaybackState::Playing);
    UpdateDeckPressAnim(deltaSeconds);
    if (m_pendingSeekTimer > 0.0f)
        m_pendingSeekTimer = std::max(0.0f, m_pendingSeekTimer - deltaSeconds);
    m_stageFlash = std::max(0.0f, m_stageFlash - deltaSeconds * 3.2f);

    m_marqueeOffset += static_cast<float>(m_settings.marqueeSpeed) * 9.0f * deltaSeconds;

    m_autosaveTimer += deltaSeconds;
    if (m_autosaveTimer >= 10.0f)
    {
        m_autosaveTimer = 0.0f;
        if (m_configDirty || snap.state == Audio::PlaybackState::Playing)
            SaveConfig(true);
        SavePlaylist(false);
    }

    // Wake cinema HUD on any controller/keyboard/pointer activity
    const bool pointerMoved = diagCtx.pointerActive &&
        (std::abs(diagCtx.pointerX - m_lastPointerX) > 2.0f || std::abs(diagCtx.pointerY - m_lastPointerY) > 2.0f);
    if (diagCtx.pointerActive)
    {
        m_lastPointerX = diagCtx.pointerX;
        m_lastPointerY = diagCtx.pointerY;
    }
    const bool anyInput =
        pad.pressed != 0 ||
        pad.repeatTriggers != 0 ||
        pad.leftTrigger > 0.1f ||
        pad.rightTrigger > 0.1f ||
        std::abs(pad.rightStickFilteredX) > 0.05f ||
        std::abs(pad.rightStickFilteredY) > 0.05f ||
        keys.up || keys.down || keys.left || keys.right ||
        keys.accept || keys.back || keys.playPause || keys.prevTrack || keys.nextTrack ||
        keys.mute || keys.cycleTheme || keys.cycleVis || keys.openVisPicker || keys.selectVis >= 0 ||
        keys.toggleFullscreen || keys.toggleEqOverlay || keys.openBrowser || keys.openPrefs ||
        pointerMoved || diagCtx.pointerDown;

    // Let explicit playback controls take precedence over the first-run timer.
    if (keys.accept || keys.back || keys.playPause || keys.stopPlayback ||
        keys.prevTrack || keys.nextTrack || diagCtx.pointerDown ||
        Core::HasButton(pad.pressed, Core::GamepadButton::A) ||
        Core::HasButton(pad.pressed, Core::GamepadButton::B) ||
        Core::HasButton(pad.pressed, Core::GamepadButton::LeftShoulder) ||
        Core::HasButton(pad.pressed, Core::GamepadButton::RightShoulder))
        m_firstRunAutoplay.Cancel();

    // Prevent the same-frame press that OPENED a modal (e.g. Menu button opening MainMenu)
    // from immediately being processed by HandleModalInput and closing it on the very same frame!
    const ModalKind modalBeforeGlobal = m_modal;
    if (m_modal != ModalKind::XFilesImport)
        HandleGlobalInput(pad, keys, snap, deltaSeconds);
    if (modalBeforeGlobal != ModalKind::None && m_modal != ModalKind::None)
        HandleModalInput(pad, keys);

    if (m_firstRunAutoplay.Advance(deltaSeconds) &&
        m_playlist.CurrentTrack() && snap.state != Audio::PlaybackState::Error)
        m_engine.Play();

    if (m_modal != m_lastModal)
    {
        m_lastModal = m_modal;
        m_modalAnim = 0.0f;
    }
    if (m_modal != ModalKind::None)
        m_modalAnim = std::min(1.0f, m_modalAnim + deltaSeconds * 6.5f);

    // Smooth Milkdrop-style visualizer title OSD fade
    if (m_visOsdTimer > 0.0f)
    {
        m_visOsdTimer = std::max(0.0f, m_visOsdTimer - deltaSeconds);
        m_visOsdAlpha = std::min(1.0f, m_visOsdAlpha + deltaSeconds * 7.5f);
    }
    else if (m_visOsdAlpha > 0.0f)
    {
        m_visOsdAlpha = std::max(0.0f, m_visOsdAlpha - deltaSeconds * 2.2f);
    }

    // Visualizer Auto-Cycle timer (when enabled, audio playing, and no modal open)
    if (m_settings.visAutoCycleSec > 0 &&
        m_modal == ModalKind::None &&
        snap.state == Audio::PlaybackState::Playing &&
        !(snap.hasVideo && m_preferVideoView))
    {
        m_visAutoCycleTimer += deltaSeconds;
        if (m_visAutoCycleTimer >= static_cast<float>(m_settings.visAutoCycleSec))
        {
            m_visAutoCycleTimer = 0.0f;
            const int targetCat = (m_settings.visFavoritesMask != 0)
                ? static_cast<int>(VisualizerCategory::Favorites)
                : static_cast<int>(VisualizerCategory::All);
            PickRandomVisualizer(targetCat);
        }
    }

    // Smooth Fullscreen cinema expansion + auto-hiding HUD
    const float fsTarget = m_fullscreenStage ? 1.0f : 0.0f;
    m_fullscreenAnim += (fsTarget - m_fullscreenAnim) * std::min(1.0f, deltaSeconds * 11.0f);
    if (std::abs(fsTarget - m_fullscreenAnim) < 0.002f)
        m_fullscreenAnim = fsTarget;

    if (m_fullscreenStage)
    {
        if (anyInput || m_modal != ModalKind::None || snap.state != Audio::PlaybackState::Playing)
            m_fullscreenHudTimer = 3.8f;
        else
            m_fullscreenHudTimer = std::max(0.0f, m_fullscreenHudTimer - deltaSeconds);

        const float hudTarget = (m_fullscreenHudTimer > 0.0f || m_modal != ModalKind::None) ? 1.0f : 0.0f;
        m_fullscreenHudAlpha += (hudTarget - m_fullscreenHudAlpha) * std::min(1.0f, deltaSeconds * (hudTarget > 0.5f ? 9.0f : 3.0f));
    }
    else
    {
        m_fullscreenHudAlpha = 1.0f;
    }

    if (m_modal == ModalKind::M0Diagnostics)
    {
        m_m0Overlay.Render(diagCtx, pad, deltaSeconds);
        return;
    }

    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float legendH = std::clamp(48.0f * uiScale, 38.0f, 58.0f);
    const float mainH = std::max(240.0f, h - legendH);

    // Covers the whole window, so the player underneath is not drawn.
    if (m_modal == ModalKind::About)
    {
        RenderAbout(deltaSeconds, w, h, uiScale);
        RenderLegendFooter(ImGui::GetForegroundDrawList(), { 0.0f, mainH }, { w, h }, snap, uiScale);
        RenderToastOverlay(ImGui::GetForegroundDrawList(), width, uiScale);
        return;
    }

    // Smoothly interpolate from 2/3 Left + 1/3 Right split -> 100% edge-to-edge Fullscreen cinema
    const float dockPad = 10.0f * uiScale;
    const float dockGap = 10.0f * uiScale;
    const bool useWinampSkinDock = m_activeSkin.has_value() && m_activeSkinTextureId != 0 &&
        m_activeSkin->HasSheet(Core::SkinSheet::Main);
    const float winampScale = WinampScale(uiScale);
    const float winampDeckW = 275.0f * winampScale;
    const float normalSplitX = useWinampSkinDock
        ? std::round(w - (winampDeckW + dockPad * 2.0f))
        : std::round(w * 0.645f);
    m_dockSlide += ((RightFlyoutOpen() ? 1.0f : 0.0f) - m_dockSlide) * std::min(1.0f, deltaSeconds * 12.0f);
    if (std::abs((RightFlyoutOpen() ? 1.0f : 0.0f) - m_dockSlide) < 0.002f)
        m_dockSlide = RightFlyoutOpen() ? 1.0f : 0.0f;
    float flyoutW = std::clamp(440.0f * uiScale, 340.0f, w * 0.42f);
    if (m_modal == ModalKind::AudioTracks)
        flyoutW = std::clamp(480.0f * uiScale, 360.0f, w * 0.45f);
    else if (m_modal == ModalKind::SubtitleTracks)
        flyoutW = std::clamp(500.0f * uiScale, 380.0f, w * 0.46f);
    const float splitX = std::round(
        normalSplitX + (w - normalSplitX) * m_fullscreenAnim - flyoutW * m_dockSlide * (1.0f - m_fullscreenAnim));
    m_dockLeft = splitX;
    const float stageH = mainH + (h - mainH) * m_fullscreenAnim;
    const float dockW = w - normalSplitX;

    const ImGuiWindowFlags rootFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoBackground;

    ImGui::SetNextWindowPos({ 0.0f, 0.0f }, ImGuiCond_Always);
    ImGui::SetNextWindowSize({ w, h }, ImGuiCond_Always);
    if (ImGui::Begin("##XAmpPlayerRoot", nullptr, rootFlags))
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();

        // Full-bleed Visualizer / Video stage (2/3 width normally, 100% width x height in Fullscreen!)
        const float stageHudAlpha = m_fullscreenStage ? m_fullscreenHudAlpha : 1.0f;
        RenderVisualizerCanvas(draw, { 0.0f, 0.0f }, { splitX, stageH }, snap, video, stageHudAlpha, uiScale);

        // Right column: Winamp Classic Deck (or Native Compact Deck) + Playlist filling all remaining height!
        if (m_fullscreenAnim < 0.995f)
        {
            const Theme& theme = ActiveTheme();
            draw->AddRectFilled({ splitX, 0.0f }, { w, mainH }, theme.bgOuter.ToImU32(1.0f));
            draw->AddLine({ splitX, 0.0f }, { splitX, mainH }, theme.bevelHi.ToImU32(0.45f), 1.5f);

            const float dockX0 = std::round(splitX + dockPad);
            const float dockX1 = splitX + dockW - dockPad;

            // The pointer must not reach the player through an open window.
            const bool dockInert = m_modal != ModalKind::None;
            ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0f);
            ImGui::BeginDisabled(dockInert);
            draw->PushClipRect({ splitX, 0.0f }, { w, mainH }, true);
            if (useWinampSkinDock)
            {
                const float deckH = 116.0f * winampScale;
                const float deckY = std::round(dockPad);
                RenderWinampClassicDeck(draw, { dockX0, deckY }, winampScale, snap);
                // Seamless classic Winamp stack (deck directly above playlist, filling all remaining height).
                RenderPlaylistDock(draw, { dockX0, deckY + deckH }, { dockX0 + winampDeckW, std::round(mainH - dockPad) }, snap, uiScale);
            }
            else
            {
                const float deckH = std::clamp(std::round(296.0f * uiScale), 266.0f * uiScale, mainH * 0.44f);
                RenderCompactDeck(draw, { dockX0, dockPad }, { dockX1, dockPad + deckH }, snap, uiScale);
                RenderPlaylistDock(draw, { dockX0, dockPad + deckH + dockGap }, { dockX1, mainH - dockPad }, snap, uiScale);
            }
            draw->PopClipRect();
            ImGui::EndDisabled();
            ImGui::PopStyleVar();
        }

        // Fullscreen Cinema Playback OSD (auto-hides after inactivity, replaces plain bottom legend!)
        if (m_fullscreenStage && m_modal == ModalKind::None && m_fullscreenHudAlpha > 0.02f)
        {
            RenderFullscreenPlaybackOsd(draw, width, height, snap, m_fullscreenHudAlpha, uiScale);
        }

        RenderActiveModal(diagCtx, pad, deltaSeconds, width, height, uiScale);

        // Bottom Xbox Legend Bar (visible in split view & modals; replaced by Cinema Playback OSD in Fullscreen!)
        if (!m_fullscreenStage || m_modal != ModalKind::None)
        {
            RenderLegendFooter(
                ImGui::GetForegroundDrawList(),
                { 0.0f, mainH },
                { w, h },
                snap,
                uiScale);
        }

        RenderToastOverlay(ImGui::GetForegroundDrawList(), width, uiScale);
    }
    ImGui::End();
}
}
