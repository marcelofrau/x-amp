#include "Core/BrowserModel.h"
#include "Core/Config.h"
#include "Core/Dsp/Analyzer.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Formats.h"
#include "Core/FirstRunAutoplay.h"
#include "Core/GamepadLogic.h"
#include "Core/LogRotation.h"
#include "Core/PerfMetrics.h"
#include "Core/Playlist.h"
#include "Core/ProbeHelpers.h"
#include "Core/ReleaseVersion.h"
#include "Core/Subtitles.h"
#include "Core/Synth/DemoSynth.h"
#include "Core/Version.h"
#include "Core/WinampSkin.h"
#include "Platform/Win32FileSystem.h"

#include <Windows.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
int g_failures = 0;

void Check(bool condition, const char* name)
{
    if (condition)
    {
        std::cout << "PASS " << name << '\n';
    }
    else
    {
        std::cerr << "FAIL " << name << '\n';
        ++g_failures;
    }
}

void TestVersion()
{
    using XAmp::Core::ParseReleaseVersion;
    Check(
        XAmp::Core::kVersionMajor == 0 &&
        XAmp::Core::kVersionMinor == 2 &&
        XAmp::Core::kVersionPatch == 7 &&
        XAmp::Core::kVersionBuild >= 0,
        "version constants");
    const auto current = ParseReleaseVersion("0.2.7.35");
    const auto newer = ParseReleaseVersion("v0.2.7.36-beta");
    const auto older = ParseReleaseVersion("v0.2.7.9-beta");
    Check(current && newer && older && *newer > *current && *older < *current,
        "release versions compare numerically including beta tags");
    Check(ParseReleaseVersion("v0.2.7.35-beta") == current,
        "release suffix does not make the same package version newer");
    Check(!ParseReleaseVersion("v0.2.7") && !ParseReleaseVersion("v0.2.7.36-") &&
        !ParseReleaseVersion("v0.2.7.36-beta/unsafe") && !ParseReleaseVersion("v0.2.7.65536") &&
        !ParseReleaseVersion("v0.2.7.36.1"),
        "invalid and out-of-range release tags are ignored");
}

void TestFormatsRegistry()
{
    using namespace XAmp::Core;
    const auto all = AllFormats();
    Check(all.size() >= 215, "formats registry has 215+ entries including video");
    Check(IsDecodableFormat("C:\\Music\\track.FLAC"), "case-insensitive FLAC decodable");
    Check(IsDecodableFormat("song.mp3") && IsDecodableFormat("song.opus") && IsDecodableFormat("song.m4a"),
        "core lossy formats decodable");
    Check(IsVideoFormat("clip.mp4") && IsVideoFormat("movie.MKV") && IsVideoFormat("demo.webm") &&
          IsDecodableFormat("clip.mp4") && !IsVideoFormat("track.flac"),
        "video formats registered and decodable");
    Check(IsKnownFormat("song.mid") && !IsDecodableFormat("song.mid"), "MIDI known but gated for M3");
    Check(BadgeForFormat("track.flac") == "FLAC" && BadgeForFormat("boss.nsf") == "NES" && BadgeForFormat("clip.mp4") == "MP4",
        "format badges match");
}

