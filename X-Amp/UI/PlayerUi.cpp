#include "PlayerUi.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Formats.h"
#include "Core/Synth/DemoSynth.h"
#include "Core/Version.h"
#include "Platform/Logger.h"
#include "Platform/Win32FileSystem.h"
#include "UI/Visualizers.h"
#include "UI/WinampWidgets.h"

#include <imgui.h>

#include <algorithm>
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
        ShowToast(std::to_string(count) + " built-in demos ready — Press A to play or X to browse", false, 5.0f);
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
                ShowToast("Skipped " + std::to_string(skipped) + " missing track(s) from saved playlist", true, 4.0f);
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
    {
        m_playlistDirty = false;
    }
    else
    {
        Platform::Logger::Error("playlist", "failed saving playlist.m3u8: " + err);
    }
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

void PlayerUi::CycleFocusRegion()
{
    std::vector<FocusRegion> order = { FocusRegion::Deck, FocusRegion::Visualizer };
    if (m_settings.showEq) order.push_back(FocusRegion::Eq);
    if (m_settings.showPl) order.push_back(FocusRegion::Playlist);

    auto it = std::find(order.begin(), order.end(), m_focus);
    if (it == order.end() || std::next(it) == order.end())
        m_focus = order.front();
    else
        m_focus = *std::next(it);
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

void PlayerUi::HandleGlobalInput(const Core::GamepadFrameState& pad, const KeyActions& keys, float dt)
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
            PlayPrev();
        if (HasButton(pad.pressed, GamepadButton::RightShoulder) || keys.nextTrack)
            PlayNext(false);
        if (HasButton(pad.pressed, GamepadButton::LeftThumbstick) || keys.mute)
        {
            m_settings.muted = !m_settings.muted;
            m_engine.SetMuted(m_settings.muted);
            m_configDirty = true;
            ShowToast(m_settings.muted ? "Audio muted" : "Audio unmuted");
        }
    }

    if (m_modal != ModalKind::None)
        return;

    if (HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs)
    {
        m_modal = ModalKind::Preferences;
        m_prefsCursor = 0;
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::View) || keys.cycleFocus)
    {
        CycleFocusRegion();
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::RightThumbstick) || keys.cycleTheme)
    {
        m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
        m_themeChanged = true;
        m_configDirty = true;
        ShowToast(std::string("Theme: ") + ActiveTheme().name);
    }
    if (keys.cycleVis)
    {
        m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 1) % 4u);
        m_configDirty = true;
    }
    if (keys.selectVis >= 0 && keys.selectVis < 4)
    {
        m_settings.visMode = static_cast<std::uint8_t>(keys.selectVis);
        m_configDirty = true;
    }
    if (keys.toggleEq)
    {
        m_settings.eqEnabled = !m_settings.eqEnabled;
        PushSettingsToEngine();
        m_configDirty = true;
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
        OpenBrowserModal();
        return;
    }
    if (keys.playPause)
    {
        if (!m_playlist.currentIdx && !m_playlist.Tracks().empty())
            PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        else
            m_engine.TogglePlayPause();
    }

    // Continuous trigger seek on non-list panels
    if (m_focus != FocusRegion::Playlist)
    {
        const bool lt = HasButton(pad.held, GamepadButton::LeftTrigger);
        const bool rt = HasButton(pad.held, GamepadButton::RightTrigger);
        if (lt != rt)
        {
            m_triggerHoldSec += dt;
            const double rate = m_triggerHoldSec >= 1.5f ? 6.0 : 2.0;
            const double step = rate * static_cast<double>(dt);
            SeekByDelta(rt ? step : -step);
        }
        else
        {
            m_triggerHoldSec = 0.0f;
        }
    }

    // Right stick analog Volume/Balance on Deck
    if (m_focus == FocusRegion::Deck && pad.connected)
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

