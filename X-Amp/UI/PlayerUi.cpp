#include "PlayerUi.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Formats.h"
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
}

PlayerUi::PlayerUi(Audio::AudioEngine& engine)
    : m_engine(engine)
{
}

const Theme& PlayerUi::ActiveTheme() const noexcept
{
    return ThemeByIndex(m_settings.themeIdx);
}

bool PlayerUi::ConsumeThemeChanged() noexcept
{
    const bool changed = m_themeChanged;
    m_themeChanged = false;
    return changed;
}

void PlayerUi::ShowToast(std::string text, bool isError, float durationSec)
{
    m_toastText = std::move(text);
    m_toastIsError = isError;
    m_toastRemaining = durationSec;
}

void PlayerUi::Initialize()
{
    LoadPersistence();
    PushSettingsToEngine();

    if (m_playlist.Tracks().empty() && m_settings.autoLoadDemos)
    {
        const std::size_t count = m_playlist.LoadDemoTracks();
        m_playlistDirty = true;
        ShowToast(std::to_string(count) + " built-in demos ready — Press A to play", false, 4.5f);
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
        PlayTrackAt(startIdx, autoPlay, startPos);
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
            if (skipped > 0)
                ShowToast("Skipped " + std::to_string(skipped) + " missing track(s)", true, 4.0f);
        }
    }
}

void PlayerUi::SaveConfig(bool force)
{
    if (!force && !m_configDirty)
        return;
    const auto local = Platform::Logger::LocalFolderPath();
    if (local.empty())
        return;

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
    }
    else
    {
        Platform::Logger::Error("config", "failed saving config.ini: " + err);
        ShowToast("Could not save settings", true);
    }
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
    m_engine.SetVolume(m_settings.volume);
    m_engine.SetBalance(m_settings.balance);
    m_engine.SetMuted(m_settings.muted);
    m_engine.SetEq(m_settings.eqEnabled, m_settings.eqPreset, m_settings.eqPreamp, m_settings.eqBands);
    m_themeChanged = true;
}