void TestConfigRoundTripAndReset()
{
    using namespace XAmp::Core;
    Check(Settings{}.visMode == 17 && ParseSettings("").visMode == 17 &&
          ParseSettings("volume=70\n").visMode == 17,
        "default visualizer is Isometric EQ even when a config has no visualizer");
    Settings selection;
    selection.visMode = 9;
    Check(ParseSettings(SerializeSettings(selection)).visMode == 9,
        "selected visualizer is preserved across sessions");
    Settings s;
    s.themeIdx = 3;
    s.visMode = 35;
    s.visFavoritesMask = (std::uint64_t{ 1 } << 4) | (std::uint64_t{ 1 } << 35);
    s.visAutoCycleSec = 30;
    s.skinSmoothFilter = true;
    s.skinScalePct = 200;
    s.volume = 64;
    s.balance = -25;
    s.eqEnabled = false;
    s.eqPreamp = 3.5f;
    s.eqBands[4] = -6.25f;
    s.lastTrackIdx = 5;
    s.lastPosSec = 42.5;
    s.lastBrowserDir = "E:\\Music\\Synthwave";
    s.welcomeSeen = true;
    s.unknownKeys.emplace_back("future_flag", "hello");

    const std::string ini = SerializeSettings(s);
    bool malformed = false;
    Settings parsed = ParseSettings(ini, &malformed);

    Check(!malformed, "config round-trip clean");
    Check(ParseSettings("skin_scale_pct=100\n").skinScalePct == 100 &&
          ParseSettings("skin_scale_pct=150\n").skinScalePct == 150, "config keeps 1x and 1.5x skin sizes");
    Check(
        parsed.themeIdx == 3 &&
        parsed.visMode == 35 &&
        parsed.visFavoritesMask == ((std::uint64_t{ 1 } << 4) | (std::uint64_t{ 1 } << 35)) &&
        parsed.visAutoCycleSec == 30 &&
        parsed.skinSmoothFilter &&
        parsed.skinScalePct == 200 &&
        parsed.volume == 64 &&
        parsed.balance == -25 &&
        !parsed.eqEnabled &&
        std::abs(parsed.eqPreamp - 3.5f) < 0.02f &&
        std::abs(parsed.eqBands[4] - (-6.25f)) < 0.02f &&
        parsed.lastBrowserDir == "E:\\Music\\Synthwave" &&
        parsed.welcomeSeen &&
        parsed.unknownKeys.size() == 1 &&
        parsed.unknownKeys[0].first == "future_flag",
        "config fields and unknown keys preserved");

    const auto older = ParseSettings("vis_mode=60\nvis_favorites=" +
        std::to_string((std::uint64_t{ 1 } << 4) | (std::uint64_t{ 1 } << 12) | (std::uint64_t{ 1 } << 38)) + "\n");
    Check(older.visMode == 37 && older.visFavoritesMask == ((std::uint64_t{ 1 } << 4) | (std::uint64_t{ 1 } << 24)),
        "config moves visualizers saved under the first list");
    Check(ParseSettings("vis_mode=2\n").visMode == 2 && ParseSettings("vis_mode=15\n").visMode == 4,
        "config keeps the first visualizers and replaces the removed ones");

    // Of the second list: Starfield; Neon Harbor (33) and Night City (32), which is gone.
    const auto second = ParseSettings("vis_list=2\nvis_mode=55\nvis_favorites=" +
        std::to_string((std::uint64_t{ 1 } << 33) | (std::uint64_t{ 1 } << 32)) + "\n");
    Check(second.visMode == 37 && second.visFavoritesMask == (std::uint64_t{ 1 } << 24) &&
          ParseSettings("vis_list=2\nvis_mode=32\n").visMode == 24,
        "config moves visualizers saved under the second list");

    // Legacy alias + clamping
    const auto legacy = ParseSettings("nerd_font_notice_seen=1\r\nvolume=999\r\nbalance=-500\r\n");
    Check(legacy.welcomeSeen && legacy.volume == 100 && legacy.balance == -100,
        "config legacy alias and range clamping");

    parsed.ResetDefaults();
    Check(
        parsed.volume == 82 &&
        parsed.themeIdx == 0 &&
        parsed.lastBrowserDir == "E:\\Music\\Synthwave" &&
        parsed.lastTrackIdx == 5 &&
        parsed.welcomeSeen &&
        parsed.unknownKeys.size() == 1,
        "config reset preserves browser dir, session, welcome, and unknown keys");
}

