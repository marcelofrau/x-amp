#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Core
{
enum class RepeatMode : std::uint8_t
{
    Off = 0,
    All = 1,
    One = 2,
};

[[nodiscard]] constexpr RepeatMode NextRepeatMode(RepeatMode mode) noexcept
{
    switch (mode)
    {
    case RepeatMode::Off: return RepeatMode::All;
    case RepeatMode::All: return RepeatMode::One;
    case RepeatMode::One: return RepeatMode::Off;
    }
    return RepeatMode::All;
}

[[nodiscard]] constexpr const char* RepeatModeLabel(RepeatMode mode) noexcept
{
    switch (mode)
    {
    case RepeatMode::Off: return "REP:OFF";
    case RepeatMode::All: return "REP:ALL";
    case RepeatMode::One: return "REP:1";
    }
    return "REP:ALL";
}

struct Track
{
    bool isDemo = false;
    std::size_t demoIdx = 0;
    std::string path;
    std::string displayName;
    std::string artist;
    std::string codec = "AUD";
    double durationSec = 0.0;
    std::uint32_t bitrateKbps = 0;
    std::uint32_t sampleRate = 48000;
    bool probed = false;
};

[[nodiscard]] bool PathIsInsideFolder(std::string_view trackPath, std::string_view folderPath) noexcept;

class Playlist
{
public:
    Playlist();

    void Clear();

    [[nodiscard]] bool HasExactPath(std::string_view path) const noexcept;
    [[nodiscard]] bool HasDemoIdx(std::size_t demoIdx) const noexcept;

    bool AddSingleDemo(std::size_t demoIdx);
    std::size_t LoadDemoTracks();
    bool AddFile(std::string_view path, std::string_view displayTitleOverride = {}, double durationHint = 0.0);

    bool RemoveAt(std::size_t index);
    void RemoveSelected();
    std::size_t RemoveIndices(const std::vector<std::size_t>& indices);
    std::size_t RemoveFolder(std::string_view folderPath);
    std::size_t RemoveSelectedFolder();
    void SortByName();

    [[nodiscard]] Track* CurrentTrack() noexcept;
    [[nodiscard]] const Track* CurrentTrack() const noexcept;
    [[nodiscard]] std::optional<std::size_t> NextIndex(bool autoAdvance);
    [[nodiscard]] std::optional<std::size_t> PrevIndex() const noexcept;
    [[nodiscard]] double TotalDuration() const noexcept;

    [[nodiscard]] std::vector<Track>& Tracks() noexcept { return m_tracks; }
    [[nodiscard]] const std::vector<Track>& Tracks() const noexcept { return m_tracks; }

    std::optional<std::size_t> currentIdx;
    std::size_t selectedIdx = 0;
    bool shuffle = false;
    RepeatMode repeat = RepeatMode::Off;

private:
    std::vector<Track> m_tracks;
    std::mt19937 m_rng;
};

[[nodiscard]] std::string SerializeM3u8(const Playlist& playlist);
std::size_t ParseM3u8(
    std::string_view content,
    Playlist& outPlaylist,
    const std::function<bool(std::string_view)>& fileExistsFn,
    std::size_t* outSkippedMissing = nullptr);
}