void PlayerUi::PlayTrackAt(std::size_t index, bool autoPlay, double startPosSec)
{
    if (index >= m_playlist.Tracks().size())
        return;

    m_playlist.currentIdx = index;
    m_playlist.selectedIdx = index;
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
    m_engine.SeekSeconds(std::max(0.0, snap.positionSec + deltaSec));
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

void PlayerUi::CycleFocusRegion()
{
    switch (m_focus)
    {
    case FocusRegion::Deck:       m_focus = FocusRegion::Playlist; break;
    case FocusRegion::Playlist:   m_focus = FocusRegion::Visualizer; break;
    case FocusRegion::Visualizer: m_focus = FocusRegion::Deck; break;
    }
}

void PlayerUi::ToggleFullscreenStage()
{
    m_fullscreenStage = !m_fullscreenStage;
    m_fullscreenHudTimer = 3.8f;
    m_stageFlash = 0.85f;
    ShowToast(m_fullscreenStage ? "Fullscreen Cinema ON" : "Fullscreen Cinema OFF", false, 2.2f);
}

void PlayerUi::CycleStageView(bool hasVideo, int direction)
{
    const int dir = direction >= 0 ? 1 : -1;
    if (hasVideo)
    {
        // Order: Video (-1) <-> FFT (0) <-> TRK (1) <-> CRT (2) <-> WFL (3)
        int slot = m_preferVideoView ? 0 : (static_cast<int>(m_settings.visMode % 4u) + 1);
        slot = (slot + 5 + dir) % 5;
        if (slot == 0)
        {
            m_preferVideoView = true;
            m_stageFlash = 0.9f;
            ShowToast("Stage: Video");
        }
        else
        {
            m_preferVideoView = false;
            m_settings.visMode = static_cast<std::uint8_t>(slot - 1);
            m_configDirty = true;
            m_stageFlash = 1.0f;
            ShowToast(std::string("Visualizer: ") + VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
        }
    }
    else
    {
        m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 4 + dir) % 4);
        m_configDirty = true;
        m_stageFlash = 1.0f;
        ShowToast(std::string("Visualizer: ") + VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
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

void PlayerUi::EnterBrowserSelected()
{
    if (m_browserSelected >= m_browserEntries.size())
        return;

    const auto entry = m_browserEntries[m_browserSelected];
    switch (entry.kind)
    {
    case Core::BrowserEntryKind::Parent:
    {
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
        break;
    }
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

    if (keys.toggleDiagnostics)
    {
        m_modal = (m_modal == ModalKind::M0Diagnostics) ? ModalKind::None : ModalKind::M0Diagnostics;
        return;
    }

    // Global transport always available (LB/RB/L3) except inside M0 diagnostics
    if (m_modal != ModalKind::M0Diagnostics)
    {
        if (HasButton(pad.pressed, GamepadButton::LeftShoulder) || keys.prevTrack)
        {
            TriggerDeckPress(DeckButton::Prev);
            PlayPrev();
        }
        if (HasButton(pad.pressed, GamepadButton::RightShoulder) || keys.nextTrack)
        {
            TriggerDeckPress(DeckButton::Next);
            PlayNext(false);
        }
        if (HasButton(pad.pressed, GamepadButton::LeftThumbstick) || keys.mute)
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

    if (HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs)
    {
        m_modal = ModalKind::Preferences;
        m_prefsCursor = 0;
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::View) || keys.toggleFullscreen)
    {
        ToggleFullscreenStage();
        return;
    }
    if (keys.cycleFocus && !m_fullscreenStage)
    {
        CycleFocusRegion();
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::RightThumbstick) || keys.cycleTheme)
    {
        m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
        m_themeChanged = true;
        m_configDirty = true;
        m_stageFlash = 1.0f;
        ShowToast(std::string("Theme: ") + ActiveTheme().name);
    }
    if (keys.cycleVis)
    {
        CycleStageView(snap.hasVideo, 1);
    }
    if (keys.selectVis >= 0 && keys.selectVis < 4)
    {
        m_preferVideoView = false;
        m_settings.visMode = static_cast<std::uint8_t>(keys.selectVis);
        m_configDirty = true;
        m_stageFlash = 1.0f;
        ShowToast(std::string("Visualizer: ") + VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode)));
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
    if (keys.openBrowser)
    {
        TriggerDeckPress(DeckButton::Eject);
        OpenBrowserModal();
        return;
    }
    if (keys.stopPlayback)
    {
        TriggerDeckPress(DeckButton::Stop);
        m_engine.Stop();
    }
    if (keys.playPause)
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

    // Continuous trigger seek (always active in Fullscreen, or outside Playlist paging)
    if (m_fullscreenStage || m_focus != FocusRegion::Playlist)
    {
        const bool lt = HasButton(pad.held, GamepadButton::LeftTrigger);
        const bool rt = HasButton(pad.held, GamepadButton::RightTrigger);
        if (lt != rt)
        {
            TriggerDeckPress(rt ? DeckButton::FastForward : DeckButton::Rewind, 0.08f);
            m_triggerHoldSec += dt;
            const double rate = m_triggerHoldSec >= 1.5f ? 6.0 : 2.0;
            SeekByDelta((rt ? rate : -rate) * static_cast<double>(dt));
        }
        else
        {
            m_triggerHoldSec = 0.0f;
        }
    }

    // Right stick analog Volume / Balance (always available in Fullscreen, Deck & Visualizer)
    if ((m_fullscreenStage || m_focus == FocusRegion::Deck || m_focus == FocusRegion::Visualizer) && pad.connected)
    {
        if (std::abs(pad.rightStickFilteredY) > 0.01f)
        {
            m_volAccum += pad.rightStickFilteredY * 40.0f * dt;
            const int delta = static_cast<int>(m_volAccum);
            if (delta != 0)
            {
                m_volAccum -= static_cast<float>(delta);
                const int nextVol = std::clamp(static_cast<int>(m_settings.volume) + delta, 0, 100);
                if (nextVol != static_cast<int>(m_settings.volume))
                {
                    m_settings.volume = static_cast<std::uint32_t>(nextVol);
                    m_engine.SetVolume(m_settings.volume);
                    m_configDirty = true;
                }
            }
        }
        if (std::abs(pad.rightStickFilteredX) > 0.01f)
        {
            m_balAccum += pad.rightStickFilteredX * 80.0f * dt;
            const int delta = static_cast<int>(m_balAccum);
            if (delta != 0)
            {
                m_balAccum -= static_cast<float>(delta);
                const int nextBal = std::clamp(m_settings.balance + delta, -100, 100);
                if (nextBal != m_settings.balance)
                {
                    m_settings.balance = nextBal;
                    m_engine.SetBalance(m_settings.balance);
                    m_configDirty = true;
                }
            }
        }
    }
}

void PlayerUi::HandleRegionInput(
    const Core::GamepadFrameState& pad,
    const KeyActions& keys,
    const Audio::PlaybackSnapshot& snap,
    float)
{
    if (m_modal != ModalKind::None)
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
    const bool pressY = HasButton(pad.pressed, GamepadButton::Y) || keys.openActions;

    // Dedicated Fullscreen Cinema input mapping (controls Video or Visualizer edge-to-edge)
    if (m_fullscreenStage)
    {
        if (pressB)
        {
            ToggleFullscreenStage();
            return;
        }
        if (pressA)
        {
            if (m_playlist.Tracks().empty())
                ShowToast("Playlist empty — Press X to browse");
            else if (!m_playlist.currentIdx)
                PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
            else
                m_engine.TogglePlayPause();
        }
        if (left) CycleStageView(snap.hasVideo, -1);
        if (right) CycleStageView(snap.hasVideo, 1);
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
        if (pressX) OpenBrowserModal();
        if (pressY) m_modal = ModalKind::Equalizer;
        return;
    }

    switch (m_focus)
    {
    case FocusRegion::Deck:
        if (pressA)
        {
            if (m_playlist.Tracks().empty())
            {
                ShowToast("Playlist empty — Press X to browse or Menu to load demos");
            }
            else if (!m_playlist.currentIdx)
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
        if (pressB)
        {
            TriggerDeckPress(DeckButton::Stop);
            m_engine.Stop();
        }
        if (pressX)
        {
            TriggerDeckPress(DeckButton::Eject);
            OpenBrowserModal();
        }
        if (pressY)
        {
            TriggerDeckPress(DeckButton::Eq);
            m_modal = ModalKind::Equalizer;
        }
        if (left)
        {
            TriggerDeckPress(DeckButton::Rewind);
            SeekByDelta(-static_cast<double>(m_settings.seekStepSec));
        }
        if (right)
        {
            TriggerDeckPress(DeckButton::FastForward);
            SeekByDelta(static_cast<double>(m_settings.seekStepSec));
        }
        if (down) m_focus = FocusRegion::Playlist;
        if (up) m_focus = FocusRegion::Visualizer;
        break;

    case FocusRegion::Playlist:
    {
        const std::size_t n = m_playlist.Tracks().size();
        if (n > 0)
        {
            if (up)
            {
                if (m_playlist.selectedIdx > 0) --m_playlist.selectedIdx;
                else m_focus = FocusRegion::Deck;
            }
            if (down && m_playlist.selectedIdx + 1 < n) ++m_playlist.selectedIdx;
            if (HasButton(pad.pressed, GamepadButton::LeftTrigger))
                m_playlist.selectedIdx = m_playlist.selectedIdx > 8 ? (m_playlist.selectedIdx - 8) : 0;
            if (HasButton(pad.pressed, GamepadButton::RightTrigger))
                m_playlist.selectedIdx = std::min(n - 1, m_playlist.selectedIdx + 8);
            if (pressA)
            {
                TriggerDeckPress(DeckButton::Play);
                PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
            }
        }
        else if (up)
        {
            m_focus = FocusRegion::Deck;
        }
        if (pressX)
        {
            TriggerDeckPress(DeckButton::Shuffle);
            m_playlist.shuffle = !m_playlist.shuffle;
            m_configDirty = true;
            ShowToast(m_playlist.shuffle ? "Shuffle ON" : "Shuffle OFF");
        }
        if (pressY)
        {
            m_modal = ModalKind::PlaylistActions;
            m_menuCursor = 0;
        }
        if (left) m_focus = FocusRegion::Visualizer;
        if (pressB) m_focus = FocusRegion::Deck;
        break;
    }

    case FocusRegion::Visualizer:
        if (pressA || right) CycleStageView(snap.hasVideo, 1);
        if (left) CycleStageView(snap.hasVideo, -1);
        if (pressX)
        {
            m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
            m_themeChanged = true;
            m_configDirty = true;
            m_stageFlash = 1.0f;
            ShowToast(std::string("Theme: ") + ActiveTheme().name);
        }
        if (pressY) m_modal = ModalKind::Equalizer;
        if (pressB || down) m_focus = FocusRegion::Deck;
        break;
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
            }
            return;
        }
        if (!m_browserEntries.empty())
        {
            if (up && m_browserSelected > 0) --m_browserSelected;
            if (down && m_browserSelected + 1 < m_browserEntries.size()) ++m_browserSelected;
            if (HasButton(pad.pressed, GamepadButton::LeftTrigger))
                m_browserSelected = m_browserSelected > 8 ? (m_browserSelected - 8) : 0;
            if (HasButton(pad.pressed, GamepadButton::RightTrigger))
                m_browserSelected = std::min(m_browserEntries.size() - 1, m_browserSelected + 8);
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
        if (pressB || pressMenu) { m_modal = ModalKind::None; return; }
        if (up) m_menuCursor = (m_menuCursor + kItemCount - 1) % kItemCount;
        if (down) m_menuCursor = (m_menuCursor + 1) % kItemCount;
        if (pressA)
        {
            switch (m_menuCursor)
            {
            case 0:
                if (!m_playlist.Tracks().empty()) PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
                break;
            case 1:
                m_playlist.RemoveSelected();
                m_playlistDirty = true;
                break;
            case 2:
            {
                const std::size_t n = m_playlist.RemoveSelectedFolder();
                if (n > 0) m_playlistDirty = true;
                ShowToast("Removed " + std::to_string(n) + " track(s)");
                break;
            }
            case 3:
                m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
                m_configDirty = true;
                break;
            case 4:
                m_playlist.shuffle = !m_playlist.shuffle;
                m_configDirty = true;
                break;
            case 5:
            {
                const std::size_t added = m_playlist.LoadDemoTracks();
                if (added > 0) m_playlistDirty = true;
                ShowToast("Loaded " + std::to_string(added) + " demo track(s)");
                break;
            }
            case 6:
                m_engine.Stop();
                m_playlist.Clear();
                m_playlistDirty = true;
                ShowToast("Playlist cleared");
                break;
            }
            m_modal = ModalKind::None;
        }
        break;
    }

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
                m_settings.themeIdx = (m_settings.themeIdx + AllThemes().size() + static_cast<std::size_t>(delta)) % AllThemes().size();
                m_themeChanged = true;
                break;
            case 1:
                m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 4 + delta) % 4);
                break;
            case 2:
                m_modal = ModalKind::Equalizer;
                return;
            case 3:
                m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
                break;
            case 4:
                m_playlist.shuffle = !m_playlist.shuffle;
                break;
            case 5: m_settings.showRemaining = !m_settings.showRemaining; break;
            case 6: m_settings.vuPeakHold = !m_settings.vuPeakHold; break;
            case 7: m_settings.marqueeSpeed = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.marqueeSpeed) + delta, 0, 24)); break;
            case 8: m_settings.seekStepSec = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.seekStepSec) + delta, 1, 60)); break;
            case 9: m_settings.autoResume = !m_settings.autoResume; break;
            case 10: m_settings.rememberPosition = !m_settings.rememberPosition; break;
            case 11: m_settings.rememberPlaylist = !m_settings.rememberPlaylist; break;
            case 12:
            {
                const std::size_t added = m_playlist.LoadDemoTracks();
                if (added > 0) m_playlistDirty = true;
                ShowToast("Loaded " + std::to_string(added) + " demo track(s)");
                break;
            }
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
    const bool focused = (m_modal == ModalKind::None && (m_focus == FocusRegion::Visualizer || m_fullscreenStage));

    std::string title = snap.title;
    if (title.empty())
    {
        if (const Core::Track* cur = m_playlist.CurrentTrack())
            title = cur->displayName;
        else
            title = "X-AMP";
    }
    std::string subtitle = snap.artist;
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
        // Cinema obsidian backdrop with subtle reactive theme ambilight glow behind the video frame
        draw->AddRectFilled(min, max, IM_COL32(6, 8, 12, 255));
        const float glowA = 0.08f + m_fx.beatPulse * 0.10f;
        draw->AddRectFilledMultiColor(
            min, { max.x, min.y + (max.y - min.y) * 0.35f },
            theme.lcdAccent.ToImU32(glowA), theme.lcdAccent.ToImU32(glowA),
            theme.lcdAccent.ToImU32(0.0f), theme.lcdAccent.ToImU32(0.0f));
        draw->AddRectFilledMultiColor(
            { min.x, max.y - (max.y - min.y) * 0.25f }, max,
            theme.lcdFg.ToImU32(0.0f), theme.lcdFg.ToImU32(0.0f),
            theme.lcdFg.ToImU32(glowA * 0.7f), theme.lcdFg.ToImU32(glowA * 0.7f));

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
        }
        else
        {
            const char* loadingTxt = "DECODING VIDEO STREAM...";
            const ImVec2 lTs = ImGui::CalcTextSize(loadingTxt);
            draw->AddText(
                { (min.x + max.x - lTs.x) * 0.5f, (min.y + max.y - lTs.y) * 0.5f },
                theme.lcdAccent.ToImU32(0.85f),
                loadingTxt);
        }
    }
    else
    {
        // Full-bleed borderless wallpaper canvas with live particles, aurora & CRT FX!
        RenderVisualizerStage(
            draw,
            min,
            max,
            static_cast<VisualizerMode>(m_settings.visMode % 4u),
            m_engine.Analyzer(),
            m_fx,
            theme,
            m_settings.vuPeakHold,
            title,
            subtitle,
            scale);
    }

    // Subtle luminous sweep flash when switching visualizer, video, fullscreen, or theme
    if (m_stageFlash > 0.01f)
    {
        const float sweepX = min.x + (1.0f - m_stageFlash) * (max.x - min.x);
        const float sweepW = 140.0f * scale;
        draw->AddRectFilledMultiColor(
            { sweepX - sweepW, min.y }, { sweepX, max.y },
            theme.lcdAccent.ToImU32(0.0f), theme.lcdAccent.ToImU32(m_stageFlash * 0.22f),
            theme.lcdAccent.ToImU32(m_stageFlash * 0.22f), theme.lcdAccent.ToImU32(0.0f));
        draw->AddRectFilled(min, max, theme.textHighlight.ToImU32(m_stageFlash * 0.06f));
    }

    // Floating translucent HUD pills (auto-fades cleanly in Fullscreen cinema mode!)
    if (hudAlpha > 0.02f)
    {
        const float hudX0 = min.x + 24.0f * scale;
        const float hudY0 = min.y + 18.0f * scale;
        const float chipH = 30.0f * scale;
        const float chipW = 62.0f * scale;

        float cx = hudX0;

        // [VID] chip shown whenever the active track has a video stream
        if (snap.hasVideo)
        {
            const bool active = m_preferVideoView;
            const ImVec2 cMin{ cx, hudY0 };
            const ImVec2 cMax{ cx + chipW, hudY0 + chipH };

            ImGui::SetCursorScreenPos(cMin);
            if (ImGui::InvisibleButton("##StageVid", { chipW, chipH }))
            {
                m_preferVideoView = true;
                m_stageFlash = 0.85f;
            }
            const bool hov = ImGui::IsItemHovered();

            draw->AddRectFilled(
                cMin, cMax,
                active ? theme.selBg.ToImU32(0.92f * hudAlpha) : (hov ? theme.chassisBg.ToImU32(0.78f * hudAlpha) : theme.lcdBg.ToImU32(0.65f * hudAlpha)),
                5.0f * scale);
            draw->AddRect(
                cMin, cMax,
                active ? theme.lcdFg.ToImU32(hudAlpha) : theme.bevelHi.ToImU32(0.4f * hudAlpha),
                5.0f * scale,
                0,
                active ? 1.8f : 1.0f);

            const char* lbl = "VID";
            const ImVec2 ts = ImGui::CalcTextSize(lbl);
            draw->AddText(
                { cMin.x + (chipW - ts.x) * 0.5f, cMin.y + (chipH - ts.y) * 0.5f },
                active ? theme.textHighlight.ToImU32(hudAlpha) : theme.lcdFg.ToImU32(0.9f * hudAlpha),
                lbl);
            cx += chipW + 8.0f * scale;
        }

        for (std::uint8_t i = 0; i < 4; ++i)
        {
            const auto mode = static_cast<VisualizerMode>(i);
            const bool active = (!showingVideo) && ((m_settings.visMode % 4u) == i);
            const ImVec2 cMin{ cx, hudY0 };
            const ImVec2 cMax{ cx + chipW, hudY0 + chipH };

            ImGui::SetCursorScreenPos(cMin);
            char id[24]{};
            std::snprintf(id, sizeof(id), "##StageVis%u", static_cast<unsigned>(i));
            if (ImGui::InvisibleButton(id, { chipW, chipH }))
            {
                m_preferVideoView = false;
                m_settings.visMode = i;
                m_configDirty = true;
                m_stageFlash = 0.85f;
            }
            const bool hov = ImGui::IsItemHovered();

            draw->AddRectFilled(
                cMin, cMax,
                active ? theme.selBg.ToImU32(0.88f * hudAlpha) : (hov ? theme.chassisBg.ToImU32(0.75f * hudAlpha) : theme.lcdBg.ToImU32(0.62f * hudAlpha)),
                5.0f * scale);
            draw->AddRect(
                cMin, cMax,
                active ? (focused ? theme.lcdFg.ToImU32(hudAlpha) : theme.lcdAccent.ToImU32(0.95f * hudAlpha)) : theme.bevelHi.ToImU32(0.35f * hudAlpha),
                5.0f * scale,
                0,
                active ? 1.6f : 1.0f);

            const char* lbl = VisualizerModeShortName(mode);
            const ImVec2 ts = ImGui::CalcTextSize(lbl);
            draw->AddText(
                { cMin.x + (chipW - ts.x) * 0.5f, cMin.y + (chipH - ts.y) * 0.5f },
                active ? theme.textHighlight.ToImU32(hudAlpha) : theme.textMuted.ToImU32(0.9f * hudAlpha),
                lbl);
            cx += chipW + 8.0f * scale;
        }

        // Top-right Fullscreen pill (with embedded Xbox View glyph!)
        const char* fsLabel = m_fullscreenStage ? "EXIT" : "FULL";
        const ImVec2 fsTs = ImGui::CalcTextSize(fsLabel);
        const float glyphH = 18.0f * scale;
        const float fsW = fsTs.x + glyphH + 34.0f * scale;
        const ImVec2 fsMin{ max.x - 24.0f * scale - fsW, hudY0 };
        const ImVec2 fsMax{ max.x - 24.0f * scale, hudY0 + chipH };
        ImGui::SetCursorScreenPos(fsMin);
        if (ImGui::InvisibleButton("##StageFullscreen", { fsW, chipH }))
            ToggleFullscreenStage();
        const bool fsHov = ImGui::IsItemHovered();

        draw->AddRectFilled(
            fsMin, fsMax,
            m_fullscreenStage ? theme.selBg.ToImU32(0.90f * hudAlpha) : (fsHov ? theme.chassisBg.ToImU32(0.82f * hudAlpha) : theme.lcdBg.ToImU32(0.68f * hudAlpha)),
            5.0f * scale);
        draw->AddRect(
            fsMin, fsMax,
            (m_fullscreenStage || fsHov) ? theme.lcdFg.ToImU32(0.95f * hudAlpha) : theme.lcdAccent.ToImU32(0.70f * hudAlpha),
            5.0f * scale, 0, 1.4f);

        const float gw = DrawXboxGlyph(draw, { fsMin.x + 10.0f * scale, fsMin.y + (chipH - glyphH) * 0.5f }, glyphH, XboxGlyph::View, theme);
        draw->AddText(
            { fsMin.x + 10.0f * scale + gw + 7.0f * scale, fsMin.y + (chipH - fsTs.y) * 0.5f },
            m_fullscreenStage ? theme.textHighlight.ToImU32(hudAlpha) : theme.lcdFg.ToImU32(0.95f * hudAlpha),
            fsLabel);

        // Theme badge pill immediately to the left of Fullscreen pill
        const std::string themeBadge = std::string(theme.shortTag);
        const ImVec2 tTs = ImGui::CalcTextSize(themeBadge.c_str());
        const float tW = tTs.x + 24.0f * scale;
        const ImVec2 tMin{ fsMin.x - 10.0f * scale - tW, hudY0 };
        const ImVec2 tMax{ fsMin.x - 10.0f * scale, hudY0 + chipH };
        ImGui::SetCursorScreenPos(tMin);
        if (ImGui::InvisibleButton("##StageTheme", { tW, chipH }))
        {
            m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
            m_themeChanged = true;
            m_configDirty = true;
            m_stageFlash = 0.85f;
        }
        draw->AddRectFilled(tMin, tMax, theme.lcdBg.ToImU32(0.62f * hudAlpha), 5.0f * scale);
        draw->AddRect(tMin, tMax, focused ? theme.lcdAccent.ToImU32(0.85f * hudAlpha) : theme.bevelHi.ToImU32(0.4f * hudAlpha), 5.0f * scale, 0, 1.2f);
        draw->AddText({ tMin.x + 12.0f * scale, tMin.y + (chipH - tTs.y) * 0.5f }, theme.lcdAccent.ToImU32(0.95f * hudAlpha), themeBadge.c_str());

        // Cinema Fullscreen centered track & progress pill (only when enough width between left & right pills)
        if (m_fullscreenStage && (tMin.x - cx) > 220.0f * scale)
        {
            const std::string timeStr = FormatMmSs(snap.positionSec) + " / " + (snap.durationSec > 0.01 ? FormatMmSs(snap.durationSec) : "--:--");
            const std::string infoLine = title + "   ·   " + timeStr;
            const ImVec2 iTs = ImGui::CalcTextSize(infoLine.c_str());
            const float availCenterW = (tMin.x - cx) - 24.0f * scale;
            const float pillW = std::min(availCenterW, iTs.x + 36.0f * scale);
            const float pillX = cx + ((tMin.x - cx) - pillW) * 0.5f;
            const ImVec2 pMin{ pillX, hudY0 };
            const ImVec2 pMax{ pillX + pillW, hudY0 + chipH };

            draw->AddRectFilled(pMin, pMax, theme.lcdBg.ToImU32(0.76f * hudAlpha), 5.0f * scale);
            draw->AddRect(pMin, pMax, theme.bevelHi.ToImU32(0.42f * hudAlpha), 5.0f * scale, 0, 1.0f);

            draw->PushClipRect({ pMin.x + 10.0f * scale, pMin.y }, { pMax.x - 10.0f * scale, pMax.y }, true);
            draw->AddText(
                { pMin.x + std::max(10.0f * scale, (pillW - iTs.x) * 0.5f), pMin.y + (chipH - iTs.y) * 0.5f - 1.5f * scale },
                theme.textHighlight.ToImU32(hudAlpha),
                infoLine.c_str());
            draw->PopClipRect();

            // Thin luminous progress hairline along bottom of cinema pill
            const float prog = (snap.durationSec > 0.01) ? static_cast<float>(std::clamp(snap.positionSec / snap.durationSec, 0.0, 1.0)) : 0.0f;
            const float barY = pMax.y - 3.0f * scale;
            draw->AddLine({ pMin.x + 6.0f * scale, barY }, { pMax.x - 6.0f * scale, barY }, theme.vuOff.ToImU32(0.7f * hudAlpha), 2.0f * scale);
            if (prog > 0.001f)
            {
                draw->AddLine(
                    { pMin.x + 6.0f * scale, barY },
                    { pMin.x + 6.0f * scale + (pillW - 12.0f * scale) * prog, barY },
                    theme.lcdFg.ToImU32(hudAlpha),
                    2.2f * scale);
            }
        }
    }

    // Breathing focus glow accent along top edge when Visualizer stage is focused in split mode
    if (focused && !m_fullscreenStage)
    {
        const float pulse = 0.65f + 0.35f * std::sin(m_fx.timeSec * 3.8f);
        draw->AddRectFilled({ min.x, min.y }, { max.x, min.y + 3.0f * scale }, theme.lcdAccent.ToImU32(pulse));
        draw->AddRectFilledMultiColor(
            { min.x, min.y + 3.0f * scale }, { max.x, min.y + 18.0f * scale },
            theme.lcdAccent.ToImU32(0.22f * pulse), theme.lcdAccent.ToImU32(0.22f * pulse),
            theme.lcdAccent.ToImU32(0.0f), theme.lcdAccent.ToImU32(0.0f));
    }
}