void TestPlaylistAndM3u8()
{
    using namespace XAmp::Core;
    FirstRunAutoplay autoplay;
    Check(!autoplay.Advance(3.0f), "welcome autoplay is inactive unless explicitly started");
    autoplay.Start();
    Check(!autoplay.Advance(1.0f) && !autoplay.Advance(0.9f) && autoplay.Advance(0.11f) &&
          !autoplay.Advance(3.0f), "welcome autoplay fires once after two seconds");
    autoplay.Start();
    autoplay.Cancel();
    Check(!autoplay.Advance(3.0f), "welcome autoplay can be cancelled by user playback controls");
    Playlist firstRun;
    firstRun.AddFile("welcome.mp3");
    firstRun.currentIdx = 0;
    Check(Settings{}.repeat == 0 && ParseSettings("").repeat == 0 &&
          firstRun.repeat == RepeatMode::Off && !firstRun.NextIndex(true).has_value(),
        "first run defaults to repeat Off and stops after the welcome track");
    Check(ParseSettings("repeat=1\n").repeat == 1 && ParseSettings("repeat=2\n").repeat == 2,
        "saved repeat All and One preferences are preserved");
    Playlist pl;
    Check(pl.LoadDemoTracks() == 12, "playlist seeds 12 built-in demos");
    Check(pl.AddFile("E:\\Music\\Rock\\song1.flac") && !pl.AddFile("e:\\music\\rock\\SONG1.FLAC"),
        "playlist deduplicates exact path case-insensitively");

    const std::string m3u = SerializeM3u8(pl);
    Playlist restored;
    std::size_t skipped = 0;
    const std::size_t loaded = ParseM3u8(
        m3u + "#EXTINF:120,Missing\nE:\\Missing\\gone.mp3\n",
        restored,
        [](std::string_view p) { return p == "E:\\Music\\Rock\\song1.flac"; },
        &skipped);
    Check(loaded == 13 && skipped == 1 && restored.Tracks().size() == 13,
        "M3U8 round-trip restores demos/files and counts missing entries");

    restored.currentIdx = 0;
    restored.repeat = RepeatMode::One;
    Check(restored.NextIndex(true) == std::size_t{ 0 }, "repeat One stays on track");
    restored.repeat = RepeatMode::All;
    restored.currentIdx = restored.Tracks().size() - 1;

    // Test SortByName preserves currentIdx/selectedIdx and sorts case-insensitively
    Playlist sortPl;
    sortPl.AddFile("E:\\z_movie.mkv");
    sortPl.AddFile("E:\\alpha.mp3");
    sortPl.AddFile("E:\\Beta.flac");
    sortPl.currentIdx = 0; // z_movie
    sortPl.selectedIdx = 2; // Beta
    sortPl.SortByName();
    Check(sortPl.Tracks().size() == 3 &&
          sortPl.Tracks()[0].displayName == "alpha" &&
          sortPl.Tracks()[1].displayName == "Beta" &&
          sortPl.Tracks()[2].displayName == "z_movie" &&
          sortPl.currentIdx == std::size_t{ 2 } &&
          sortPl.selectedIdx == 1,
        "playlist SortByName sorts case-insensitively and tracks current/selected");

    // Test RemoveIndices (batch multi-select removal)
    const std::size_t batchRemoved = sortPl.RemoveIndices({ 0, 2, 0, 99 });
    Check(batchRemoved == 2 &&
          sortPl.Tracks().size() == 1 &&
          sortPl.Tracks()[0].displayName == "Beta" &&
          !sortPl.currentIdx.has_value() &&
          sortPl.selectedIdx == 0,
        "playlist RemoveIndices removes batch cleanly and updates indices");
    Check(restored.NextIndex(true) == std::size_t{ 0 }, "repeat All wraps to start");
    restored.repeat = RepeatMode::Off;
    Check(!restored.NextIndex(true).has_value(), "repeat Off stops at end");

    Check(restored.RemoveFolder("E:\\Music\\Rock") == 1, "folder removal removes matching tracks");
}