void PlayerUi::HandleRegionInput(const Core::GamepadFrameState& pad, const KeyActions& keys, float)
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

    switch (m_focus)
    {
    case FocusRegion::Deck:
        if (pressA)
        {
            if (m_playlist.Tracks().empty())
                ShowToast("Playlist empty — Press X to browse or Y for demos");
            else if (!m_playlist.currentIdx)
                PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
            else
                m_engine.TogglePlayPause();
        }
        if (pressX)
            OpenBrowserModal();
        if (pressY)
        {
            m_modal = ModalKind::DeckActions;
            m_menuCursor = 0;
        }
        if (left) SeekByDelta(-static_cast<double>(m_settings.seekStepSec));
        if (right) SeekByDelta(static_cast<double>(m_settings.seekStepSec));
        if (up) m_focus = FocusRegion::Visualizer;
        if (down)
        {
            if (m_settings.showEq) m_focus = FocusRegion::Eq;
            else if (m_settings.showPl) m_focus = FocusRegion::Playlist;
        }
        break;

    case FocusRegion::Visualizer:
        if (pressA || right)
        {
            m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 1) % 4u);
            m_configDirty = true;
        }
        if (left)
        {
            m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 3) % 4u);
            m_configDirty = true;
        }
        if (pressX)
        {
            m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
            m_themeChanged = true;
            m_configDirty = true;
        }
        if (pressY)
        {
            m_modal = ModalKind::DeckActions;
            m_menuCursor = 0;
        }
        if (pressB || down)
            m_focus = FocusRegion::Deck;
        break;

    case FocusRegion::Eq:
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
        }
        if (pressY)
        {
            m_modal = ModalKind::DeckActions;
            m_menuCursor = 0;
        }
        if (pressB)
            m_focus = FocusRegion::Deck;
        break;

    case FocusRegion::Playlist:
    {
        const std::size_t n = m_playlist.Tracks().size();
        if (n > 0)
        {
            if (up && m_playlist.selectedIdx > 0) --m_playlist.selectedIdx;
            if (down && m_playlist.selectedIdx + 1 < n) ++m_playlist.selectedIdx;
            if (HasButton(pad.pressed, GamepadButton::LeftTrigger))
                m_playlist.selectedIdx = m_playlist.selectedIdx > 8 ? (m_playlist.selectedIdx - 8) : 0;
            if (HasButton(pad.pressed, GamepadButton::RightTrigger))
                m_playlist.selectedIdx = std::min(n - 1, m_playlist.selectedIdx + 8);
            if (pressA)
                PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        }
        if (pressX)
        {
            m_playlist.shuffle = !m_playlist.shuffle;
            m_configDirty = true;
            ShowToast(m_playlist.shuffle ? "Shuffle ON" : "Shuffle OFF");
        }
        if (pressY)
        {
            m_modal = ModalKind::PlaylistActions;
            m_menuCursor = 0;
        }
        if (pressB)
            m_focus = FocusRegion::Deck;
        break;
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

    case ModalKind::DeckActions:
    {
        constexpr int kItemCount = 13;
        if (pressB || pressMenu) { m_modal = ModalKind::None; return; }
        if (up) m_menuCursor = (m_menuCursor + kItemCount - 1) % kItemCount;
        if (down) m_menuCursor = (m_menuCursor + 1) % kItemCount;
        if (pressA)
        {
            switch (m_menuCursor)
            {
            case 0: m_engine.TogglePlayPause(); break;
            case 1: m_engine.Stop(); break;
            case 2: m_playlist.shuffle = !m_playlist.shuffle; m_configDirty = true; break;
            case 3: m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat); m_configDirty = true; break;
            case 4: m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size(); m_themeChanged = true; m_configDirty = true; break;
            case 5: m_settings.visMode = static_cast<std::uint8_t>((m_settings.visMode + 1) % 4u); m_configDirty = true; break;
            case 6: m_settings.showEq = !m_settings.showEq; m_configDirty = true; if (!m_settings.showEq && m_focus == FocusRegion::Eq) m_focus = FocusRegion::Deck; break;
            case 7: m_settings.showPl = !m_settings.showPl; m_configDirty = true; if (!m_settings.showPl && m_focus == FocusRegion::Playlist) m_focus = FocusRegion::Deck; break;
            case 8: m_settings.eqEnabled = !m_settings.eqEnabled; PushSettingsToEngine(); m_configDirty = true; break;
            case 9:
            {
                const auto presets = Core::Dsp::EqPresets();
                m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
                m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
                m_settings.eqBands = presets[m_settings.eqPreset].gains;
                PushSettingsToEngine();
                m_configDirty = true;
                break;
            }
            case 10:
            {
                const std::size_t added = m_playlist.LoadDemoTracks();
                if (added > 0) m_playlistDirty = true;
                ShowToast("Loaded " + std::to_string(added) + " demo track(s)");
                break;
            }
            case 11: OpenBrowserModal(); return;
            case 12: m_modal = ModalKind::M0Diagnostics; return;
            }
            m_modal = ModalKind::None;
        }
        break;
    }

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
        constexpr int kPrefRows = 12;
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
            case 2: m_settings.showEq = !m_settings.showEq; break;
            case 3: m_settings.showPl = !m_settings.showPl; break;
            case 4: m_settings.showRemaining = !m_settings.showRemaining; break;
            case 5: m_settings.vuPeakHold = !m_settings.vuPeakHold; break;
            case 6: m_settings.marqueeSpeed = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.marqueeSpeed) + delta, 0, 24)); break;
            case 7: m_settings.seekStepSec = static_cast<std::uint32_t>(std::clamp(static_cast<int>(m_settings.seekStepSec) + delta, 1, 60)); break;
            case 8: m_settings.autoResume = !m_settings.autoResume; break;
            case 9: m_settings.rememberPosition = !m_settings.rememberPosition; break;
            case 10: m_settings.rememberPlaylist = !m_settings.rememberPlaylist; break;
            case 11: m_settings.autoLoadDemos = !m_settings.autoLoadDemos; break;
            }
            m_configDirty = true;
        }
        break;
    }

    case ModalKind::None:
        break;
    }
}