void PlayerUi::RenderCompactDeck(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Deck);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 28.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "X-AMP", theme, focused, scale);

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
        if (!snap.artist.empty())
            trackBanner += snap.artist + " - ";
        trackBanner += !snap.title.empty() ? snap.title : cur->displayName;
        trackBanner += "  [" + snap.codec + "]";
    }
    else
    {
        trackBanner = "X-AMP READY — PRESS A TO PLAY OR X TO BROWSE";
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

    // 2. Sunken LCD Clock + VU Bridge + Tech readout
    const float lcdH = 98.0f * scale;
    const ImVec2 lcdMin{ x0, y };
    const ImVec2 lcdMax{ x1, y + lcdH };
    Widgets::DrawSunkenLcd(draw, lcdMin, lcdMax, theme, true, scale);

    const bool isPlaying = (snap.state == Audio::PlaybackState::Playing);
    const float digitH = 38.0f * scale;
    const ImVec2 iconC{ lcdMin.x + 18.0f * scale, lcdMin.y + 10.0f * scale + digitH * 0.5f };
    const float ir = 7.5f * scale;
    if (isPlaying)
        draw->AddTriangleFilled({ iconC.x - ir * 0.6f, iconC.y - ir }, { iconC.x - ir * 0.6f, iconC.y + ir }, { iconC.x + ir, iconC.y }, theme.lcdFg.ToImU32(1.0f));
    else if (snap.state == Audio::PlaybackState::Paused)
    {
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir }, { iconC.x - ir * 0.15f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f));
        draw->AddRectFilled({ iconC.x + ir * 0.15f, iconC.y - ir }, { iconC.x + ir * 0.7f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f));
    }
    else
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir * 0.7f }, { iconC.x + ir * 0.7f, iconC.y + ir * 0.7f }, theme.textMuted.ToImU32(1.0f));

    const bool showRem = m_settings.showRemaining && snap.durationSec > 0.0;
    const double displaySec = showRem ? std::max(0.0, snap.durationSec - snap.positionSec) : snap.positionSec;
    Widgets::DrawSevenSegTime(
        draw,
        { lcdMin.x + (showRem ? 34.0f : 40.0f) * scale, lcdMin.y + 10.0f * scale },
        digitH,
        displaySec,
        showRem,
        theme);

    // Right side of LCD: tech info (KBPS / KHZ / STEREO / STATE)
    char techTop[48]{};
    std::snprintf(techTop, sizeof(techTop), "%u KBPS  %u KHZ",
        snap.bitrateKbps > 0 ? snap.bitrateKbps : 1411u,
        snap.sampleRate / 1000u);
    const ImVec2 ttSz = ImGui::CalcTextSize(techTop);
    draw->AddText({ lcdMax.x - ttSz.x - 10.0f * scale, lcdMin.y + 10.0f * scale }, theme.lcdAccent.ToImU32(0.95f), techTop);

    char techBot[48]{};
    std::snprintf(techBot, sizeof(techBot), "%s  ·  %s",
        snap.channels <= 1 ? "MONO" : "STEREO",
        StateBadge(snap.state));
    const ImVec2 tbSz = ImGui::CalcTextSize(techBot);
    draw->AddText({ lcdMax.x - tbSz.x - 10.0f * scale, lcdMin.y + 30.0f * scale },
        snap.state == Audio::PlaybackState::Error ? theme.vuPeak.ToImU32(1.0f) : theme.lcdFg.ToImU32(0.95f),
        techBot);

    // Studio Stereo VU bridge across full width of LCD
    const auto& an = m_engine.Analyzer();
    const float vuY0 = lcdMin.y + 58.0f * scale;
    const float vuH = 11.0f * scale;
    draw->AddText({ lcdMin.x + 8.0f * scale, vuY0 - 3.0f * scale }, theme.textMuted.ToImU32(1.0f), "L");
    Widgets::DrawLedVuBar(draw, { lcdMin.x + 24.0f * scale, vuY0 }, { lcdMax.x - 10.0f * scale, vuY0 + vuH },
        an.vuL, an.peakL, m_settings.vuPeakHold, 26, theme);

    const float vuY1 = vuY0 + vuH + 6.0f * scale;
    draw->AddText({ lcdMin.x + 8.0f * scale, vuY1 - 3.0f * scale }, theme.textMuted.ToImU32(1.0f), "R");
    Widgets::DrawLedVuBar(draw, { lcdMin.x + 24.0f * scale, vuY1 }, { lcdMax.x - 10.0f * scale, vuY1 + vuH },
        an.vuR, an.peakR, m_settings.vuPeakHold, 26, theme);
    y += lcdH + 10.0f * scale;

    // 3. Gamepad-centric Volume & Balance LED readouts (controlled via Right Stick, also draggable on PC)
    const float mixH = 24.0f * scale;
    const float volLblW = 68.0f * scale;
    const float balLblW = 58.0f * scale;
    const float mixGap = 12.0f * scale;
    const float volTrackW = std::max(60.0f, (w - volLblW - balLblW - mixGap) * 0.60f);
    const float balTrackW = std::max(44.0f, (w - volLblW - balLblW - mixGap) * 0.40f);

    char volTxt[20]{};
    if (m_settings.muted) std::snprintf(volTxt, sizeof(volTxt), "MUTE");
    else std::snprintf(volTxt, sizeof(volTxt), "VOL %u", m_settings.volume);
    draw->AddText({ x0, y + 3.0f * scale }, m_settings.muted ? theme.vuPeak.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f), volTxt);

    float vol01 = m_settings.muted ? 0.0f : static_cast<float>(m_settings.volume) / 100.0f;
    if (Widgets::HorizontalRackSlider("##VolSlider", { x0 + volLblW, y }, { volTrackW, mixH }, vol01, &vol01, true, false, theme, scale))
    {
        m_settings.volume = static_cast<std::uint32_t>(std::lround(vol01 * 100.0f));
        m_settings.muted = false;
        m_engine.SetVolume(m_settings.volume);
        m_engine.SetMuted(false);
        m_configDirty = true;
    }

    const float balX = x0 + volLblW + volTrackW + mixGap;
    char balTxt[20]{};
    if (std::abs(m_settings.balance) <= 2) std::snprintf(balTxt, sizeof(balTxt), "BAL C");
    else if (m_settings.balance < 0) std::snprintf(balTxt, sizeof(balTxt), "L%d", -m_settings.balance);
    else std::snprintf(balTxt, sizeof(balTxt), "R%d", m_settings.balance);
    draw->AddText({ balX, y + 3.0f * scale }, theme.textMuted.ToImU32(0.95f), balTxt);

    float bal01 = (static_cast<float>(m_settings.balance) + 100.0f) / 200.0f;
    if (Widgets::HorizontalRackSlider("##BalSlider", { balX + balLblW, y }, { balTrackW, mixH }, bal01, &bal01, false, true, theme, scale))
    {
        m_settings.balance = static_cast<std::int32_t>(std::lround(bal01 * 200.0f - 100.0f));
        m_engine.SetBalance(m_settings.balance);
        m_configDirty = true;
    }
    y += mixH + 10.0f * scale;

    // 4. Seek bar with elapsed / total timestamps (clean breathing gap)
    const float seekH = 22.0f * scale;
    const float timeW = 58.0f * scale;
    const std::string elStr = FormatMmSs(snap.positionSec);
    const std::string totStr = snap.durationSec > 0.01 ? FormatMmSs(snap.durationSec) : "--:--";
    draw->AddText({ x0, y + 2.0f * scale }, theme.lcdFg.ToImU32(0.95f), elStr.c_str());
    const ImVec2 totSz = ImGui::CalcTextSize(totStr.c_str());
    draw->AddText({ x1 - totSz.x, y + 2.0f * scale }, theme.textMuted.ToImU32(0.95f), totStr.c_str());

    float seek01 = (snap.durationSec > 0.01) ? static_cast<float>(std::clamp(snap.positionSec / snap.durationSec, 0.0, 1.0)) : 0.0f;
    if (Widgets::HorizontalRackSlider("##SeekBar", { x0 + timeW, y }, { std::max(60.0f, w - timeW * 2.0f), seekH }, seek01, &seek01, false, false, theme, scale))
    {
        if (snap.durationSec > 0.01)
            m_engine.SeekSeconds(static_cast<double>(seek01) * snap.durationSec);
    }
    y += seekH + 10.0f * scale;

    // 5. Classic Winamp Tactile Transport Row (|< << > || [] >> >|  ^)
    // Buttons physically sink with inverted 3D bevel + LED glow when triggered by gamepad or clicked!
    const float rowGap = 7.0f * scale;
    const float switchH = 26.0f * scale;
    const float transH = std::clamp(((max.y - pad) - y) - switchH - rowGap, 30.0f * scale, 40.0f * scale);
    const float transY = (max.y - pad) - switchH - rowGap - transH;
    const float btnGap = 3.0f * scale;
    const float ejectSep = 10.0f * scale;
    const float btnW = (w - btnGap * 6.0f - ejectSep) / 8.0f;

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
    if (Widgets::TransportButton("##TrNext", { bx, transY }, { btnW, transH }, Widgets::TransportIcon::Next, false, theme, scale, DeckPressDepth(DeckButton::Next)))
    {
        TriggerDeckPress(DeckButton::Next);
        PlayNext(false);
    }
    bx += btnW + ejectSep;
    if (Widgets::TransportButton("##TrEject", { bx, transY }, { x1 - bx, transH }, Widgets::TransportIcon::Eject, m_modal == ModalKind::Browser, theme, scale, DeckPressDepth(DeckButton::Eject)))
    {
        TriggerDeckPress(DeckButton::Eject);
        OpenBrowserModal();
    }

    // 6. Classic Winamp Mini LED Switches (EQ · SHUF · REP · MUTE) — also sink on gamepad activation!
    const float swY = transY + transH + rowGap;
    const float swGap = 5.0f * scale;
    const float swW = (w - swGap * 3.0f) / 4.0f;

    if (Widgets::LedToggleButton("##SwEq", { x0, swY }, { swW, switchH }, m_settings.eqEnabled ? "EQ" : "EQ OFF", m_settings.eqEnabled, theme, scale, DeckPressDepth(DeckButton::Eq)))
    {
        TriggerDeckPress(DeckButton::Eq);
        m_modal = ModalKind::Equalizer;
    }
    if (Widgets::LedToggleButton("##SwShuf", { x0 + (swW + swGap) * 1.0f, swY }, { swW, switchH }, "SHUFFLE", m_playlist.shuffle, theme, scale, DeckPressDepth(DeckButton::Shuffle)))
    {
        TriggerDeckPress(DeckButton::Shuffle);
        m_playlist.shuffle = !m_playlist.shuffle;
        m_configDirty = true;
        ShowToast(m_playlist.shuffle ? "Shuffle ON" : "Shuffle OFF");
    }
    if (Widgets::LedToggleButton("##SwRep", { x0 + (swW + swGap) * 2.0f, swY }, { swW, switchH }, Core::RepeatModeLabel(m_playlist.repeat), m_playlist.repeat != Core::RepeatMode::Off, theme, scale, DeckPressDepth(DeckButton::Repeat)))
    {
        TriggerDeckPress(DeckButton::Repeat);
        m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
        m_configDirty = true;
    }
    if (Widgets::LedToggleButton("##SwMute", { x0 + (swW + swGap) * 3.0f, swY }, { x1 - (x0 + (swW + swGap) * 3.0f), switchH }, m_settings.muted ? "MUTED" : "MUTE", m_settings.muted, theme, scale, DeckPressDepth(DeckButton::Mute)))
    {
        TriggerDeckPress(DeckButton::Mute);
        m_settings.muted = !m_settings.muted;
        m_engine.SetMuted(m_settings.muted);
        m_configDirty = true;
    }
}

