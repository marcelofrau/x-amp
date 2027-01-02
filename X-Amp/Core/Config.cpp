#include "Config.h"

#include <array>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace XAmp::Core
{
namespace
{
std::string_view Trim(std::string_view sv) noexcept
{
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n'))
        sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n'))
        sv.remove_suffix(1);
    return sv;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

bool ParseBool(std::string_view val, bool fallback, bool& ok) noexcept
{
    if (val == "1" || EqualsIgnoreCase(val, "true") || EqualsIgnoreCase(val, "on") || EqualsIgnoreCase(val, "yes"))
    {
        ok = true;
        return true;
    }
    if (val == "0" || EqualsIgnoreCase(val, "false") || EqualsIgnoreCase(val, "off") || EqualsIgnoreCase(val, "no"))
    {
        ok = true;
        return false;
    }
    ok = false;
    return fallback;
}

template <typename IntT>
IntT ParseInt(std::string_view val, IntT fallback, bool& ok) noexcept
{
    IntT parsed{};
    const char* begin = val.data();
    const char* end = val.data() + val.size();
    const auto [ptr, ec] = std::from_chars(begin, end, parsed);
    if (ec == std::errc{} && ptr == end)
    {
        ok = true;
        return parsed;
    }
    ok = false;
    return fallback;
}

double ParseDouble(std::string_view val, double fallback, bool& ok) noexcept
{
    double parsed = 0.0;
    const char* begin = val.data();
    const char* end = val.data() + val.size();
    const auto [ptr, ec] = std::from_chars(begin, end, parsed);
    if (ec == std::errc{} && ptr == end && std::isfinite(parsed))
    {
        ok = true;
        return parsed;
    }
    ok = false;
    return fallback;
}

std::string FormatFixed2(double value)
{
    char buf[48]{};
    // Always uses '.' decimal in C locale.
    std::snprintf(buf, sizeof(buf), "%.2f", value);
    for (char& c : buf)
    {
        if (c == ',')
            c = '.';
    }
    return buf;
}

// Which list of visualizers `vis_mode` and `vis_favorites` count in. The first had 61, with 13 in places
// 7 to 19 that are gone; eight others took places 7 to 14, and those after moved down by five. The second
// had 56, and the third closes the gaps of the 18 taken out of it.
constexpr std::uint32_t kVisualizerList = 3;

std::uint32_t FromFirstList(std::uint32_t mode)
{
    constexpr std::uint32_t kStowage = 4;
    return mode < 8 ? mode : mode < 20 ? kStowage : mode - 5;
}

std::uint64_t FavoritesFromFirstList(std::uint64_t mask)
{
    return (mask & 0xFFu) | ((mask >> 20) << 15);
}

constexpr std::uint32_t kSecondListCount = 56;
constexpr std::array<std::uint32_t, 18> kGoneFromSecondList = { 16, 17, 22, 23, 24, 26, 27, 28, 32, 34, 37, 38, 39, 40, 46, 49, 50, 51 };

// One that is gone gives the one that followed it.
std::uint32_t FromSecondList(std::uint32_t mode)
{
    const auto before = std::count_if(kGoneFromSecondList.begin(), kGoneFromSecondList.end(), [mode](std::uint32_t gone) { return gone < mode; });
    return mode - static_cast<std::uint32_t>(before);
}

std::uint64_t FavoritesFromSecondList(std::uint64_t mask)
{
    std::uint64_t kept = 0;
    for (std::uint32_t mode = 0; mode < kSecondListCount; ++mode)
    {
        const bool gone = std::find(kGoneFromSecondList.begin(), kGoneFromSecondList.end(), mode) != kGoneFromSecondList.end();
        if (!gone && ((mask >> mode) & 1u) != 0)
            kept |= std::uint64_t{ 1 } << FromSecondList(mode);
    }
    return kept;
}
}

void Settings::ResetDefaults()
{
    const std::string savedDir = lastBrowserDir;
    const std::int32_t savedTrack = lastTrackIdx;
    const double savedPos = lastPosSec;
    const bool savedPlaying = wasPlaying;
    const bool savedWelcome = welcomeSeen;
    const auto savedUnknown = unknownKeys;

    *this = Settings{};
    lastBrowserDir = savedDir;
    lastTrackIdx = savedTrack;
    lastPosSec = savedPos;
    wasPlaying = savedPlaying;
    welcomeSeen = savedWelcome;
    unknownKeys = savedUnknown;
}

Settings ParseSettings(std::string_view content, bool* outHadMalformedLines)
{
    Settings s;
    bool malformed = false;
    std::uint32_t visList = 1;
    std::uint32_t visMode = s.visMode;
    bool hasVisMode = false;

    std::size_t pos = 0;
    while (pos <= content.size())
    {
        const std::size_t next = content.find('\n', pos);
        const std::string_view rawLine = next == std::string_view::npos
            ? content.substr(pos)
            : content.substr(pos, next - pos);
        pos = next == std::string_view::npos ? content.size() + 1 : next + 1;

        const std::string_view line = Trim(rawLine);
        if (line.empty() || line.front() == '#' || line.front() == ';' || line.front() == '[')
            continue;

        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos)
        {
            malformed = true;
            continue;
        }

        const std::string_view key = Trim(line.substr(0, eq));
        const std::string_view val = Trim(line.substr(eq + 1));
        if (key.empty())
        {
            malformed = true;
            continue;
        }

        bool ok = true;
        if (key == "theme_idx")
        {
            s.themeIdx = ParseInt<std::size_t>(val, s.themeIdx, ok) % kThemeCount;
        }
        else if (key == "skin_name")
        {
            s.skinName = std::string(val);
        }
        else if (key == "skin_nearest")
        {
            // Retired by skin_smooth / skin_scale_pct
        }
        else if (key == "skin_smooth")
        {
            s.skinSmoothFilter = ParseBool(val, s.skinSmoothFilter, ok);
        }
        else if (key == "skin_scale_pct")
        {
            const std::uint32_t pct = ParseInt<std::uint32_t>(val, s.skinScalePct, ok);
            s.skinScalePct = pct >= 200u ? 200u : (pct <= 100u ? 100u : 150u);
        }
        else if (key == "vis_list")
        {
            visList = ParseInt<std::uint32_t>(val, visList, ok);
        }
        else if (key == "vis_mode")
        {
            visMode = ParseInt<std::uint32_t>(val, visMode, ok);
            hasVisMode = hasVisMode || ok;
        }
        else if (key == "vis_favorites")
        {
            s.visFavoritesMask = ParseInt<std::uint64_t>(val, s.visFavoritesMask, ok);
        }
        else if (key == "vis_auto_cycle_sec")
        {
            const std::uint32_t sec = ParseInt<std::uint32_t>(val, s.visAutoCycleSec, ok);
            s.visAutoCycleSec = std::clamp(sec, 0u, 600u);
        }
        else if (key == "show_eq")
        {
            s.showEq = ParseBool(val, s.showEq, ok);
        }
        else if (key == "show_pl")
        {
            s.showPl = ParseBool(val, s.showPl, ok);
        }
        else if (key == "show_remaining")
        {
            s.showRemaining = ParseBool(val, s.showRemaining, ok);
        }
        else if (key == "vu_peak_hold")
        {
            s.vuPeakHold = ParseBool(val, s.vuPeakHold, ok);
        }
        else if (key == "marquee_speed")
        {
            s.marqueeSpeed = std::clamp(ParseInt<std::uint32_t>(val, s.marqueeSpeed, ok), 0u, 24u);
        }
        else if (key == "fps_cap")
        {
            const std::uint32_t f = ParseInt<std::uint32_t>(val, s.fpsCap, ok);
            s.fpsCap = (f <= 35u) ? 30u : (f >= 100u ? 120u : 60u);
        }
        else if (key == "auto_resume")
        {
            s.autoResume = ParseBool(val, s.autoResume, ok);
        }
        else if (key == "remember_position")
        {
            s.rememberPosition = ParseBool(val, s.rememberPosition, ok);
        }
        else if (key == "remember_playlist")
        {
            s.rememberPlaylist = ParseBool(val, s.rememberPlaylist, ok);
        }
        else if (key == "auto_load_demos")
        {
            s.autoLoadDemos = ParseBool(val, s.autoLoadDemos, ok);
        }
        else if (key == "seek_step_sec")
        {
            s.seekStepSec = std::clamp(ParseInt<std::uint32_t>(val, s.seekStepSec, ok), 1u, 60u);
        }
        else if (key == "midi_engine")
        {
            s.midiEngine = static_cast<std::uint8_t>(ParseInt<std::uint32_t>(val, s.midiEngine, ok) % kMidiEngineCount);
        }
        else if (key == "volume")
        {
            s.volume = std::clamp(ParseInt<std::uint32_t>(val, s.volume, ok), 0u, 100u);
        }
        else if (key == "balance")
        {
            s.balance = std::clamp(ParseInt<std::int32_t>(val, s.balance, ok), -100, 100);
        }
        else if (key == "muted")
        {
            s.muted = ParseBool(val, s.muted, ok);
        }
        else if (key == "shuffle")
        {
            s.shuffle = ParseBool(val, s.shuffle, ok);
        }
        else if (key == "repeat")
        {
            s.repeat = static_cast<std::uint8_t>(ParseInt<std::uint32_t>(val, s.repeat, ok) % 3u);
        }
        else if (key == "eq_enabled")
        {
            s.eqEnabled = ParseBool(val, s.eqEnabled, ok);
        }
        else if (key == "eq_preset")
        {
            s.eqPreset = ParseInt<std::size_t>(val, s.eqPreset, ok) % kEqPresetCount;
        }
        else if (key == "eq_preamp")
        {
            s.eqPreamp = std::clamp(static_cast<float>(ParseDouble(val, s.eqPreamp, ok)), -12.0f, 12.0f);
        }
        else if (key.starts_with("eq_band_"))
        {
            const std::size_t idx = ParseInt<std::size_t>(key.substr(8), kEqBandCount, ok);
            if (ok && idx < kEqBandCount)
            {
                s.eqBands[idx] = std::clamp(static_cast<float>(ParseDouble(val, s.eqBands[idx], ok)), -12.0f, 12.0f);
            }
            else
            {
                ok = false;
            }
        }
        else if (key == "last_track_idx")
        {
            s.lastTrackIdx = std::max(-1, ParseInt<std::int32_t>(val, s.lastTrackIdx, ok));
        }
        else if (key == "last_pos_sec")
        {
            s.lastPosSec = std::max(0.0, ParseDouble(val, s.lastPosSec, ok));
        }
        else if (key == "was_playing")
        {
            s.wasPlaying = ParseBool(val, s.wasPlaying, ok);
        }
        else if (key == "welcome_seen" || key == "nerd_font_notice_seen")
        {
            const bool parsed = ParseBool(val, s.welcomeSeen, ok);
            if (ok)
                s.welcomeSeen = s.welcomeSeen || parsed;
        }
        else if (key == "last_browser_dir")
        {
            s.lastBrowserDir = std::string(val);
        }
        else
        {
            // Preserve unknown keys for forward compatibility.
            bool updated = false;
            for (auto& [k, v] : s.unknownKeys)
            {
                if (k == key)
                {
                    v = std::string(val);
                    updated = true;
                    break;
                }
            }
            if (!updated)
                s.unknownKeys.emplace_back(std::string(key), std::string(val));
        }

        if (!ok)
            malformed = true;
    }

    if (visList < 2)
    {
        if (hasVisMode)
            visMode = FromFirstList(visMode);
        s.visFavoritesMask = FavoritesFromFirstList(s.visFavoritesMask);
    }
    if (visList < 3)
    {
        if (hasVisMode)
            visMode = FromSecondList(visMode);
        s.visFavoritesMask = FavoritesFromSecondList(s.visFavoritesMask);
    }
    s.visMode = static_cast<std::uint8_t>(visMode % kVisualizerCount);

    if (outHadMalformedLines)
        *outHadMalformedLines = malformed;
    return s;
}

std::string SerializeSettings(const Settings& s)
{
    std::string out;
    out.reserve(1024);
    out += "# X-Amp Persistent Configuration (tui-amp compatible)\n";
    out += "theme_idx=" + std::to_string(s.themeIdx % kThemeCount) + "\n";
    if (!s.skinName.empty())
        out += "skin_name=" + s.skinName + "\n";
    out += "skin_smooth=" + std::string(s.skinSmoothFilter ? "1" : "0") + "\n";
    out += "skin_scale_pct=" + std::to_string(s.skinScalePct) + "\n";
    out += "vis_list=" + std::to_string(kVisualizerList) + "\n";
    out += "vis_mode=" + std::to_string(s.visMode % kVisualizerCount) + "\n";
    if (s.visFavoritesMask != 0)
        out += "vis_favorites=" + std::to_string(s.visFavoritesMask) + "\n";
    if (s.visAutoCycleSec > 0)
        out += "vis_auto_cycle_sec=" + std::to_string(std::clamp(s.visAutoCycleSec, 0u, 600u)) + "\n";
    out += "show_eq=" + std::string(s.showEq ? "1" : "0") + "\n";
    out += "show_pl=" + std::string(s.showPl ? "1" : "0") + "\n";
    out += "show_remaining=" + std::string(s.showRemaining ? "1" : "0") + "\n";
    out += "vu_peak_hold=" + std::string(s.vuPeakHold ? "1" : "0") + "\n";
    out += "marquee_speed=" + std::to_string(std::clamp(s.marqueeSpeed, 0u, 24u)) + "\n";
    out += "fps_cap=" + std::to_string(s.fpsCap) + "\n";

    out += "auto_resume=" + std::string(s.autoResume ? "1" : "0") + "\n";
    out += "remember_position=" + std::string(s.rememberPosition ? "1" : "0") + "\n";
    out += "remember_playlist=" + std::string(s.rememberPlaylist ? "1" : "0") + "\n";
    out += "auto_load_demos=" + std::string(s.autoLoadDemos ? "1" : "0") + "\n";
    out += "seek_step_sec=" + std::to_string(std::clamp(s.seekStepSec, 1u, 60u)) + "\n";
    out += "midi_engine=" + std::to_string(s.midiEngine % kMidiEngineCount) + "\n";

    out += "volume=" + std::to_string(std::clamp(s.volume, 0u, 100u)) + "\n";
    out += "balance=" + std::to_string(std::clamp(s.balance, -100, 100)) + "\n";
    out += "muted=" + std::string(s.muted ? "1" : "0") + "\n";
    out += "shuffle=" + std::string(s.shuffle ? "1" : "0") + "\n";
    out += "repeat=" + std::to_string(s.repeat % 3u) + "\n";

    out += "eq_enabled=" + std::string(s.eqEnabled ? "1" : "0") + "\n";
    out += "eq_preset=" + std::to_string(s.eqPreset % kEqPresetCount) + "\n";
    out += "eq_preamp=" + FormatFixed2(std::clamp(s.eqPreamp, -12.0f, 12.0f)) + "\n";
    for (std::size_t i = 0; i < kEqBandCount; ++i)
    {
        out += "eq_band_" + std::to_string(i) + "=" +
               FormatFixed2(std::clamp(s.eqBands[i], -12.0f, 12.0f)) + "\n";
    }

    out += "last_track_idx=" + std::to_string(s.lastTrackIdx) + "\n";
    out += "last_pos_sec=" + FormatFixed2(std::max(0.0, s.lastPosSec)) + "\n";
    out += "was_playing=" + std::string(s.wasPlaying ? "1" : "0") + "\n";
    out += "welcome_seen=" + std::string(s.welcomeSeen ? "1" : "0") + "\n";
    if (!s.lastBrowserDir.empty())
        out += "last_browser_dir=" + s.lastBrowserDir + "\n";

    for (const auto& [k, v] : s.unknownKeys)
        out += k + "=" + v + "\n";

    return out;
}
}