void PlayerUi::RenderDeckRack(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Deck);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 30.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "X-AMP", theme, focused, scale);

    const float pad = 14.0f * scale;
    const float innerX0 = min.x + pad;
    const float innerX1 = max.x - pad;
    const float innerY0 = min.y + titleH + 10.0f * scale;
    const float innerY1 = max.y - pad;
    const float innerW = std::max(100.0f, innerX1 - innerX0);

    // Upper LCD + Marquee row
    const float leftLcdW = std::clamp(innerW * 0.42f, 200.0f * scale, 360.0f * scale);
    const float topRowH = std::clamp((innerY1 - innerY0) * 0.56f, 134.0f * scale, 180.0f * scale);
    const ImVec2 clockMin{ innerX0, innerY0 };
    const ImVec2 clockMax{ innerX0 + leftLcdW, innerY0 + topRowH };
    Widgets::DrawSunkenLcd(draw, clockMin, clockMax, theme, true, scale);

    // Status icon + 7-segment time
    const bool isPlaying = (snap.state == Audio::PlaybackState::Playing);
    const float digitH = std::clamp(topRowH * 0.36f, 42.0f * scale, 56.0f * scale);
    const ImVec2 iconC{ clockMin.x + 22.0f * scale, clockMin.y + 14.0f * scale + digitH * 0.5f };
    const float ir = 9.0f * scale;
    if (isPlaying)
    {
        draw->AddTriangleFilled(
            { iconC.x - ir * 0.6f, iconC.y - ir },
            { iconC.x - ir * 0.6f, iconC.y + ir },
            { iconC.x + ir, iconC.y },
            theme.lcdFg.ToImU32(1.0f));
    }
    else if (snap.state == Audio::PlaybackState::Paused)
    {
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir }, { iconC.x - ir * 0.15f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f));
        draw->AddRectFilled({ iconC.x + ir * 0.15f, iconC.y - ir }, { iconC.x + ir * 0.7f, iconC.y + ir }, theme.lcdAccent.ToImU32(1.0f));
    }
    else
    {
        draw->AddRectFilled({ iconC.x - ir * 0.7f, iconC.y - ir * 0.7f }, { iconC.x + ir * 0.7f, iconC.y + ir * 0.7f }, theme.textMuted.ToImU32(1.0f));
    }

    const bool showRem = m_settings.showRemaining && snap.durationSec > 0.0;
    const double displaySec = showRem ? std::max(0.0, snap.durationSec - snap.positionSec) : snap.positionSec;
    Widgets::DrawSevenSegTime(
        draw,
        { clockMin.x + (showRem ? 40.0f : 48.0f) * scale, clockMin.y + 14.0f * scale },
        digitH,
        displaySec,
        showRem,
        theme);

    // Dual Studio VU meters + dB scale inside the LCD clock bay
    const auto& an = m_engine.Analyzer();
    const float vuY0 = clockMin.y + digitH + 26.0f * scale;
    const float vuH = 15.0f * scale;
    draw->AddText({ clockMin.x + 10.0f * scale, vuY0 - 2.0f * scale }, theme.textMuted.ToImU32(1.0f), "L");
    Widgets::DrawLedVuBar(draw, { clockMin.x + 28.0f * scale, vuY0 }, { clockMax.x - 10.0f * scale, vuY0 + vuH },
        an.vuL, an.peakL, m_settings.vuPeakHold, 22, theme);

    const float vuY1 = vuY0 + vuH + 8.0f * scale;
    draw->AddText({ clockMin.x + 10.0f * scale, vuY1 - 2.0f * scale }, theme.textMuted.ToImU32(1.0f), "R");
    Widgets::DrawLedVuBar(draw, { clockMin.x + 28.0f * scale, vuY1 }, { clockMax.x - 10.0f * scale, vuY1 + vuH },
        an.vuR, an.peakR, m_settings.vuPeakHold, 22, theme);

    const float rulerY = vuY1 + vuH + 4.0f * scale;
    if (rulerY + 14.0f * scale <= clockMax.y)
    {
        const float rx0 = clockMin.x + 28.0f * scale;
        const float rw = (clockMax.x - 10.0f * scale) - rx0;
        draw->AddText({ rx0, rulerY }, theme.textMuted.ToImU32(0.75f), "-48");
        draw->AddText({ rx0 + rw * 0.44f, rulerY }, theme.textMuted.ToImU32(0.75f), "-24");
        draw->AddText({ rx0 + rw * 0.72f, rulerY }, theme.textMuted.ToImU32(0.75f), "-6");
        draw->AddText({ rx0 + rw - 24.0f * scale, rulerY }, theme.vuPeak.ToImU32(0.85f), "0dB");
    }

    // Right side of Deck: Marquee + Tech chips + Vol/Bal + EQ/PL toggles
    const float rightX0 = clockMax.x + 12.0f * scale;
    const float rightW = std::max(100.0f, innerX1 - rightX0);

    // Marquee LCD box
    const ImVec2 marqMin{ rightX0, innerY0 };
    const ImVec2 marqMax{ innerX1, innerY0 + 36.0f * scale };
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
        trackBanner = "X-AMP READY — PRESS (A) PLAY OR (X) BROWSE FILES";
    }

    draw->PushClipRect({ marqMin.x + 8.0f * scale, marqMin.y + 2.0f }, { marqMax.x - 8.0f * scale, marqMax.y - 2.0f }, true);
    const ImVec2 marqTs = ImGui::CalcTextSize(trackBanner.c_str());
    const float marqAvail = (marqMax.x - marqMin.x) - 16.0f * scale;
    float marqX = marqMin.x + 8.0f * scale;
    if (marqTs.x > marqAvail && m_settings.marqueeSpeed > 0)
    {
        const float cycle = marqTs.x + 60.0f * scale;
        const float offset = std::fmod(m_marqueeOffset, cycle);
        marqX -= offset;
        draw->AddText({ marqX + cycle, marqMin.y + (36.0f * scale - marqTs.y) * 0.5f }, theme.lcdFg.ToImU32(1.0f), trackBanner.c_str());
    }
    draw->AddText({ marqX, marqMin.y + (36.0f * scale - marqTs.y) * 0.5f }, theme.lcdFg.ToImU32(1.0f), trackBanner.c_str());
    draw->PopClipRect();

    // Recessed tech chips row: KBPS | KHZ | STEREO | STATE
    const float chipY0 = marqMax.y + 8.0f * scale;
    const float chipH = 26.0f * scale;
    char kbpsBuf[24]{};
    char khzBuf[24]{};
    std::snprintf(kbpsBuf, sizeof(kbpsBuf), "%u", snap.bitrateKbps > 0 ? snap.bitrateKbps : 1411u);
    std::snprintf(khzBuf, sizeof(khzBuf), "%u", snap.sampleRate / 1000u);

    const auto drawChip = [&](float x, float wChip, const char* val, const char* unit) -> float {
        Widgets::DrawSunkenLcd(draw, { x, chipY0 }, { x + wChip, chipY0 + chipH }, theme, false, scale);
        draw->AddText({ x + 6.0f * scale, chipY0 + 3.0f * scale }, theme.lcdFg.ToImU32(1.0f), val);
        const float nextX = x + wChip + 5.0f * scale;
        draw->AddText({ nextX, chipY0 + 4.0f * scale }, theme.textMuted.ToImU32(1.0f), unit);
        return nextX + ImGui::CalcTextSize(unit).x + 12.0f * scale;
    };

    float cx = rightX0;
    cx = drawChip(cx, 66.0f * scale, kbpsBuf, "KBPS");
    cx = drawChip(cx, 44.0f * scale, khzBuf, "KHZ");

    const char* chLabel = snap.channels <= 1 ? "MONO" : "STEREO";
    draw->AddText({ cx, chipY0 + 4.0f * scale }, theme.lcdFg.ToImU32(1.0f), chLabel);

    const char* stLabel = StateBadge(snap.state);
    const ImVec2 stTs = ImGui::CalcTextSize(stLabel);
    draw->AddText({ innerX1 - stTs.x - 4.0f * scale, chipY0 + 4.0f * scale },
        snap.state == Audio::PlaybackState::Error ? theme.vuPeak.ToImU32(1.0f) : theme.lcdAccent.ToImU32(1.0f),
        stLabel);

    // Volume + Balance + EQ/PL buttons row
    const float mixY0 = chipY0 + chipH + 10.0f * scale;
    const float mixH = 26.0f * scale;
    const float btnPairW = 112.0f * scale;
    const float slidersAvail = std::max(80.0f, rightW - btnPairW - 14.0f * scale);
    const float volW = slidersAvail * 0.58f;
    const float balW = slidersAvail * 0.38f;

    float vol01 = m_settings.muted ? 0.0f : static_cast<float>(m_settings.volume) / 100.0f;
    if (Widgets::HorizontalRackSlider("##VolSlider", { rightX0, mixY0 }, { volW, mixH }, vol01, &vol01, true, false, theme, scale))
    {
        m_settings.volume = static_cast<std::uint32_t>(std::lround(vol01 * 100.0f));
        m_settings.muted = false;
        m_engine.SetVolume(m_settings.volume);
        m_engine.SetMuted(false);
        m_configDirty = true;
    }

    float bal01 = (static_cast<float>(m_settings.balance) + 100.0f) / 200.0f;
    if (Widgets::HorizontalRackSlider("##BalSlider", { rightX0 + volW + 10.0f * scale, mixY0 }, { balW, mixH }, bal01, &bal01, false, true, theme, scale))
    {
        m_settings.balance = static_cast<std::int32_t>(std::lround(bal01 * 200.0f - 100.0f));
        m_engine.SetBalance(m_settings.balance);
        m_configDirty = true;
    }

    const float eqBtnX = innerX1 - btnPairW;
    if (Widgets::LedToggleButton("##BtnEQ", { eqBtnX, mixY0 }, { 52.0f * scale, mixH }, "EQ", m_settings.showEq, theme, scale))
    {
        m_settings.showEq = !m_settings.showEq;
        m_configDirty = true;
    }
    if (Widgets::LedToggleButton("##BtnPL", { eqBtnX + 58.0f * scale, mixY0 }, { 52.0f * scale, mixH }, "PL", m_settings.showPl, theme, scale))
    {
        m_settings.showPl = !m_settings.showPl;
        m_configDirty = true;
    }

    // Full-width Seek bar with elapsed / total time stamps
    const float seekY0 = clockMax.y + 16.0f * scale;
    const float seekH = 26.0f * scale;
    const std::string elapsedStr = FormatMmSs(snap.positionSec);
    const std::string totalStr = snap.durationSec > 0.01 ? FormatMmSs(snap.durationSec) : "--:--";
    const float timeLblW = 58.0f * scale;
    draw->AddText({ innerX0, seekY0 + 3.0f * scale }, theme.lcdFg.ToImU32(0.95f), elapsedStr.c_str());
    draw->AddText({ innerX1 - timeLblW + 8.0f * scale, seekY0 + 3.0f * scale }, theme.textMuted.ToImU32(0.95f), totalStr.c_str());

    float seek01 = (snap.durationSec > 0.01) ? static_cast<float>(std::clamp(snap.positionSec / snap.durationSec, 0.0, 1.0)) : 0.0f;
    if (Widgets::HorizontalRackSlider("##SeekBar", { innerX0 + timeLblW, seekY0 }, { std::max(80.0f, innerW - timeLblW * 2.0f), seekH }, seek01, &seek01, false, false, theme, scale))
    {
        if (snap.durationSec > 0.01)
            m_engine.SeekSeconds(static_cast<double>(seek01) * snap.durationSec);
    }

    // Bottom Transport Buttons row (compact classic Winamp proportions)
    const float trH = std::clamp(innerY1 - (seekY0 + seekH + 14.0f * scale), 34.0f * scale, 48.0f * scale);
    const float trY0 = innerY1 - trH;
    const float tBtnW = 50.0f * scale;
    const float tGap = 6.0f * scale;
    float tx = innerX0;

    if (Widgets::TransportButton("##TrPrev", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Prev, false, theme, scale))
        PlayPrev();
    tx += tBtnW + tGap;
    if (Widgets::TransportButton("##TrPlay", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Play, isPlaying, theme, scale))
    {
        if (!m_playlist.currentIdx && !m_playlist.Tracks().empty())
            PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        else
            m_engine.Play();
    }
    tx += tBtnW + tGap;
    if (Widgets::TransportButton("##TrPause", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Pause, snap.state == Audio::PlaybackState::Paused, theme, scale))
        m_engine.TogglePlayPause();
    tx += tBtnW + tGap;
    if (Widgets::TransportButton("##TrStop", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Stop, snap.state == Audio::PlaybackState::Stopped, theme, scale))
        m_engine.Stop();
    tx += tBtnW + tGap;
    if (Widgets::TransportButton("##TrNext", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Next, false, theme, scale))
        PlayNext(false);
    tx += tBtnW + tGap * 2.0f;
    if (Widgets::TransportButton("##TrEject", { tx, trY0 }, { tBtnW, trH }, Widgets::TransportIcon::Eject, m_modal == ModalKind::Browser, theme, scale))
        OpenBrowserModal();
    tx += tBtnW + tGap * 2.5f;

    const float shufW = 92.0f * scale;
    const float repW = 96.0f * scale;
    const float muteW = 72.0f * scale;
    if (tx + shufW <= innerX1)
    {
        if (Widgets::LedToggleButton("##BtnShuf", { tx, trY0 }, { shufW, trH }, "SHUFFLE", m_playlist.shuffle, theme, scale))
        {
            m_playlist.shuffle = !m_playlist.shuffle;
            m_configDirty = true;
        }
        tx += shufW + tGap;
    }
    if (tx + repW <= innerX1)
    {
        if (Widgets::LedToggleButton("##BtnRep", { tx, trY0 }, { repW, trH }, Core::RepeatModeLabel(m_playlist.repeat), m_playlist.repeat != Core::RepeatMode::Off, theme, scale))
        {
            m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
            m_configDirty = true;
        }
        tx += repW + tGap;
    }
    if (tx + muteW <= innerX1)
    {
        if (Widgets::LedToggleButton("##BtnMute", { tx, trY0 }, { muteW, trH }, m_settings.muted ? "MUTED" : "VOL", !m_settings.muted, theme, scale))
        {
            m_settings.muted = !m_settings.muted;
            m_engine.SetMuted(m_settings.muted);
            m_configDirty = true;
        }
    }
}