void PlayerUi::RenderPlaylistDock(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Playlist);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 28.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "PLAYLIST", theme, focused, scale);

    const float pad = 12.0f * scale;
    const float footerH = 30.0f * scale;
    const ImVec2 listMin{ min.x + pad, min.y + titleH + 8.0f * scale };
    const ImVec2 listMax{ max.x - pad, max.y - pad - footerH - 8.0f * scale };
    Widgets::DrawSunkenLcd(draw, listMin, listMax, theme, false, scale);

    ImGui::SetCursorScreenPos({ listMin.x + 4.0f, listMin.y + 4.0f });
    if (ImGui::BeginChild("##PlaylistScroll", { std::max(40.0f, listMax.x - listMin.x - 8.0f), std::max(40.0f, listMax.y - listMin.y - 8.0f) }, false))
    {
        const auto& tracks = m_playlist.Tracks();
        if (tracks.empty())
        {
            ImGui::TextColored(theme.textMuted.ToImVec4(1.0f), "Playlist empty. Press X to browse.");
        }
        else
        {
            const float rowH = std::max(26.0f, 30.0f * scale);
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(tracks.size()), rowH);
            while (clipper.Step())
            {
                for (int idx = clipper.DisplayStart; idx < clipper.DisplayEnd; ++idx)
                {
                    const std::size_t i = static_cast<std::size_t>(idx);
                    const Core::Track& tr = tracks[i];
                    const bool isPlayingRow = m_playlist.currentIdx && (*m_playlist.currentIdx == i);
                    const bool isSelected = (m_playlist.selectedIdx == i);

                    const ImVec2 rPos = ImGui::GetCursorScreenPos();
                    const float rW = ImGui::GetContentRegionAvail().x;
                    char btnId[32]{};
                    std::snprintf(btnId, sizeof(btnId), "##PlRow%zu", i);
                    if (ImGui::InvisibleButton(btnId, { std::max(40.0f, rW), rowH }))
                        m_playlist.selectedIdx = i;
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
                        PlayTrackAt(i, true, 0.0);

                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    if (isSelected)
                    {
                        dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH },
                            focused ? theme.selBg.ToImU32(1.0f) : theme.selBg.ToImU32(0.55f), 2.0f);
                        if (focused)
                            dl->AddRectFilled(rPos, { rPos.x + 3.0f * scale, rPos.y + rowH }, theme.lcdAccent.ToImU32(1.0f));
                    }

                    const ImU32 fg = isPlayingRow
                        ? theme.playingFg.ToImU32(1.0f)
                        : (isSelected ? theme.selFg.ToImU32(1.0f) : theme.lcdFg.ToImU32(0.92f));

                    const std::string durStr = tr.durationSec > 0.0 ? FormatMmSs(tr.durationSec) : "--:--";
                    const std::string rightText = "[" + tr.codec + "] " + durStr;
                    const ImVec2 rTs = ImGui::CalcTextSize(rightText.c_str());

                    char leftText[256]{};
                    std::snprintf(leftText, sizeof(leftText), "%2zu. %s", i + 1, tr.displayName.c_str());

                    float textStartX = rPos.x + 8.0f * scale;
                    if (isPlayingRow)
                    {
                        // Live animated 3-bar dancing equalizer icon synced to audio energy!
                        const auto& an = m_engine.Analyzer();
                        const bool activePlay = (snap.state == Audio::PlaybackState::Playing);
                        const std::array<float, 3> barLevels = {
                            activePlay ? std::clamp(0.25f + an.bars[1] * 0.75f, 0.2f, 1.0f) : 0.25f,
                            activePlay ? std::clamp(0.25f + an.bars[10] * 0.85f, 0.2f, 1.0f) : 0.45f,
                            activePlay ? std::clamp(0.25f + an.bars[22] * 0.85f, 0.2f, 1.0f) : 0.25f,
                        };
                        const float eqH = rowH * 0.56f;
                        const float eqBaseY = rPos.y + (rowH + eqH) * 0.5f;
                        const float bw = std::max(2.5f, 3.2f * scale);
                        for (int b = 0; b < 3; ++b)
                        {
                            const float bx0 = textStartX + static_cast<float>(b) * (bw + 2.0f * scale);
                            const float bh = eqH * barLevels[static_cast<std::size_t>(b)];
                            dl->AddRectFilled({ bx0, eqBaseY - bh }, { bx0 + bw, eqBaseY }, theme.lcdFg.ToImU32(1.0f), 1.0f);
                        }
                        textStartX += 18.0f * scale;
                    }
                    else
                    {
                        textStartX += 18.0f * scale;
                    }

                    dl->PushClipRect(rPos, { rPos.x + std::max(20.0f, rW - rTs.x - 12.0f * scale), rPos.y + rowH }, true);
                    dl->AddText({ textStartX, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f }, fg, leftText);
                    dl->PopClipRect();

                    dl->AddText(
                        { rPos.x + rW - rTs.x - 6.0f * scale, rPos.y + (rowH - rTs.y) * 0.5f },
                        isPlayingRow ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f),
                        rightText.c_str());
                }
            }
        }
    }
    ImGui::EndChild();

    // Gamepad-centric obsidian status footer (no desktop buttons cluttering the playlist!)
    const float fY = listMax.y + 8.0f * scale;
    const ImVec2 footMin{ min.x + pad, fY };
    const ImVec2 footMax{ max.x - pad, fY + footerH };
    Widgets::DrawSunkenLcd(draw, footMin, footMax, theme, false, scale);

    char modeBuf[48]{};
    std::snprintf(
        modeBuf,
        sizeof(modeBuf),
        "%s  ·  %s",
        m_playlist.shuffle ? "SHUFFLE ON" : "LINEAR",
        Core::RepeatModeLabel(m_playlist.repeat));
    draw->AddText(
        { footMin.x + 10.0f * scale, fY + (footerH - ImGui::GetTextLineHeight()) * 0.5f },
        m_playlist.shuffle ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f),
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

