#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace XAmp::Core
{
inline constexpr std::size_t kPerfStatsMaxSamples = 120;

struct PerfStats
{
    double avg = 0.0;
    double minVal = 0.0;
    double p50 = 0.0;
    double p95 = 0.0;
    double maxVal = 0.0;
    std::size_t samples = 0;
};

inline PerfStats ComputePerfStats(const double* values, std::size_t count) noexcept
{
    PerfStats stats{};
    if (!values || count == 0)
        return stats;

    const std::size_t n = std::min(count, kPerfStatsMaxSamples);
    std::array<double, kPerfStatsMaxSamples> tmp{};
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        tmp[i] = values[i];
        sum += values[i];
    }
    std::sort(tmp.begin(), tmp.begin() + static_cast<std::ptrdiff_t>(n));

    stats.samples = n;
    stats.avg = sum / static_cast<double>(n);
    stats.minVal = tmp[0];
    stats.p50 = tmp[n / 2];
    stats.p95 = tmp[std::min(n - 1, (n * 95) / 100)];
    stats.maxVal = tmp[n - 1];
    return stats;
}

inline std::string JsonEscape(std::string_view input)
{
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input)
    {
        switch (c)
        {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c >= 0x20)
                out.push_back(static_cast<char>(c));
            break;
        }
    }
    return out;
}

inline int HexDigitValue(char c) noexcept
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

inline std::string UrlDecode(std::string_view input)
{
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i)
    {
        const char c = input[i];
        if (c == '+')
        {
            out.push_back(' ');
        }
        else if (c == '%' && i + 2 < input.size())
        {
            const int hi = HexDigitValue(input[i + 1]);
            const int lo = HexDigitValue(input[i + 2]);
            if (hi >= 0 && lo >= 0)
            {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            }
            else
            {
                out.push_back(c);
            }
        }
        else
        {
            out.push_back(c);
        }
    }
    return out;
}

inline void SplitHttpTarget(std::string_view target, std::string& outPath, std::string& outQuery)
{
    const std::size_t q = target.find('?');
    if (q != std::string_view::npos)
    {
        outPath.assign(target.substr(0, q));
        outQuery.assign(target.substr(q + 1));
    }
    else
    {
        outPath.assign(target);
        outQuery.clear();
    }
}

inline std::string QueryParam(std::string_view query, std::string_view key)
{
    if (key.empty())
        return {};

    std::size_t pos = 0;
    while (pos < query.size())
    {
        std::size_t amp = query.find('&', pos);
        if (amp == std::string_view::npos)
            amp = query.size();

        const std::string_view part = query.substr(pos, amp - pos);
        if (part.size() >= key.size() + 1 &&
            part.substr(0, key.size()) == key &&
            part[key.size()] == '=')
        {
            return std::string(part.substr(key.size() + 1));
        }
        pos = amp + 1;
    }
    return {};
}

inline std::string TailLines(std::string_view text, int maxLines)
{
    const int limit = std::clamp(maxLines, 1, 5000);
    int lines = 0;
    std::size_t pos = text.size();
    while (pos > 0)
    {
        --pos;
        if (text[pos] == '\n' && pos + 1 < text.size())
        {
            if (++lines >= limit)
            {
                ++pos;
                break;
            }
        }
    }
    return std::string(text.substr(pos));
}

inline bool IsProbeControlAuthorized(std::string_view method, std::string_view rawHeaders)
{
    if (method != "POST")
        return false;

    std::string lower(rawHeaders);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    std::size_t pos = 0;
    while (pos < lower.size())
    {
        std::size_t end = lower.find("\r\n", pos);
        if (end == std::string::npos)
            end = lower.size();

        const std::string_view line(lower.data() + pos, end - pos);
        constexpr std::string_view kPrefix = "x-xamp-control:";
        if (line.size() >= kPrefix.size() && line.substr(0, kPrefix.size()) == kPrefix)
        {
            std::string_view value = line.substr(kPrefix.size());
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
                value.remove_suffix(1);
            if (value == "1")
                return true;
        }
        if (end == lower.size())
            break;
        pos = end + 2;
    }
    return false;
}
}
