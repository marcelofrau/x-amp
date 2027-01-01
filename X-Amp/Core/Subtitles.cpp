#include "Subtitles.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>

namespace XAmp::Core
{
namespace
{
std::string LowerAscii(std::string_view s)
{
    std::string out(s);
    for (char& ch : out)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

std::string_view TrimSv(std::string_view sv) noexcept
{
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n'))
        sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n'))
        sv.remove_suffix(1);
    return sv;
}

bool IsValidUtf8(std::string_view s) noexcept
{
    std::size_t i = 0;
    while (i < s.size())
    {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80)
        {
            ++i;
        }
        else if ((c & 0xE0) == 0xC0)
        {
            if (i + 1 >= s.size() || (static_cast<unsigned char>(s[i + 1]) & 0xC0) != 0x80)
                return false;
            const unsigned cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            if (cp < 0x80)
                return false;
            i += 2;
        }
        else if ((c & 0xF0) == 0xE0)
        {
            if (i + 2 >= s.size() ||
                (static_cast<unsigned char>(s[i + 1]) & 0xC0) != 0x80 ||
                (static_cast<unsigned char>(s[i + 2]) & 0xC0) != 0x80)
                return false;
            i += 3;
        }
        else if ((c & 0xF8) == 0xF0)
        {
            if (i + 3 >= s.size() ||
                (static_cast<unsigned char>(s[i + 1]) & 0xC0) != 0x80 ||
                (static_cast<unsigned char>(s[i + 2]) & 0xC0) != 0x80 ||
                (static_cast<unsigned char>(s[i + 3]) & 0xC0) != 0x80)
                return false;
            i += 4;
        }
        else
        {
            return false;
        }
    }
    return true;
}

void AppendUtf8Codepoint(std::string& out, std::uint32_t cp)
{
    if (cp < 0x80)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp < 0x800)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp < 0x10000)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool ParseIntPrefix(std::string_view sv, int& outVal, std::size_t& consumed) noexcept
{
    if (sv.empty() || !std::isdigit(static_cast<unsigned char>(sv.front())))
        return false;
    int val = 0;
    std::size_t i = 0;
    while (i < sv.size() && std::isdigit(static_cast<unsigned char>(sv[i])))
    {
        val = val * 10 + (sv[i] - '0');
        ++i;
    }
    outVal = val;
    consumed = i;
    return true;
}

// Parses HH:MM:SS,mmm | HH:MM:SS.mmm | H:MM:SS.cc | MM:SS.mmm
bool ParseTimestamp(std::string_view sv, double& outSec) noexcept
{
    sv = TrimSv(sv);
    int parts[3] = { 0, 0, 0 };
    int count = 0;
    std::size_t pos = 0;

    while (count < 3 && pos < sv.size())
    {
        int val = 0;
        std::size_t n = 0;
        if (!ParseIntPrefix(sv.substr(pos), val, n))
            return false;
        parts[count++] = val;
        pos += n;
        if (pos < sv.size() && sv[pos] == ':')
        {
            ++pos;
            continue;
        }
        break;
    }

    if (count < 2)
        return false;

    double frac = 0.0;
    if (pos < sv.size() && (sv[pos] == ',' || sv[pos] == '.'))
    {
        ++pos;
        double scale = 0.1;
        while (pos < sv.size() && std::isdigit(static_cast<unsigned char>(sv[pos])))
        {
            frac += static_cast<double>(sv[pos] - '0') * scale;
            scale *= 0.1;
            ++pos;
        }
    }

    if (count == 3)
        outSec = static_cast<double>(parts[0]) * 3600.0 + static_cast<double>(parts[1]) * 60.0 + static_cast<double>(parts[2]) + frac;
    else
        outSec = static_cast<double>(parts[0]) * 60.0 + static_cast<double>(parts[1]) + frac;
    return true;
}

std::string_view NextLine(std::string_view content, std::size_t& pos) noexcept
{
    const std::size_t nl = content.find('\n', pos);
    std::string_view line = (nl == std::string_view::npos)
        ? content.substr(pos)
        : content.substr(pos, nl - pos);
    pos = (nl == std::string_view::npos) ? content.size() + 1 : nl + 1;
    if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
    return line;
}
}

bool IsSubtitleFile(std::string_view path) noexcept
{
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string_view::npos)
        return false;
    const std::string ext = LowerAscii(path.substr(dot + 1));
    return ext == "srt" || ext == "vtt" || ext == "ass" || ext == "ssa";
}