void PlayerUi::RenderLegendFooter(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    std::string rightBadge;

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
        constexpr std::array<LegendHint, 5> kHints = {{
            { XboxGlyph::A, "Open / Play" },
            { XboxGlyph::X, "Add File / Folder" },
            { XboxGlyph::B, "Parent / Close" },
            { XboxGlyph::LtRt, "Page" },
            { XboxGlyph::Menu, "Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "FILE BROWSER", theme, scale);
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
    if (m_modal == ModalKind::PlaylistActions)
    {
        constexpr std::array<LegendHint, 3> kHints = {{
            { XboxGlyph::DPadUD, "Select" },
            { XboxGlyph::A, "Run Action" },
            { XboxGlyph::B, "Close" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "PLAYLIST ACTIONS", theme, scale);
        return;
    }

    if (m_fullscreenStage)
    {
        constexpr std::array<LegendHint, 8> kHints = {{
            { XboxGlyph::A, "Play/Pause" },
            { XboxGlyph::DPadLR, "Video / Visual" },
            { XboxGlyph::LbRb, "Track" },
            { XboxGlyph::LtRt, "Seek" },
            { XboxGlyph::RightStick, "Vol/Bal" },
            { XboxGlyph::Y, "Equalizer" },
            { XboxGlyph::X, "Browse" },
            { XboxGlyph::B, "Exit Full" },
        }};
        if (snap.hasVideo && m_preferVideoView)
        {
            rightBadge = "CINEMA · VID";
            if (snap.videoHeight > 0)
                rightBadge += " " + std::to_string(snap.videoHeight) + "P";
        }
        else
        {
            rightBadge = std::string("CINEMA · ") + VisualizerModeShortName(static_cast<VisualizerMode>(m_settings.visMode % 4u));
        }
        DrawGamepadLegendBar(draw, min, max, kHints, rightBadge.c_str(), theme, scale);
        return;
    }

    switch (m_focus)
    {
    case FocusRegion::Deck:
    {
        constexpr std::array<LegendHint, 9> kHints = {{
            { XboxGlyph::A, "Play/Pause" },
            { XboxGlyph::B, "Stop" },
            { XboxGlyph::X, "Open" },
            { XboxGlyph::Y, "Equalizer" },
            { XboxGlyph::LbRb, "Track" },
            { XboxGlyph::LtRt, "Rew/FF" },
            { XboxGlyph::RightStick, "Vol/Bal" },
            { XboxGlyph::View, "Fullscreen" },
            { XboxGlyph::Menu, "Menu" },
        }};
        rightBadge = std::string("DECK · ") + (snap.hasVideo && m_preferVideoView ? "VID" : VisualizerModeShortName(static_cast<VisualizerMode>(m_settings.visMode % 4u)));
        DrawGamepadLegendBar(draw, min, max, kHints, rightBadge.c_str(), theme, scale);
        break;
    }
    case FocusRegion::Playlist:
    {
        constexpr std::array<LegendHint, 7> kHints = {{
            { XboxGlyph::DPadUD, "Select" },
            { XboxGlyph::LtRt, "Page" },
            { XboxGlyph::A, "Play Track" },
            { XboxGlyph::X, "Shuffle" },
            { XboxGlyph::Y, "Actions" },
            { XboxGlyph::View, "Fullscreen" },
            { XboxGlyph::B, "Deck" },
        }};
        DrawGamepadLegendBar(draw, min, max, kHints, "PLAYLIST", theme, scale);
        break;
    }
    case FocusRegion::Visualizer:
    {
        constexpr std::array<LegendHint, 8> kHints = {{
            { XboxGlyph::A, "Next Stage" },
            { XboxGlyph::DPadLR, "Video / Visual" },
            { XboxGlyph::View, "Fullscreen" },
            { XboxGlyph::X, "Theme" },
            { XboxGlyph::Y, "Equalizer" },
            { XboxGlyph::LbRb, "Track" },
            { XboxGlyph::B, "Deck" },
            { XboxGlyph::Menu, "Menu" },
        }};
        rightBadge = std::string("STAGE · ") + (snap.hasVideo && m_preferVideoView ? "VIDEO" : VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % 4u)));
        DrawGamepadLegendBar(draw, min, max, kHints, rightBadge.c_str(), theme, scale);
        break;
    }
    }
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

    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float ease = 1.0f - (1.0f - m_modalAnim) * (1.0f - m_modalAnim) * (1.0f - m_modalAnim);
    const auto dimAlpha = static_cast<std::uint8_t>(std::clamp(ease * 165.0f, 0.0f, 165.0f));
    // Dim behind modal smoothly (on root window draw list, NEVER over modal!)
    ImGui::GetWindowDrawList()->AddRectFilled({ 0.0f, 0.0f }, { w, h - 50.0f * scale }, IM_COL32(0, 0, 0, dimAlpha));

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
        const ImVec2 size{ w * 0.70f, h * 0.72f };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.46f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##BrowserModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "FILE BROWSER", theme, true, scale);

            const float padM = 16.0f * scale;
            const std::string pathText = m_browserInDrives ? "Storage Drives (Local / USB)" : Core::TruncateMiddle(m_browserDir, 76);
            ImGui::SetCursorScreenPos({ pos.x + padM, pos.y + titleH + 10.0f * scale });
            ImGui::TextColored(theme.lcdAccent.ToImVec4(1.0f), "%s", pathText.c_str());

            const ImVec2 lMin{ pos.x + padM, pos.y + titleH + 40.0f * scale };
            const ImVec2 lMax{ pos.x + size.x - padM, pos.y + size.y - padM };
            Widgets::DrawSunkenLcd(dl, lMin, lMax, theme, false, scale);

            ImGui::SetCursorScreenPos({ lMin.x + 6.0f, lMin.y + 6.0f });
            if (ImGui::BeginChild("##BrowserList", { lMax.x - lMin.x - 12.0f, lMax.y - lMin.y - 12.0f }, false))
            {
                if (!m_browserStatus.empty())
                    ImGui::TextColored(theme.vuPeak.ToImVec4(1.0f), "%s", m_browserStatus.c_str());

                const float rowH = 30.0f * scale;
                for (std::size_t i = 0; i < m_browserEntries.size(); ++i)
                {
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
                    if (sel)
                        cdl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH }, theme.selBg.ToImU32(1.0f), 2.0f);
                    const ImU32 col = (e.kind == Core::BrowserEntryKind::File)
                        ? theme.lcdFg.ToImU32(1.0f)
                        : theme.lcdAccent.ToImU32(1.0f);
                    char line[256]{};
                    std::snprintf(line, sizeof(line), "[%-4s]  %s", e.badge.c_str(), e.name.c_str());
                    cdl->AddText({ rPos.x + 8.0f * scale, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f },
                        sel ? theme.selFg.ToImU32(1.0f) : col, line);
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
    else if (m_modal == ModalKind::PlaylistActions)
    {
        const std::vector<std::string> items = {
            "Play Selected Track",
            "Remove Selected Track",
            "Remove Folder / Demo Group",
            std::string("Cycle Repeat (") + Core::RepeatModeLabel(m_playlist.repeat) + ")",
            std::string("Toggle Shuffle (") + (m_playlist.shuffle ? "ON" : "OFF") + ")",
            "Load 12 Built-in Demo Tracks",
            "Clear Playlist",
        };

        const float rowH = 34.0f * scale;
        const ImVec2 size{ 460.0f * scale, (68.0f * scale) + static_cast<float>(items.size()) * rowH };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.46f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##ActionsModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "PLAYLIST ACTIONS", theme, true, scale);

            for (std::size_t i = 0; i < items.size(); ++i)
            {
                const ImVec2 rPos{ pos.x + 16.0f * scale, pos.y + titleH + 12.0f * scale + static_cast<float>(i) * rowH };
                const float rW = size.x - 32.0f * scale;
                const bool sel = (static_cast<int>(i) == m_menuCursor);
                if (sel)
                    dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH - 2.0f }, theme.selBg.ToImU32(1.0f), 3.0f * scale);
                dl->AddText({ rPos.x + 12.0f * scale, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f },
                    sel ? theme.selFg.ToImU32(1.0f) : theme.textPrimary.ToImU32(1.0f),
                    items[i].c_str());
            }
        }
        ImGui::End();
    }
    else if (m_modal == ModalKind::Preferences)
    {
        const std::vector<std::pair<std::string, std::string>> rows = {
            { "Theme", ActiveTheme().name },
            { "Visualizer Mode", VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % 4u)) },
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
            { "Load 12 Built-in Demos", "PRESS A" },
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

            const std::string footer = "X-Amp v" + std::string(Core::kAppVersionString) +
                "  |  " + Core::TruncateMiddle(Platform::Logger::LocalFolderPath().string(), 50);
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
    m_engine.UpdateAnalyzerForUi(deltaSeconds);
    const auto snap = m_engine.Snapshot();

    // Auto-select video view whenever a new video track loads
    if (snap.hasVideo)
    {
        if (snap.path != m_lastVideoPath)
        {
            m_lastVideoPath = snap.path;
            m_preferVideoView = true;
            m_stageFlash = 0.75f;
        }
    }
    else
    {
        m_lastVideoPath.clear();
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
            cur->durationSec = snap.durationSec;
            cur->bitrateKbps = snap.bitrateKbps;
            cur->sampleRate = snap.sampleRate;
            cur->codec = snap.codec;
            if (!snap.title.empty()) cur->displayName = snap.title;
            if (!snap.artist.empty()) cur->artist = snap.artist;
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

    m_fx.Update(deltaSeconds, m_engine.Analyzer(), snap.state == Audio::PlaybackState::Playing);
    UpdateDeckPressAnim(deltaSeconds);
    m_stageFlash = std::max(0.0f, m_stageFlash - deltaSeconds * 3.2f);
    if (m_modal != m_lastModal)
    {
        m_lastModal = m_modal;
        m_modalAnim = 0.0f;
    }
    if (m_modal != ModalKind::None)
        m_modalAnim = std::min(1.0f, m_modalAnim + deltaSeconds * 6.5f);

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
        std::abs(pad.rightStickFilteredX) > 0.05f ||
        std::abs(pad.rightStickFilteredY) > 0.05f ||
        keys.up || keys.down || keys.left || keys.right ||
        keys.accept || keys.back || keys.playPause || keys.prevTrack || keys.nextTrack ||
        keys.mute || keys.cycleTheme || keys.cycleVis || keys.selectVis >= 0 ||
        keys.toggleFullscreen || keys.toggleEqOverlay || keys.openBrowser || keys.openPrefs ||
        pointerMoved || diagCtx.pointerDown;

    HandleGlobalInput(pad, keys, snap, deltaSeconds);
    if (m_modal == ModalKind::None)
        HandleRegionInput(pad, keys, snap, deltaSeconds);
    else
        HandleModalInput(pad, keys);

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

    // Smoothly interpolate from 2/3 Left + 1/3 Right split -> 100% edge-to-edge Fullscreen cinema
    const float normalSplitX = std::round(w * 0.645f);
    const float splitX = normalSplitX + (w - normalSplitX) * m_fullscreenAnim;
    const float stageH = mainH + (h - mainH) * m_fullscreenAnim;
    const float dockW = w - normalSplitX;
    const float dockPad = 10.0f * uiScale;
    const float dockGap = 10.0f * uiScale;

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

        // Right 1/3: Compact Winamp Deck (top) + Playlist (bottom) — slides cleanly off-screen during Fullscreen
        if (m_fullscreenAnim < 0.995f)
        {
            const Theme& theme = ActiveTheme();
            draw->AddRectFilled({ splitX, 0.0f }, { w, mainH }, theme.bgOuter.ToImU32(1.0f));
            draw->AddLine({ splitX, 0.0f }, { splitX, mainH }, theme.bevelHi.ToImU32(0.45f), 1.5f);

            const float dockX0 = splitX + dockPad;
            const float dockX1 = splitX + dockW - dockPad;
            const float deckH = std::clamp(mainH * 0.45f, 326.0f * uiScale, 390.0f * uiScale);

            draw->PushClipRect({ splitX, 0.0f }, { w, mainH }, true);
            RenderCompactDeck(draw, { dockX0, dockPad }, { dockX1, dockPad + deckH }, snap, uiScale);
            RenderPlaylistDock(draw, { dockX0, dockPad + deckH + dockGap }, { dockX1, mainH - dockPad }, snap, uiScale);
            draw->PopClipRect();
        }

        RenderActiveModal(diagCtx, pad, deltaSeconds, width, height, uiScale);

        // Bottom Xbox Legend Bar (always visible in split/modal; auto-slides off bottom in Fullscreen cinema!)
        const float legendVis = (m_fullscreenStage && m_modal == ModalKind::None) ? m_fullscreenHudAlpha : 1.0f;
        if (legendVis > 0.02f)
        {
            const float slideOffset = (1.0f - legendVis) * legendH;
            RenderLegendFooter(
                ImGui::GetForegroundDrawList(),
                { 0.0f, mainH + slideOffset },
                { w, h + slideOffset },
                snap,
                uiScale);
        }

        RenderToastOverlay(ImGui::GetForegroundDrawList(), width, uiScale);
    }
    ImGui::End();
}
}