void TestBrowserModel()
{
    using namespace XAmp::Core;
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() /
        ("xamp-browser-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    const fs::path music = root / "Music";
    const fs::path hidden = root / "Hidden";
    const fs::path systemFile = root / "system.mp3";
    const fs::path hiddenFile = root / "hidden.mp3";
    const fs::path nestedFile = music / "song.mp3";
    const fs::path systemSub = root / "movie.srt";
    const bool created = fs::create_directory(root) && fs::create_directory(music) && fs::create_directory(hidden);
    if (created)
    {
        std::ofstream(systemFile).put('x');
        std::ofstream(hiddenFile).put('x');
        std::ofstream(nestedFile).put('x');
        std::ofstream(systemSub).put('x');
        const bool attributesSet =
            SetFileAttributesW(music.c_str(), FILE_ATTRIBUTE_SYSTEM) &&
            SetFileAttributesW(hidden.c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM) &&
            SetFileAttributesW(systemFile.c_str(), FILE_ATTRIBUTE_SYSTEM) &&
            SetFileAttributesW(hiddenFile.c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM) &&
            SetFileAttributesW(systemSub.c_str(), FILE_ATTRIBUTE_SYSTEM);
        Check(attributesSet, "browser test fixture sets Windows attributes");
        if (attributesSet)
        {
            const auto path = XAmp::Platform::Win32FileSystem::WideToUtf8(root.wstring());
            const auto entries = XAmp::Platform::Win32FileSystem::ListDirectory(path);
            const auto contains = [&](std::string_view name) {
                return std::any_of(entries.begin(), entries.end(), [name](const BrowserEntry& entry) {
                    return entry.name == name;
                });
            };
            const auto scan = XAmp::Platform::Win32FileSystem::ScanDirectoryForAudio(path, true);
            Check(contains("Music") && contains("system.mp3") && !contains("Hidden") && !contains("hidden.mp3"),
                "browser shows System items but hides Hidden items");
            Check(XAmp::Platform::Win32FileSystem::HasSubdirectories(path) && scan.files.size() == 2,
                "recursive scan includes visible System folders and media");
            const auto subtitles = XAmp::Platform::Win32FileSystem::ListSubtitleFilesInFolder(path + "\\movie.mp4");
            const auto mp3s = XAmp::Platform::Win32FileSystem::ListFilesWithExtension(path, ".mp3");
            Check(subtitles.size() == 1 && mp3s.size() == 1,
                "System subtitle and extension discovery ignores only Hidden items");
        }
        SetFileAttributesW(music.c_str(), FILE_ATTRIBUTE_NORMAL);
        SetFileAttributesW(hidden.c_str(), FILE_ATTRIBUTE_NORMAL);
        SetFileAttributesW(systemFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        SetFileAttributesW(hiddenFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        SetFileAttributesW(systemSub.c_str(), FILE_ATTRIBUTE_NORMAL);
        fs::remove(systemFile);
        fs::remove(hiddenFile);
        fs::remove(nestedFile);
        fs::remove(systemSub);
        fs::remove(music);
        fs::remove(hidden);
        fs::remove(root);
    }
    else
        Check(false, "browser test fixture created");
    Check(IsWindowsDriveRoot("E:\\") && IsWindowsDriveRoot("C:") && !IsWindowsDriveRoot("E:\\Music"),
        "drive root detection");
    Check(ParentDirectoryPath("E:\\Music\\Album") == "E:\\Music" &&
          ParentDirectoryPath("E:\\Music") == "E:\\" &&
          ParentDirectoryPath("E:\\").empty(),
        "parent directory resolution");

    std::vector<BrowserEntry> entries = {
        { "zeta.mp3", "zeta.mp3", BrowserEntryKind::File, "MP3" },
        { "Alpha", "Alpha", BrowserEntryKind::Dir, "DIR" },
        { "..", "..", BrowserEntryKind::Parent, "UP" },
        { "beta.flac", "beta.flac", BrowserEntryKind::File, "FLAC" },
    };
    SortBrowserEntries(entries);
    Check(
        entries[0].kind == BrowserEntryKind::Parent &&
        entries[1].name == "Alpha" &&
        entries[2].name == "beta.flac" &&
        entries[3].name == "zeta.mp3",
        "browser sorts parent -> dirs -> files case-insensitively");
}

void TestEqualizerAndAnalyzer()
{
    using namespace XAmp::Core::Dsp;
    GraphicEq eq(48000.0f);
    eq.SetBand(4, 9.0f); // 1 kHz +9 dB
    eq.Recompute();
    Check(eq.EvaluateCurveDb(1000.0f) > 7.5f && std::abs(eq.EvaluateCurveDb(60.0f)) < 1.0f,
        "graphic EQ boosts target 1 kHz band cleanly");

    eq.SetEnabled(false);
    Check(eq.EvaluateCurveDb(1000.0f) == 0.0f, "graphic EQ bypass returns flat 0 dB");

    Analyzer analyzer(48000.0f);
    std::array<float, 1024> l{};
    std::array<float, 1024> r{};
    constexpr float kTwoPi = 6.28318530718f;
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        const float t = static_cast<float>(i) / 48000.0f;
        const float s = 0.35f * std::sin(kTwoPi * 120.0f * t) + 0.25f * std::sin(kTwoPi * 1200.0f * t);
        l[i] = s;
        r[i] = s;
    }
    for (int step = 0; step < 12; ++step)
    {
        analyzer.PushSamples(l.data(), r.data(), l.size());
        analyzer.Update(0.016f, true, nullptr);
    }
    float maxBar = 0.0f;
    for (float b : analyzer.bars)
        maxBar = std::max(maxBar, b);
    Check(analyzer.vuL > 0.85f && analyzer.vuR > 0.85f && maxBar > 0.85f && analyzer.phaseCorr > 0.9f,
        "analyzer studio VU, FFT bars, and mono phase correlation calibrated");
}

void TestDemoSynthAll12Songs()
{
    using namespace XAmp::Core::Synth;
    const auto songs = DemoSongs();
    Check(songs.size() == 12, "demo synth registers all 12 tui-amp songs");

    bool allNonSilentAndBounded = true;
    std::array<float, 4800> l{};
    std::array<float, 4800> r{};
    for (std::size_t i = 0; i < songs.size(); ++i)
    {
        FmSynth synth(i, 48000.0f);
        float peak = 0.0f;
        for (int block = 0; block < 4; ++block)
        {
            synth.RenderStereo(l.data(), r.data(), l.size());
            for (std::size_t s = 0; s < l.size(); ++s)
            {
                if (!std::isfinite(l[s]) || !std::isfinite(r[s]) || std::abs(l[s]) > 1.05f || std::abs(r[s]) > 1.05f)
                    allNonSilentAndBounded = false;
                peak = std::max(peak, std::max(std::abs(l[s]), std::abs(r[s])));
            }
        }
        if (peak < 0.05f || !synth.Snapshot().valid)
            allNonSilentAndBounded = false;
    }
    Check(allNonSilentAndBounded, "all 12 demo songs render non-silent bounded stereo audio + tracker snapshot");
}

void TestGamepadLogic()
{
    using namespace XAmp::Core;
    GamepadLogic logic;
    RawGamepadSnapshot raw{};
    raw.connected = true;
    raw.connectedCount = 1;
    raw.buttons = ButtonMask(GamepadButton::A) | ButtonMask(GamepadButton::DPadDown);
    raw.leftTrigger = 0.25f;

    const auto f1 = logic.Update(raw, 0.016f);
    Check(HasButton(f1.pressed, GamepadButton::A) &&
          HasButton(f1.pressed, GamepadButton::LeftTrigger) &&
          HasRepeat(f1.repeatTriggers, RepeatAction::Down),
        "gamepad press edges, triggers, and initial repeat");

    const auto f2 = logic.Update(raw, 0.320f);
    Check(HasRepeat(f2.repeatTriggers, RepeatAction::Down), "gamepad directional repeat after 300ms");

    logic.ClearHeld();
    const auto resumed = logic.Update(raw, 0.016f);
    Check(resumed.pressed == 0 && HasButton(resumed.held, GamepadButton::A),
        "gamepad resume rebaseline prevents synthetic press");
}

void TestLogRotation()
{
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "xamp-test-log-rotation";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    const fs::path active = tempDir / "xamp.log";
    const fs::path backup = tempDir / "xamp.1.log";
    {
        std::ofstream out(active, std::ios::binary);
        out << std::string(128, 'A');
    }
    Check(XAmp::Core::RotateLogIfNeeded(active, backup, 64) && fs::exists(backup),
        "log rotation moves active log at threshold");
    fs::remove_all(tempDir, ec);
}

void TestProbeHelpersAndPerfMetrics()
{
    using namespace XAmp::Core;

    Check(JsonEscape("a\"b\\c\n\t") == "a\\\"b\\\\c\\n\\t", "probe json escape");
    Check(UrlDecode("E%3A%5CVideos%20HD%5Ctest+clip.mp4") == "E:\\Videos HD\\test clip.mp4", "probe url decode");

    std::string path, query;
    SplitHttpTarget("/play?path=E%3A%5Cclip.mp4&index=2", path, query);
    Check(path == "/play" && QueryParam(query, "index") == "2" && QueryParam(query, "missing").empty(),
        "probe http target split and query param");

    Check(TailLines("l1\nl2\nl3\nl4\n", 2) == "l3\nl4\n", "probe tail_lines");

    Check(IsProbeControlAuthorized("POST", "POST /play HTTP/1.1\r\nHost: x\r\nX-XAmp-Control: 1\r\n\r\n"),
        "probe control auth accepts POST + header");
    Check(!IsProbeControlAuthorized("GET", "GET /play HTTP/1.1\r\nX-XAmp-Control: 1\r\n\r\n") &&
          !IsProbeControlAuthorized("POST", "POST /play HTTP/1.1\r\nHost: x\r\n\r\n"),
        "probe control auth rejects GET or missing header");

    const double vals[] = { 10.0, 20.0, 30.0, 40.0, 50.0 };
    const PerfStats st = ComputePerfStats(vals, 5);
    Check(st.samples == 5 && std::abs(st.avg - 30.0) < 0.01 &&
          std::abs(st.minVal - 10.0) < 0.01 && std::abs(st.p50 - 30.0) < 0.01 &&
          std::abs(st.maxVal - 50.0) < 0.01,
        "probe perf stats computation");

    PerfMetrics metrics;
    metrics.SetHwAccelAvailable("d3d11va,d3d12va");
    RenderFrameSample rs{};
    rs.frameTotalMs = 25.0;
    rs.videoUploadMs = 3.5;
    rs.uiMs = 2.0;
    rs.presentMs = 12.0;
    rs.hadVideoUpload = true;
    metrics.RecordRenderFrame(rs);
    metrics.RecordVideoDecode(18.5);
    metrics.RecordSwsScale(7.2);
    metrics.RecordDemuxRead(1.1);
    metrics.RecordAvSyncLag(45.0);
    metrics.videoFramesDecoded.fetch_add(1);
    metrics.videoFramesConverted.fetch_add(1);
    metrics.videoFramesUploaded.fetch_add(1);

    const std::string json = metrics.BuildPerfJson(false);
    Check(json.find("\"dominant_stage\":\"video_decode\"") != std::string::npos &&
          json.find("\"hwaccel_available\":\"d3d11va,d3d12va\"") != std::string::npos &&
          json.find("\"slow_gt20_window\":1") != std::string::npos,
        "perf metrics builds valid telemetry json with dominant stage");

    (void)metrics.BuildPerfJson(true);
    const std::string afterReset = metrics.BuildPerfJson(false);
    Check(afterReset.find("\"total_frames\":0") != std::string::npos &&
          afterReset.find("\"hwaccel_available\":\"d3d11va,d3d12va\"") != std::string::npos,
        "perf metrics reset clears counters while preserving hwaccel list");
}

void TestSubtitlesParser()
{
    using namespace XAmp::Core;

    Check(IsSubtitleFile("movie.srt") && IsSubtitleFile("MOVIE.VTT") &&
          IsSubtitleFile("ep01.ass") && IsSubtitleFile("ep01.SSA") &&
          !IsSubtitleFile("movie.mkv"),
        "subtitle extension detection");

    // Latin-1 / Windows-1252 PT-BR SRT with HTML tags
    std::string srt = "1\r\n00:00:01,500 --> 00:00:04,250\r\n<i>Ol\xE1, cora\xE7\xE3o!</i>\r\n\r\n"
                      "2\r\n00:00:05,000 --> 00:00:08,000\r\nSegunda linha\r\n";
    const auto srtCues = ParseSubtitleFile("filme.srt", srt);
    Check(srtCues.size() == 2 &&
          std::abs(srtCues[0].startSec - 1.5) < 0.01 &&
          srtCues[0].text == "Ol\xC3\xA1, cora\xC3\xA7\xC3\xA3o!" &&
          ActiveSubtitleTextAt(srtCues, 2.0) == "Ol\xC3\xA1, cora\xC3\xA7\xC3\xA3o!" &&
          ActiveSubtitleTextAt(srtCues, 4.5).empty(),
        "SRT parser decodes Latin-1 PT-BR accents, strips HTML tags, and queries by time");

    // ASS parser + override tag stripping + \N line breaks
    const std::string ass =
        "[Events]\n"
        "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n"
        "Dialogue: 0,0:00:10.00,0:00:14.50,Default,,0,0,0,,{\\an8\\i1}Hello{\\i0}\\NWorld\n";
    const auto assCues = ParseSubtitleFile("anime.ass", ass);
    Check(assCues.size() == 1 &&
          std::abs(assCues[0].startSec - 10.0) < 0.01 &&
          assCues[0].text == "Hello\nWorld" &&
          ActiveSubtitleTextAt(assCues, 12.0) == "Hello\nWorld",
        "ASS parser strips override tags and converts \\N line breaks");

    // FFmpeg AVSubtitleRect::ass payload extraction (8 commas before text)
    const std::string ffAss = "12,0,Default,,0,0,0,,{\\pos(10,20)}Test\\NLine";
    Check(CleanSubtitleText(ExtractAssPayload(ffAss)) == "Test\nLine",
        "FFmpeg AVSubtitleRect ASS payload extraction and cleaning");
}

void TestWinampSkins()
{
    using namespace XAmp::Core;

    Check(FormatSkinDisplayName("TUI-AMP.wsz") == "TUI-AMP" &&
          FormatSkinDisplayName("WinAmp_II.wsz") == "WinAmp II" &&
          FormatSkinDisplayName("E:\\skins\\Bento_Classified.WSZ") == "Bento Classified",
        "Winamp skin display name formatting");

    Settings cfg;
    cfg.skinName = "TUI-AMP.wsz";
    const Settings parsedCfg = ParseSettings(SerializeSettings(cfg));
    Check(parsedCfg.skinName == "TUI-AMP.wsz", "config persists skin_name round-trip");

#ifdef XAMP_ASSETS_SKINS_DIR
    const std::filesystem::path skinsDir(XAMP_ASSETS_SKINS_DIR);
    std::vector<std::filesystem::path> wszFiles;
    if (std::filesystem::exists(skinsDir))
    {
        for (const auto& entry : std::filesystem::directory_iterator(skinsDir))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".wsz")
                wszFiles.push_back(entry.path());
        }
    }
    Check(wszFiles.size() >= 30, "all 30 bundled WACUP .wsz skins present");

    std::size_t loadedCount = 0;
    std::size_t magentaSprites = 0;
    std::size_t eqSheets = 0;
    std::size_t eqSpritesReady = 0;
    for (const auto& fullPath : wszFiles)
    {
        const std::string fileName = fullPath.filename().string();
        std::ifstream f(fullPath, std::ios::binary | std::ios::ate);
        std::vector<std::uint8_t> bytes;
        if (f)
        {
            const auto sz = f.tellg();
            if (sz > 0)
            {
                bytes.resize(static_cast<std::size_t>(sz));
                f.seekg(0, std::ios::beg);
                f.read(reinterpret_cast<char*>(bytes.data()), sz);
            }
        }
        WinampSkin skin;
        std::string err;
        const bool ok = !bytes.empty() && LoadWinampSkinFromBytes(bytes, FormatSkinDisplayName(fileName), skin, &err, 3);
        if (ok)
        {
            if (skin.HasSheet(SkinSheet::EqMain) && skin.Sheet(SkinSheet::EqMain).width >= 275 &&
                skin.Sheet(SkinSheet::EqMain).height >= 293)
            {
                ++eqSheets;
                bool ready = skin.FindSprite(SkinSheet::EqMain, 0, 0, 275, 116) &&
                    skin.FindSprite(SkinSheet::EqMain, 0, 134, 275, 14) &&
                    skin.FindSprite(SkinSheet::EqMain, 0, 164, 11, 11) &&
                    skin.FindSprite(SkinSheet::EqMain, 69, 119, 26, 12) &&
                    skin.FindSprite(SkinSheet::EqMain, 224, 164, 44, 12);
                for (int i = 0; i < 28; ++i)
                    ready = ready && skin.FindSprite(SkinSheet::EqMain, 13 + (i % 14) * 15,
                        164 + (i / 14) * 65, 14, 63);
                if (ready)
                    ++eqSpritesReady;
            }
            // Everything linear filtering can reach: the sprite plus one atlas texel on each side.
            for (const auto& s : skin.sprites)
            {
                const int x0 = static_cast<int>(std::lround(s.u0 * static_cast<float>(skin.atlasWidth))) - 1;
                const int y0 = static_cast<int>(std::lround(s.v0 * static_cast<float>(skin.atlasHeight))) - 1;
                bool magenta = false;
                for (int y = y0; y < y0 + s.visibleH * 3 + 2; ++y)
                {
                    for (int x = x0; x < x0 + s.visibleW * 3 + 2; ++x)
                    {
                        const std::uint8_t* px = skin.atlasRgba.data() +
                            (static_cast<std::size_t>(y) * skin.atlasWidth + static_cast<std::size_t>(x)) * 4u;
                        magenta |= px[0] == 255 && px[1] == 0 && px[2] == 255;
                    }
                }
                if (magenta)
                {
                    ++magentaSprites;
                    std::cerr << "  Magenta in " << fileName << " sheet " << static_cast<int>(s.sheet)
                              << " at " << s.sx << "," << s.sy << "\n";
                }
            }
        }
        if (ok && skin.IsValid() && skin.HasSheet(SkinSheet::Main))
            ++loadedCount;
        else
            std::cerr << "  Skin failed: " << fileName << " (" << err << ")\n";
    }
    Check(eqSheets > 0 && eqSheets == eqSpritesReady, "Winamp equalizer sprites are available for complete skins");
    Check(loadedCount == wszFiles.size(), "every bundled WACUP .wsz skin decodes cleanly into a valid atlas");
    Check(magentaSprites == 0, "no magenta guide pixels reachable from any skin sprite");
#endif
}
}

int main()
{
    TestVersion();
    TestFormatsRegistry();
    TestConfigRoundTripAndReset();
    TestPlaylistAndM3u8();
    TestBrowserModel();
    TestEqualizerAndAnalyzer();
    TestDemoSynthAll12Songs();
    TestGamepadLogic();
    TestLogRotation();
    TestProbeHelpersAndPerfMetrics();
    TestSubtitlesParser();
    TestWinampSkins();

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All X-Amp.Tests passed.\n";
    return 0;
}