std::string DecodeSubtitleBytesToUtf8(std::string_view rawBytes)
{
    // Strip UTF-8 BOM if present
    if (rawBytes.size() >= 3 &&
        static_cast<unsigned char>(rawBytes[0]) == 0xEF &&
        static_cast<unsigned char>(rawBytes[1]) == 0xBB &&
        static_cast<unsigned char>(rawBytes[2]) == 0xBF)
    {
        rawBytes.remove_prefix(3);
    }

    if (IsValidUtf8(rawBytes))
        return std::string(rawBytes);

    // Fallback: decode Windows-1252 / ISO-8859-1 (very common in PT-BR .srt files)
    static constexpr std::uint16_t kCp1252High[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    };

    std::string out;
    out.reserve(rawBytes.size() + rawBytes.size() / 8);
    for (char ch : rawBytes)
    {
        const auto b = static_cast<unsigned char>(ch);
        if (b < 0x80)
            out.push_back(ch);
        else if (b < 0xA0)
            AppendUtf8Codepoint(out, kCp1252High[b - 0x80]);
        else
            AppendUtf8Codepoint(out, b);
    }
    return out;
}

std::string ExtractAssPayload(std::string_view assLine)
{
    assLine = TrimSv(assLine);
    // Standard .ass file line: "Dialogue: Layer,Start,End,Style,Name,MarginL,MarginR,MarginV,Effect,Text" (9 commas)
    // FFmpeg AVSubtitleRect::ass line: "ReadOrder,Layer,Style,Name,MarginL,MarginR,MarginV,Effect,Text" (8 commas)
    int neededCommas = 8;
    if (assLine.size() >= 9 && LowerAscii(assLine.substr(0, 9)) == "dialogue:")
    {
        assLine.remove_prefix(9);
        neededCommas = 9;
    }

    int commas = 0;
    for (std::size_t i = 0; i < assLine.size(); ++i)
    {
        if (assLine[i] == ',')
        {
            ++commas;
            if (commas == neededCommas)
                return std::string(assLine.substr(i + 1));
        }
    }
    return std::string(assLine);
}

std::string CleanSubtitleText(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());

    bool inBrace = false;
    bool inAngle = false;
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        const char c = raw[i];
        if (c == '{')
        {
            inBrace = true;
            continue;
        }
        if (inBrace)
        {
            if (c == '}')
                inBrace = false;
            continue;
        }
        if (c == '<')
        {
            // Only treat as HTML tag if a closing '>' exists within 40 chars
            const std::size_t closePos = raw.find('>', i + 1);
            if (closePos != std::string_view::npos && closePos - i <= 40)
            {
                inAngle = true;
                continue;
            }
        }
        if (inAngle)
        {
            if (c == '>')
                inAngle = false;
            continue;
        }
        if (c == '\\' && i + 1 < raw.size())
        {
            const char next = raw[i + 1];
            if (next == 'N' || next == 'n')
            {
                out.push_back('\n');
                ++i;
                continue;
            }
            if (next == 'h')
            {
                out.push_back(' ');
                ++i;
                continue;
            }
        }
        if (c == '\r')
            continue;
        out.push_back(c);
    }

    // Trim whitespace on each line and collapse empty leading/trailing lines
    std::string cleaned;
    std::size_t pos = 0;
    while (pos <= out.size())
    {
        const std::string_view line = TrimSv(NextLine(out, pos));
        if (!line.empty())
        {
            if (!cleaned.empty())
                cleaned.push_back('\n');
            cleaned.append(line);
        }
    }
    return cleaned;
}

std::vector<SubtitleCue> ParseSrtOrVtt(std::string_view content)
{
    std::vector<SubtitleCue> cues;
    std::size_t pos = 0;

    while (pos <= content.size())
    {
        const std::string_view line = TrimSv(NextLine(content, pos));
        const std::size_t arrow = line.find("-->");
        if (arrow == std::string_view::npos)
            continue;

        const std::string_view leftStr = TrimSv(line.substr(0, arrow));
        std::string_view rightStr = TrimSv(line.substr(arrow + 3));
        // Strip optional WebVTT cue settings after end timestamp (e.g. "align:center")
        const std::size_t sp = rightStr.find_first_of(" \t");
        if (sp != std::string_view::npos)
            rightStr = rightStr.substr(0, sp);

        double startSec = 0.0;
        double endSec = 0.0;
        if (!ParseTimestamp(leftStr, startSec) || !ParseTimestamp(rightStr, endSec))
            continue;
        if (endSec <= startSec)
            endSec = startSec + 2.5;

        std::string rawText;
        while (pos <= content.size())
        {
            const std::string_view textLine = NextLine(content, pos);
            if (TrimSv(textLine).empty())
                break;
            if (!rawText.empty())
                rawText.push_back('\n');
            rawText.append(textLine);
        }

        std::string text = CleanSubtitleText(rawText);
        if (!text.empty())
            cues.push_back({ startSec, endSec, std::move(text) });
    }

    std::stable_sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return cues;
}