void PlayerUi::RenderVisualizerRack(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot&,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Visualizer);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 30.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "VISUALIZER", theme, focused, scale);

    const float pad = 12.0f * scale;
    const float chipY0 = min.y + titleH + 8.0f * scale;
    const float chipH = 26.0f * scale;
    const float chipW = 64.0f * scale;

    for (std::uint8_t i = 0; i < 4; ++i)
    {
        const auto mode = static_cast<VisualizerMode>(i);
        char id[24]{};
        std::snprintf(id, sizeof(id), "##VisChip%u", static_cast<unsigned>(i));
        const ImVec2 pos{ min.x + pad + static_cast<float>(i) * (chipW + 6.0f * scale), chipY0 };
        if (Widgets::LedToggleButton(id, pos, { chipW, chipH }, VisualizerModeShortName(mode), m_settings.visMode == i, theme, scale))
        {
            m_settings.visMode = i;
            m_configDirty = true;
        }
    }

    // Theme cycle button on top-right
    const float themeBtnW = 112.0f * scale;
    if (Widgets::LedToggleButton("##VisTheme", { max.x - pad - themeBtnW, chipY0 }, { themeBtnW, chipH }, theme.shortTag, true, theme, scale))
    {
        m_settings.themeIdx = (m_settings.themeIdx + 1) % AllThemes().size();
        m_themeChanged = true;
        m_configDirty = true;
    }

    const ImVec2 visMin{ min.x + pad, chipY0 + chipH + 8.0f * scale };
    const ImVec2 visMax{ max.x - pad, max.y - pad };
    RenderVisualizer(
        draw,
        visMin,
        visMax,
        static_cast<VisualizerMode>(m_settings.visMode % 4u),
        m_engine.Analyzer(),
        theme,
        m_settings.vuPeakHold,
        scale);
}

