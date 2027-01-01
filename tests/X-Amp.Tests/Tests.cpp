#include "Core/BrowserModel.h"
#include "Core/Config.h"
#include "Core/Dsp/Analyzer.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Formats.h"
#include "Core/GamepadLogic.h"
#include "Core/LogRotation.h"
#include "Core/Playlist.h"
#include "Core/Synth/DemoSynth.h"
#include "Core/Version.h"

#include <array>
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
    Check(
        XAmp::Core::kVersionMajor == 0 &&
        XAmp::Core::kVersionMinor == 2 &&
        XAmp::Core::kVersionPatch == 2 &&
        XAmp::Core::kVersionBuild >= 0,
        "version constants");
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
    Settings s;
    s.themeIdx = 3;
    s.visMode = 2;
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
    Check(
        parsed.themeIdx == 3 &&
        parsed.visMode == 2 &&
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
    Check(restored.NextIndex(true) == std::size_t{ 0 }, "repeat All wraps to start");
    restored.repeat = RepeatMode::Off;
    Check(!restored.NextIndex(true).has_value(), "repeat Off stops at end");

    Check(restored.RemoveFolder("E:\\Music\\Rock") == 1, "folder removal removes matching tracks");
}

void TestBrowserModel()
{
    using namespace XAmp::Core;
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

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All X-Amp.Tests passed.\n";
    return 0;
}