std::vector<SubtitleCue> ParseAssOrSsa(std::string_view content)
{
    std::vector<SubtitleCue> cues;
    std::size_t pos = 0;
    int startCol = 1;
    int endCol = 2;
    int textCol = 9;
    bool inEvents = false;

    while (pos <= content.size())
    {
        const std::string_view line = TrimSv(NextLine(content, pos));
        if (line.empty() || line.front() == ';')
            continue;
        if (line.front() == '[')
        {
            inEvents = (LowerAscii(line) == "[events]");
            continue;
        }
        if (inEvents && line.size() >= 7 && LowerAscii(line.substr(0, 7)) == "format:")
        {
            std::string_view rest = line.substr(7);
            int idx = 0;
            while (!rest.empty())
            {
                const std::size_t comma = rest.find(',');
                const std::string_view col = TrimSv(comma == std::string_view::npos ? rest : rest.substr(0, comma));
                const std::string low = LowerAscii(col);
                if (low == "start") startCol = idx;
                else if (low == "end") endCol = idx;
                else if (low == "text") textCol = idx;
                if (comma == std::string_view::npos) break;
                rest.remove_prefix(comma + 1);
                ++idx;
            }
            continue;
        }
        if (line.size() >= 9 && LowerAscii(line.substr(0, 9)) == "dialogue:")
        {
            std::string_view rest = TrimSv(line.substr(9));
            std::string_view startStr;
            std::string_view endStr;
            std::string_view textStr;
            int col = 0;
            while (true)
            {
                if (col == textCol)
                {
                    textStr = rest;
                    break;
                }
                const std::size_t comma = rest.find(',');
                if (comma == std::string_view::npos)
                    break;
                const std::string_view part = TrimSv(rest.substr(0, comma));
                if (col == startCol) startStr = part;
                else if (col == endCol) endStr = part;
                rest.remove_prefix(comma + 1);
                ++col;
            }

            double startSec = 0.0;
            double endSec = 0.0;
            if (ParseTimestamp(startStr, startSec) && ParseTimestamp(endStr, endSec))
            {
                if (endSec <= startSec)
                    endSec = startSec + 2.5;
                std::string text = CleanSubtitleText(textStr);
                if (!text.empty())
                    cues.push_back({ startSec, endSec, std::move(text) });
            }
        }
    }

    std::stable_sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return cues;
}

std::vector<SubtitleCue> ParseSubtitleFile(std::string_view path, std::string_view rawBytes)
{
    const std::string utf8 = DecodeSubtitleBytesToUtf8(rawBytes);
    const std::size_t dot = path.find_last_of('.');
    const std::string ext = (dot == std::string_view::npos) ? std::string{} : LowerAscii(path.substr(dot + 1));

    if (ext == "ass" || ext == "ssa")
        return ParseAssOrSsa(utf8);
    if (ext == "srt" || ext == "vtt")
        return ParseSrtOrVtt(utf8);

    if (utf8.find("Dialogue:") != std::string::npos || utf8.find("[Events]") != std::string::npos)
        return ParseAssOrSsa(utf8);
    return ParseSrtOrVtt(utf8);
}

std::string ActiveSubtitleTextAt(const std::vector<SubtitleCue>& cues, double timeSec)
{
    if (cues.empty())
        return {};

    // Binary search for first cue with startSec > timeSec, then scan backwards over overlapping cues
    const auto upper = std::upper_bound(
        cues.begin(),
        cues.end(),
        timeSec,
        [](double t, const SubtitleCue& cue) { return t < cue.startSec; });

    std::vector<std::string_view> active;
    // Look back over a bounded window (subtitles rarely last > 60s, and overlap at most a few lines)
    auto it = upper;
    int scanned = 0;
    while (it != cues.begin() && scanned < 24)
    {
        --it;
        ++scanned;
        if (it->startSec <= timeSec && timeSec < it->endSec)
            active.push_back(it->text);
        else if (timeSec - it->startSec > 120.0)
            break;
    }

    if (active.empty())
        return {};
    std::reverse(active.begin(), active.end());

    std::string out;
    for (std::size_t i = 0; i < active.size(); ++i)
    {
        if (i > 0) out.push_back('\n');
        out.append(active[i]);
    }
    return out;
}
}