void PlayerUi::RenderEqRack(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Eq);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 30.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "EQUALIZER", theme, focused, scale);

    const float pad = 14.0f * scale;
    const float topY = min.y + titleH + 10.0f * scale;
    const float ctrlH = 44.0f * scale;

    // Left: ON/BYPASS button
    const float onW = 74.0f * scale;
    if (Widgets::LedToggleButton("##EqOn", { min.x + pad, topY }, { onW, ctrlH }, m_settings.eqEnabled ? "ON" : "BYP", m_settings.eqEnabled, theme, scale))
    {
        m_settings.eqEnabled = !m_settings.eqEnabled;
        PushSettingsToEngine();
        m_configDirty = true;
    }

    // Right: PRESETS button
    const float preBtnW = 110.0f * scale;
    const auto presets = Core::Dsp::EqPresets();
    if (Widgets::LedToggleButton("##EqPresetBtn", { max.x - pad - preBtnW, topY }, { preBtnW, ctrlH }, "PRESETS", true, theme, scale))
    {
        m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
        m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
        m_settings.eqBands = presets[m_settings.eqPreset].gains;
        PushSettingsToEngine();
        m_configDirty = true;
    }

    // Center: Recessed live EQ response curve LCD (winamp-skin/preview.png signature!)
    const ImVec2 curveMin{ min.x + pad + onW + 12.0f * scale, topY };
    const ImVec2 curveMax{ max.x - pad - preBtnW - 12.0f * scale, topY + ctrlH };
    Widgets::DrawSunkenLcd(draw, curveMin, curveMax, theme, true, scale);

    const auto eqPreview = m_engine.EqCurvePreview();
    const float midY = (curveMin.y + curveMax.y) * 0.5f;
    draw->AddLine({ curveMin.x + 2.0f, midY }, { curveMax.x - 2.0f, midY }, theme.lcdGrid.ToImU32(1.0f), 1.0f);

    const int steps = 64;
    const float cw = std::max(1.0f, curveMax.x - curveMin.x - 6.0f);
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
            curveMin.x + 3.0f + t * cw,
            std::clamp(midY - (db / 14.0f) * ch, curveMin.y + 2.0f, curveMax.y - 2.0f)
        };
        if (i > 0)
            draw->AddLine(prevPt, pt, m_settings.eqEnabled ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.5f), 2.0f);
        prevPt = pt;
    }

    const char* presetLabel = eqPreview.IsCustomPreset() ? "Custom" : presets[m_settings.eqPreset % presets.size()].name;
    draw->AddText({ curveMin.x + 6.0f * scale, curveMin.y + 2.0f * scale }, theme.textMuted.ToImU32(0.95f), presetLabel);

    // Bottom: PREAMP + 10 vertical faders (60 .. 16K)
    const float faderY0 = topY + ctrlH + 12.0f * scale;
    const float faderH = std::max(80.0f, (max.y - pad) - faderY0);
    const float availW = (max.x - min.x) - pad * 2.0f;
    const float preGap = 16.0f * scale;
    const float colW = (availW - preGap) / 11.0f;

    float preamp = m_settings.eqPreamp;
    if (Widgets::VerticalEqFader(
            "##EqPre",
            { min.x + pad, faderY0 },
            { colW, faderH },
            preamp,
            &preamp,
            focused && m_eqCursor == 0,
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
        std::snprintf(id, sizeof(id), "##EqBand%zu", i);
        const float x = min.x + pad + colW + preGap + static_cast<float>(i) * colW;
        float gain = m_settings.eqBands[i];
        if (Widgets::VerticalEqFader(
                id,
                { x, faderY0 },
                { colW, faderH },
                gain,
                &gain,
                focused && m_eqCursor == static_cast<int>(i + 1),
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

void PlayerUi::RenderPlaylistRack(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Audio::PlaybackSnapshot& snap,
    float scale)
{
    const Theme& theme = ActiveTheme();
    const bool focused = (m_modal == ModalKind::None && m_focus == FocusRegion::Playlist);
    Widgets::DrawRackChassis(draw, min, max, theme, focused, scale);

    const float titleH = 30.0f * scale;
    Widgets::DrawWinampTitleBar(draw, min, { max.x, min.y + titleH }, "PLAYLIST", theme, focused, scale);

    const float pad = 12.0f * scale;
    const float footerH = 32.0f * scale;
    const ImVec2 listMin{ min.x + pad, min.y + titleH + 8.0f * scale };
    const ImVec2 listMax{ max.x - pad, max.y - pad - footerH - 8.0f * scale };
    Widgets::DrawSunkenLcd(draw, listMin, listMax, theme, false, scale);

    ImGui::SetCursorScreenPos({ listMin.x + 4.0f, listMin.y + 4.0f });
    if (ImGui::BeginChild("##PlaylistScroll", { std::max(40.0f, listMax.x - listMin.x - 8.0f), std::max(40.0f, listMax.y - listMin.y - 8.0f) }, false))
    {
        const auto& tracks = m_playlist.Tracks();
        if (tracks.empty())
        {
            ImGui::TextColored(theme.textMuted.ToImVec4(1.0f), "Playlist is empty. Press (X) Browse or (Y) Load Demos.");
        }
        else
        {
            const float rowH = std::max(24.0f, 28.0f * scale);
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
                            focused ? theme.selBg.ToImU32(1.0f) : theme.selBg.ToImU32(0.55f));
                    }

                    const ImU32 fg = isPlayingRow
                        ? theme.playingFg.ToImU32(1.0f)
                        : (isSelected ? theme.selFg.ToImU32(1.0f) : theme.lcdFg.ToImU32(0.92f));

                    char leftText[256]{};
                    std::snprintf(
                        leftText,
                        sizeof(leftText),
                        "%s%2zu. %s",
                        isPlayingRow ? "> " : "  ",
                        i + 1,
                        tr.displayName.c_str());

                    const std::string durStr = tr.durationSec > 0.0 ? FormatMmSs(tr.durationSec) : "--:--";
                    const std::string rightText = "[" + tr.codec + "]  " + durStr;
                    const ImVec2 rTs = ImGui::CalcTextSize(rightText.c_str());

                    dl->AddText({ rPos.x + 6.0f * scale, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f }, fg, leftText);
                    dl->AddText(
                        { rPos.x + rW - rTs.x - 8.0f * scale, rPos.y + (rowH - rTs.y) * 0.5f },
                        isPlayingRow ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f),
                        rightText.c_str());
                }
            }
        }
    }
    ImGui::EndChild();

    // Footer buttons (ADD, DEMOS, REM, CLR) + total time readout
    const float fY = listMax.y + 8.0f * scale;
    const float bW = 66.0f * scale;
    const float bGap = 6.0f * scale;
    float bx = min.x + pad;

    if (Widgets::LedToggleButton("##PlAdd", { bx, fY }, { bW, footerH }, "ADD", false, theme, scale))
        OpenBrowserModal();
    bx += bW + bGap;
    if (Widgets::LedToggleButton("##PlDemos", { bx, fY }, { bW + 14.0f * scale, footerH }, "DEMOS", false, theme, scale))
    {
        const std::size_t added = m_playlist.LoadDemoTracks();
        if (added > 0) m_playlistDirty = true;
        ShowToast("Loaded " + std::to_string(added) + " demo track(s)");
    }
    bx += bW + 14.0f * scale + bGap;
    if (Widgets::LedToggleButton("##PlRem", { bx, fY }, { bW, footerH }, "REM", false, theme, scale))
    {
        m_playlist.RemoveSelected();
        m_playlistDirty = true;
    }
    bx += bW + bGap;
    if (Widgets::LedToggleButton("##PlClr", { bx, fY }, { bW, footerH }, "CLR", false, theme, scale))
    {
        m_engine.Stop();
        m_playlist.Clear();
        m_playlistDirty = true;
    }

    char timeBuf[64]{};
    std::snprintf(
        timeBuf,
        sizeof(timeBuf),
        "%zu tracks  |  %s / %s",
        m_playlist.Tracks().size(),
        FormatMmSs(snap.positionSec).c_str(),
        FormatMmSs(m_playlist.TotalDuration()).c_str());
    const ImVec2 tTs = ImGui::CalcTextSize(timeBuf);
    const ImVec2 lcdTimeMin{ max.x - pad - tTs.x - 18.0f * scale, fY };
    const ImVec2 lcdTimeMax{ max.x - pad, fY + footerH };
    if (lcdTimeMin.x > bx + bW + 8.0f * scale)
    {
        Widgets::DrawSunkenLcd(draw, lcdTimeMin, lcdTimeMax, theme, false, scale);
        draw->AddText({ lcdTimeMin.x + 9.0f * scale, fY + (footerH - tTs.y) * 0.5f }, theme.lcdFg.ToImU32(1.0f), timeBuf);
    }
}

