#include "Playlist.h"
#include "Formats.h"
#include "Synth/DemoSynth.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>

namespace XAmp::Core
{
namespace
{
bool EqualsIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept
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

std::string_view Trim(std::string_view sv) noexcept
{
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n'))
        sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n'))
        sv.remove_suffix(1);
    return sv;
}

std::string_view Basename(std::string_view path) noexcept
{
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

std::string_view Dirname(std::string_view path) noexcept
{
    const std::size_t slash = path.find_last_of("/\\");
    if (slash == std::string_view::npos)
        return {};
    return path.substr(0, slash);
}

std::string Stem(std::string_view filename)
{
    const std::size_t dot = filename.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return std::string(filename);
    return std::string(filename.substr(0, dot));
}
}

bool PathIsInsideFolder(std::string_view trackPath, std::string_view folderPath) noexcept
{
    while (!folderPath.empty() && (folderPath.back() == '\\' || folderPath.back() == '/'))
        folderPath.remove_suffix(1);
    if (folderPath.empty())
        return false;
    if (trackPath.size() < folderPath.size())
        return false;

    for (std::size_t i = 0; i < folderPath.size(); ++i)
    {
        char a = static_cast<char>(std::tolower(static_cast<unsigned char>(trackPath[i])));
        char b = static_cast<char>(std::tolower(static_cast<unsigned char>(folderPath[i])));
        if (a == '/') a = '\\';
        if (b == '/') b = '\\';
        if (a != b)
            return false;
    }
    if (trackPath.size() == folderPath.size())
        return true;
    const char next = trackPath[folderPath.size()];
    return next == '\\' || next == '/';
}

Playlist::Playlist()
    : m_rng(0x5EED4A19u)
{
}

void Playlist::Clear()
{
    m_tracks.clear();
    currentIdx.reset();
    selectedIdx = 0;
}

bool Playlist::HasExactPath(std::string_view path) const noexcept
{
    for (const Track& t : m_tracks)
    {
        if (!t.isDemo && EqualsIgnoreCaseAscii(t.path, path))
            return true;
    }
    return false;
}

bool Playlist::HasDemoIdx(std::size_t demoIdx) const noexcept
{
    for (const Track& t : m_tracks)
    {
        if (t.isDemo && t.demoIdx == demoIdx)
            return true;
    }
    return false;
}

bool Playlist::AddSingleDemo(std::size_t demoIdx)
{
    const auto demos = Synth::DemoSongs();
    if (demoIdx >= demos.size() || HasDemoIdx(demoIdx))
        return false;

    const auto& song = demos[demoIdx];
    Track t;
    t.isDemo = true;
    t.demoIdx = demoIdx;
    t.path = "demo://" + std::to_string(demoIdx);
    t.displayName = std::string(song.title);
    t.artist = std::string(song.artist);
    t.codec = std::string(song.formatTag);
    t.durationSec = song.durationSec;
    t.bitrateKbps = 1411;
    t.sampleRate = 48000;
    t.probed = true;
    m_tracks.push_back(std::move(t));
    return true;
}

std::size_t Playlist::LoadDemoTracks()
{
    const auto demos = Synth::DemoSongs();
    std::size_t added = 0;
    for (std::size_t i = 0; i < demos.size(); ++i)
    {
        if (AddSingleDemo(i))
            ++added;
    }
    return added;
}

bool Playlist::AddFile(std::string_view path, std::string_view displayTitleOverride, double durationHint)
{
    if (path.empty() || HasExactPath(path))
        return false;

    const std::string_view base = Basename(path);
    Track t;
    t.isDemo = false;
    t.path = std::string(path);
    t.displayName = displayTitleOverride.empty() ? Stem(base) : std::string(displayTitleOverride);
    t.codec = BadgeForFormat(base);
    t.durationSec = std::max(0.0, durationHint);
    t.bitrateKbps = 0;
    t.sampleRate = 48000;
    t.probed = false;
    m_tracks.push_back(std::move(t));
    return true;
}

bool Playlist::RemoveAt(std::size_t index)
{
    if (index >= m_tracks.size())
        return false;

    m_tracks.erase(m_tracks.begin() + static_cast<std::ptrdiff_t>(index));
    if (currentIdx)
    {
        if (*currentIdx == index)
            currentIdx.reset();
        else if (*currentIdx > index)
            *currentIdx -= 1;
    }
    if (m_tracks.empty())
        selectedIdx = 0;
    else if (selectedIdx >= m_tracks.size())
        selectedIdx = m_tracks.size() - 1;
    return true;
}

void Playlist::RemoveSelected()
{
    (void)RemoveAt(selectedIdx);
}

std::size_t Playlist::RemoveIndices(const std::vector<std::size_t>& indices)
{
    if (indices.empty() || m_tracks.empty())
        return 0;

    std::vector<std::size_t> sorted;
    sorted.reserve(indices.size());
    for (std::size_t idx : indices)
    {
        if (idx < m_tracks.size())
            sorted.push_back(idx);
    }
    std::sort(sorted.begin(), sorted.end(), std::greater<std::size_t>{});
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

    std::size_t removed = 0;
    for (std::size_t idx : sorted)
    {
        if (RemoveAt(idx))
            ++removed;
    }
    return removed;
}

void Playlist::SortByName()
{
    if (m_tracks.size() <= 1)
        return;

    const std::string curPath = (currentIdx && *currentIdx < m_tracks.size()) ? m_tracks[*currentIdx].path : std::string{};
    const std::string selPath = (selectedIdx < m_tracks.size()) ? m_tracks[selectedIdx].path : std::string{};

    std::stable_sort(m_tracks.begin(), m_tracks.end(), [](const Track& a, const Track& b) {
        const std::size_t n = std::min(a.displayName.size(), b.displayName.size());
        for (std::size_t i = 0; i < n; ++i)
        {
            const int ca = std::tolower(static_cast<unsigned char>(a.displayName[i]));
            const int cb = std::tolower(static_cast<unsigned char>(b.displayName[i]));
            if (ca != cb)
                return ca < cb;
        }
        return a.displayName.size() < b.displayName.size();
    });

    if (!curPath.empty())
    {
        currentIdx.reset();
        for (std::size_t i = 0; i < m_tracks.size(); ++i)
        {
            if (m_tracks[i].path == curPath)
            {
                currentIdx = i;
                break;
            }
        }
    }
    if (!selPath.empty())
    {
        for (std::size_t i = 0; i < m_tracks.size(); ++i)
        {
            if (m_tracks[i].path == selPath)
            {
                selectedIdx = i;
                break;
            }
        }
    }
}

std::size_t Playlist::RemoveFolder(std::string_view folderPath)
{
    std::size_t removed = 0;
    for (std::size_t i = m_tracks.size(); i-- > 0;)
    {
        if (!m_tracks[i].isDemo && PathIsInsideFolder(m_tracks[i].path, folderPath))
        {
            (void)RemoveAt(i);
            ++removed;
        }
    }
    return removed;
}

std::size_t Playlist::RemoveSelectedFolder()
{
    if (selectedIdx >= m_tracks.size())
        return 0;

    const Track& sel = m_tracks[selectedIdx];
    if (sel.isDemo)
    {
        const auto demos = Synth::DemoSongs();
        const auto targetStyle = demos[sel.demoIdx % demos.size()].style;
        std::size_t removed = 0;
        for (std::size_t i = m_tracks.size(); i-- > 0;)
        {
            if (m_tracks[i].isDemo && demos[m_tracks[i].demoIdx % demos.size()].style == targetStyle)
            {
                (void)RemoveAt(i);
                ++removed;
            }
        }
        return removed;
    }

    const std::string dir(Dirname(sel.path));
    if (dir.empty())
        return 0;
    return RemoveFolder(dir);
}

Track* Playlist::CurrentTrack() noexcept
{
    if (!currentIdx || *currentIdx >= m_tracks.size())
        return nullptr;
    return &m_tracks[*currentIdx];
}

const Track* Playlist::CurrentTrack() const noexcept
{
    if (!currentIdx || *currentIdx >= m_tracks.size())
        return nullptr;
    return &m_tracks[*currentIdx];
}

std::optional<std::size_t> Playlist::NextIndex(bool autoAdvance)
{
    const std::size_t len = m_tracks.size();
    if (len == 0)
        return std::nullopt;
    if (!currentIdx || *currentIdx >= len)
        return std::size_t{ 0 };

    const std::size_t cur = *currentIdx;
    if (autoAdvance && repeat == RepeatMode::One)
        return cur;

    if (shuffle && len > 1)
    {
        std::uniform_int_distribution<std::size_t> dist(0, len - 1);
        std::size_t pick = dist(m_rng);
        if (pick == cur)
            pick = (pick + 1) % len;
        return pick;
    }

    if (cur + 1 < len)
        return cur + 1;
    if (repeat == RepeatMode::All || !autoAdvance)
        return std::size_t{ 0 };
    return std::nullopt;
}

std::optional<std::size_t> Playlist::PrevIndex() const noexcept
{
    const std::size_t len = m_tracks.size();
    if (len == 0)
        return std::nullopt;
    if (!currentIdx || *currentIdx >= len)
        return std::size_t{ 0 };
    if (*currentIdx > 0)
        return *currentIdx - 1;
    return len - 1;
}

double Playlist::TotalDuration() const noexcept
{
    double total = 0.0;
    for (const Track& t : m_tracks)
        total += std::max(0.0, t.durationSec);
    return total;
}

std::string SerializeM3u8(const Playlist& playlist)
{
    std::string out = "#EXTM3U\n";
    for (const Track& tr : playlist.Tracks())
    {
        const long long secs = static_cast<long long>(std::llround(tr.durationSec));
        if (tr.isDemo)
        {
            out += "#EXTINF:" + std::to_string(secs) + "," + tr.artist + " - " + tr.displayName + "\n";
            out += "demo://" + std::to_string(tr.demoIdx) + "\n";
        }
        else
        {
            out += "#EXTINF:" + std::to_string(secs) + "," + tr.displayName + "\n";
            out += tr.path + "\n";
        }
    }
    return out;
}

std::size_t ParseM3u8(
    std::string_view content,
    Playlist& outPlaylist,
    const std::function<bool(std::string_view)>& fileExistsFn,
    std::size_t* outSkippedMissing)
{
    std::size_t loaded = 0;
    std::size_t skippedMissing = 0;
    double pendingDuration = 0.0;
    std::string pendingTitle;

    std::size_t pos = 0;
    while (pos <= content.size())
    {
        const std::size_t next = content.find('\n', pos);
        const std::string_view raw = next == std::string_view::npos
            ? content.substr(pos)
            : content.substr(pos, next - pos);
        pos = next == std::string_view::npos ? content.size() + 1 : next + 1;

        const std::string_view line = Trim(raw);
        if (line.empty())
            continue;

        if (line.starts_with("#EXTINF:"))
        {
            const std::string_view rest = line.substr(8);
            const std::size_t comma = rest.find(',');
            const std::string_view durStr = comma == std::string_view::npos ? rest : rest.substr(0, comma);
            long long parsedDur = 0;
            const auto [ptr, ec] = std::from_chars(durStr.data(), durStr.data() + durStr.size(), parsedDur);
            pendingDuration = (ec == std::errc{} && parsedDur > 0) ? static_cast<double>(parsedDur) : 0.0;
            pendingTitle = comma == std::string_view::npos ? std::string{} : std::string(Trim(rest.substr(comma + 1)));
            continue;
        }
        if (line.front() == '#')
            continue;

        if (line.starts_with("demo://"))
        {
            const std::string_view rest = line.substr(7);
            const std::size_t slash = rest.find_last_of('/');
            const std::string_view numStr = slash == std::string_view::npos ? rest : rest.substr(slash + 1);
            std::size_t demoIdx = 0;
            const auto [ptr, ec] = std::from_chars(numStr.data(), numStr.data() + numStr.size(), demoIdx);
            if (ec == std::errc{} && ptr == numStr.data() + numStr.size())
            {
                if (outPlaylist.AddSingleDemo(demoIdx))
                    ++loaded;
            }
        }
        else
        {
            const bool exists = !fileExistsFn || fileExistsFn(line);
            if (exists)
            {
                if (outPlaylist.AddFile(line, pendingTitle, pendingDuration))
                    ++loaded;
            }
            else
            {
                ++skippedMissing;
            }
        }

        pendingDuration = 0.0;
        pendingTitle.clear();
    }

    if (outSkippedMissing)
        *outSkippedMissing = skippedMissing;
    return loaded;
}
}
