#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace XAmp::Core
{
inline constexpr std::size_t kEqBandCount = 10;
inline constexpr std::size_t kThemeCount = 6;
inline constexpr std::size_t kVisualizerCount = 4;
inline constexpr std::size_t kEqPresetCount = 10;
inline constexpr std::size_t kMidiEngineCount = 6;

struct Settings
{
    // Visual & Layout
    std::size_t themeIdx = 0;
    std::string skinName; // Empty = native theme; otherwise .wsz filename or full path
    bool skinNearestFilter = false; // false = Bilinear (default), true = Nearest (pixel-art)
    std::uint8_t visMode = 0; // 0=Winamp FFT (default), 1=CRT Scope, 2=Waterfall, 3=AdTracker II
    bool showEq = true;
    bool showPl = true;
    bool showRemaining = false;
    bool vuPeakHold = true;
    std::uint32_t marqueeSpeed = 8; // 0..24
    std::uint32_t fpsCap = 60;      // 30, 60, 120

    // Playback & Resume
    bool autoResume = true;
    bool rememberPosition = true;
    bool rememberPlaylist = true;
    bool autoLoadDemos = true;
    std::uint32_t seekStepSec = 5;  // 1..60
    std::uint8_t midiEngine = 0;    // 0..5

    // Audio & EQ State
    std::uint32_t volume = 82;      // 0..100
    std::int32_t balance = 0;       // -100..100
    bool muted = false;
    bool shuffle = false;
    std::uint8_t repeat = 1;        // 0=Off, 1=All, 2=One
    bool eqEnabled = true;
    std::size_t eqPreset = 0;
    float eqPreamp = 0.0f;          // -12..12
    std::array<float, kEqBandCount> eqBands{};

    // Last Session State
    std::int32_t lastTrackIdx = -1;
    double lastPosSec = 0.0;
    bool wasPlaying = false;
    bool welcomeSeen = false;
    std::string lastBrowserDir;

    // Forward-compatibility preservation
    std::vector<std::pair<std::string, std::string>> unknownKeys;

    void ResetDefaults();
};

[[nodiscard]] Settings ParseSettings(std::string_view content, bool* outHadMalformedLines = nullptr);
[[nodiscard]] std::string SerializeSettings(const Settings& settings);
}