void PlayerUi::RenderHintsBar(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale)
{
    const Theme& theme = ActiveTheme();
    draw->AddRectFilled(min, max, theme.titleBg.ToImU32(0.95f));
    draw->AddLine({ min.x, min.y }, { max.x, min.y }, theme.bevelHi.ToImU32(0.75f), 1.0f);

    const char* hints = "";
    if (m_modal == ModalKind::Browser)
        hints = "(A) Open / Play   (X) Add File/Folder   (B) Parent / Close   (LT/RT) Page   (Menu) Close";
    else if (m_modal == ModalKind::RecursivePrompt)
        hints = "(A) Add Recursively (depth 4)   (X) Only This Folder   (B) Cancel";
    else if (m_modal == ModalKind::Preferences)
        hints = "(D-Pad) Select / Change   (A) Toggle   (X) Save   (Y) Reset Defaults   (B / Menu) Save & Close";
    else if (m_modal == ModalKind::DeckActions || m_modal == ModalKind::PlaylistActions)
        hints = "(D-Pad) Select   (A) Run Action   (B) Close";
    else
    {
        switch (m_focus)
        {
        case FocusRegion::Deck:
            hints = "(A) Play/Pause   (X) Browse   (Y) Actions   (LB/RB) Prev/Next   (LT/RT) Seek   (RS) Vol/Bal   (L3) Mute   (R3) Theme   (View) Panel   (Menu) Prefs";
            break;
        case FocusRegion::Visualizer:
            hints = "(A / L / R) Switch Visualizer   (X) Theme   (Y) Actions   (B / Down) Deck   (View) Next Panel";
            break;
        case FocusRegion::Eq:
            hints = "(Left/Right) Band   (Up/Down) +/-1 dB   (A) Cycle Preset   (X) Bypass   (Y) Actions   (B) Deck";
            break;
        case FocusRegion::Playlist:
            hints = "(Up/Down) Select   (LT/RT) Page   (A) Play   (X) Shuffle   (Y) Playlist Actions   (B) Deck";
            break;
        }
    }

    const ImVec2 ts = ImGui::CalcTextSize(hints);
    draw->AddText({ min.x + 12.0f * scale, min.y + ((max.y - min.y) - ts.y) * 0.5f }, theme.textPrimary.ToImU32(0.92f), hints);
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
    // Draw dim backdrop on the root window draw list (behind the modal, never over it!)
    ImGui::GetWindowDrawList()->AddRectFilled({ 0.0f, 0.0f }, { w, h }, IM_COL32(0, 0, 0, 155));

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    if (m_modal == ModalKind::Browser)
    {
        const ImVec2 size{ w * 0.72f, h * 0.76f };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.5f };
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
            const ImVec2 lMax{ pos.x + size.x - padM, pos.y + size.y - padM - 28.0f * scale };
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
                        cdl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH }, theme.selBg.ToImU32(1.0f));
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
        const ImVec2 size{ 520.0f * scale, 210.0f * scale };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.5f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##RecursiveModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "ADD FOLDER", theme, true, scale);

            ImGui::SetCursorScreenPos({ pos.x + 18.0f * scale, pos.y + titleH + 16.0f * scale });
            ImGui::TextWrapped("This folder contains subfolders:\n%s", Core::TruncateMiddle(m_pendingRecursiveFolder, 56).c_str());
            ImGui::Spacing();
            ImGui::SetCursorPosX(18.0f * scale);
            ImGui::TextColored(theme.lcdFg.ToImVec4(1.0f), "(A) Add recursively (up to depth 4)");
            ImGui::SetCursorPosX(18.0f * scale);
            ImGui::TextColored(theme.lcdAccent.ToImVec4(1.0f), "(X) Only files in this folder");
            ImGui::SetCursorPosX(18.0f * scale);
            ImGui::TextColored(theme.textMuted.ToImVec4(1.0f), "(B) Cancel");
        }
        ImGui::End();
    }
    else if (m_modal == ModalKind::DeckActions || m_modal == ModalKind::PlaylistActions)
    {
        const bool isDeck = (m_modal == ModalKind::DeckActions);
        const std::vector<std::string> items = isDeck
            ? std::vector<std::string>{
                "Play / Pause",
                "Stop Playback",
                std::string("Shuffle: ") + (m_playlist.shuffle ? "ON" : "OFF"),
                std::string("Repeat: ") + Core::RepeatModeLabel(m_playlist.repeat),
                std::string("Cycle Theme (") + ActiveTheme().shortTag + ")",
                std::string("Next Visualizer (") + VisualizerModeName(static_cast<VisualizerMode>(m_settings.visMode % 4u)) + ")",
                std::string("EQ Panel: ") + (m_settings.showEq ? "SHOWN" : "HIDDEN"),
                std::string("Playlist Panel: ") + (m_settings.showPl ? "SHOWN" : "HIDDEN"),
                std::string("EQ Processing: ") + (m_settings.eqEnabled ? "ON" : "BYPASS"),
                std::string("Cycle EQ Preset (") + Core::Dsp::EqPresets()[m_settings.eqPreset % 10].name + ")",
                "Load 12 Built-in Demo Tracks",
                "Open File Browser",
                "Controller Diagnostics (M0 Overlay)",
            }
            : std::vector<std::string>{
                "Play Selected Track",
                "Remove Selected Track",
                "Remove Folder / Demo Group",
                std::string("Cycle Repeat (") + Core::RepeatModeLabel(m_playlist.repeat) + ")",
                std::string("Toggle Shuffle (") + (m_playlist.shuffle ? "ON" : "OFF") + ")",
                "Load 12 Built-in Demo Tracks",
                "Clear Playlist",
            };

        const float rowH = 32.0f * scale;
        const ImVec2 size{ 460.0f * scale, (68.0f * scale) + static_cast<float>(items.size()) * rowH };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.5f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##ActionsModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH },
                isDeck ? "DECK ACTIONS" : "PLAYLIST ACTIONS", theme, true, scale);

            for (std::size_t i = 0; i < items.size(); ++i)
            {
                const ImVec2 rPos{ pos.x + 16.0f * scale, pos.y + titleH + 12.0f * scale + static_cast<float>(i) * rowH };
                const float rW = size.x - 32.0f * scale;
                const bool sel = (static_cast<int>(i) == m_menuCursor);
                if (sel)
                    dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH - 2.0f }, theme.selBg.ToImU32(1.0f), 2.0f * scale);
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
            { "Show Equalizer", m_settings.showEq ? "ON" : "OFF" },
            { "Show Playlist", m_settings.showPl ? "ON" : "OFF" },
            { "Show Remaining Time", m_settings.showRemaining ? "ON" : "OFF" },
            { "VU Peak Hold", m_settings.vuPeakHold ? "ON" : "OFF" },
            { "Marquee Speed", std::to_string(m_settings.marqueeSpeed) },
            { "Seek Step (sec)", std::to_string(m_settings.seekStepSec) + "s" },
            { "Auto Resume", m_settings.autoResume ? "ON" : "OFF" },
            { "Remember Position", m_settings.rememberPosition ? "ON" : "OFF" },
            { "Remember Playlist", m_settings.rememberPlaylist ? "ON" : "OFF" },
            { "Auto Load Demos", m_settings.autoLoadDemos ? "ON" : "OFF" },
        };

        const float rowH = 32.0f * scale;
        const ImVec2 size{ 620.0f * scale, (112.0f * scale) + static_cast<float>(rows.size()) * rowH };
        const ImVec2 pos{ (w - size.x) * 0.5f, (h - size.y) * 0.5f };
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(size, ImGuiCond_Always);
        if (ImGui::Begin("##PrefsModal", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            Widgets::DrawRackChassis(dl, pos, { pos.x + size.x, pos.y + size.y }, theme, true, scale);
            const float titleH = 32.0f * scale;
            Widgets::DrawWinampTitleBar(dl, pos, { pos.x + size.x, pos.y + titleH }, "PREFERENCES", theme, true, scale);

            for (std::size_t i = 0; i < rows.size(); ++i)
            {
                const ImVec2 rPos{ pos.x + 18.0f * scale, pos.y + titleH + 14.0f * scale + static_cast<float>(i) * rowH };
                const float rW = size.x - 36.0f * scale;
                const bool sel = (static_cast<int>(i) == m_prefsCursor);
                if (sel)
                    dl->AddRectFilled(rPos, { rPos.x + rW, rPos.y + rowH - 2.0f }, theme.selBg.ToImU32(1.0f), 2.0f * scale);
                dl->AddText({ rPos.x + 10.0f * scale, rPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f },
                    sel ? theme.selFg.ToImU32(1.0f) : theme.textPrimary.ToImU32(1.0f),
                    rows[i].first.c_str());
                const ImVec2 vTs = ImGui::CalcTextSize(rows[i].second.c_str());
                dl->AddText({ rPos.x + rW - vTs.x - 10.0f * scale, rPos.y + (rowH - vTs.y) * 0.5f },
                    theme.lcdAccent.ToImU32(1.0f),
                    rows[i].second.c_str());
            }

            const std::string footer = "X-Amp v" + std::string(Core::kAppVersionString) +
                "  |  " + Core::TruncateMiddle(Platform::Logger::LocalFolderPath().string(), 52);
            dl->AddText({ pos.x + 20.0f * scale, pos.y + size.y - 34.0f * scale }, theme.textMuted.ToImU32(1.0f), footer.c_str());
        }
        ImGui::End();
    }
}

void PlayerUi::RenderToastOverlay(ImDrawList* draw, std::uint32_t width, std::uint32_t, float scale)
{
    if (m_toastRemaining <= 0.0f || m_toastText.empty())
        return;

    const Theme& theme = ActiveTheme();
    const ImVec2 ts = ImGui::CalcTextSize(m_toastText.c_str());
    const float padX = 18.0f * scale;
    const float padY = 10.0f * scale;
    const float boxW = ts.x + padX * 2.0f;
    const float boxH = ts.y + padY * 2.0f;
    const ImVec2 min{ static_cast<float>(width) - boxW - 44.0f * scale, 22.0f * scale };
    const ImVec2 max{ min.x + boxW, min.y + boxH };

    draw->AddRectFilled(min, max, theme.lcdBg.ToImU32(0.95f), 4.0f * scale);
    draw->AddRect(min, max, m_toastIsError ? theme.vuPeak.ToImU32(1.0f) : theme.lcdAccent.ToImU32(1.0f), 4.0f * scale, 0, 2.0f);
    draw->AddText({ min.x + padX, min.y + padY },
        m_toastIsError ? theme.vuPeak.ToImU32(1.0f) : theme.textHighlight.ToImU32(1.0f),
        m_toastText.c_str());
}

void PlayerUi::UpdateAndRender(
    const M0OverlayContext& diagCtx,
    const Core::GamepadFrameState& pad,
    const KeyActions& keys,
    float deltaSeconds,
    std::uint32_t width,
    std::uint32_t height,
    float uiScale)
{
    m_engine.UpdateAnalyzerForUi(deltaSeconds);
    const auto snap = m_engine.Snapshot();

    // Auto-advance when current track finishes
    if (snap.trackEndedSeq != m_lastTrackEndedSeq)
    {
        m_lastTrackEndedSeq = snap.trackEndedSeq;
        PlayNext(true);
    }

    // Surface audio open/decode errors visibly
    if (snap.state == Audio::PlaybackState::Error && !snap.errorMessage.empty() && snap.errorMessage != m_lastShownAudioError)
    {
        m_lastShownAudioError = snap.errorMessage;
        ShowToast(snap.errorMessage, true, 5.0f);
    }
    else if (snap.state != Audio::PlaybackState::Error)
    {
        m_lastShownAudioError.clear();
    }

    // Sync probed file metadata back into playlist row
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
        m_toastRemaining = std::max(0.0f, m_toastRemaining - deltaSeconds);

    m_marqueeOffset += static_cast<float>(m_settings.marqueeSpeed) * 9.0f * deltaSeconds;

    // Periodic 10-second autosave
    m_autosaveTimer += deltaSeconds;
    if (m_autosaveTimer >= 10.0f)
    {
        m_autosaveTimer = 0.0f;
        if (m_configDirty || snap.state == Audio::PlaybackState::Playing)
            SaveConfig(true);
        SavePlaylist(false);
    }

    HandleGlobalInput(pad, keys, deltaSeconds);
    if (m_modal == ModalKind::None)
        HandleRegionInput(pad, keys, deltaSeconds);
    else
        HandleModalInput(pad, keys);

    if (m_modal == ModalKind::M0Diagnostics)
    {
        m_m0Overlay.Render(diagCtx, pad, deltaSeconds);
        return;
    }

    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float safeX = w * 0.025f;
    const float safeY = h * 0.025f;
    const float gap = 10.0f * uiScale;
    const float hintsH = 30.0f * uiScale;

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
        const float x0 = safeX;
        const float x1 = w - safeX;
        const float y0 = safeY;
        const float y1 = h - safeY - hintsH - gap;
        const float totalW = std::max(320.0f, x1 - x0);
        const float totalH = std::max(240.0f, y1 - y0);

        const bool hasBottom = m_settings.showEq || m_settings.showPl;
        const float topH = hasBottom ? std::clamp(totalH * 0.44f, 260.0f * uiScale, 420.0f * uiScale) : totalH;
        const float topSplitX = x0 + totalW * 0.52f;

        RenderDeckRack(draw, { x0, y0 }, { topSplitX - gap * 0.5f, y0 + topH }, snap, uiScale);
        RenderVisualizerRack(draw, { topSplitX + gap * 0.5f, y0 }, { x1, y0 + topH }, snap, uiScale);

        if (hasBottom)
        {
            const float botY0 = y0 + topH + gap;
            if (m_settings.showEq && m_settings.showPl)
            {
                const float botSplitX = x0 + totalW * 0.46f;
                RenderEqRack(draw, { x0, botY0 }, { botSplitX - gap * 0.5f, y1 }, uiScale);
                RenderPlaylistRack(draw, { botSplitX + gap * 0.5f, botY0 }, { x1, y1 }, snap, uiScale);
            }
            else if (m_settings.showEq)
            {
                RenderEqRack(draw, { x0, botY0 }, { x1, y1 }, uiScale);
            }
            else
            {
                RenderPlaylistRack(draw, { x0, botY0 }, { x1, y1 }, snap, uiScale);
            }
        }

        RenderHintsBar(draw, { x0, y1 + gap }, { x1, h - safeY }, uiScale);
        RenderActiveModal(diagCtx, pad, deltaSeconds, width, height, uiScale);
        RenderToastOverlay(ImGui::GetForegroundDrawList(), width, height, uiScale);
    }
    ImGui::End();
}
}
