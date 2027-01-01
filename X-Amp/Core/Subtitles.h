#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Core
{
struct SubtitleCue
{
    double startSec = 0.0;
    double endSec = 0.0;
    std::string text;
};

[[nodiscard]] bool IsSubtitleFile(std::string_view path) noexcept;

// Converts valid UTF-8 (stripping BOM) or Windows-1252 / Latin-1 subtitle files to valid UTF-8.
[[nodiscard]] std::string DecodeSubtitleBytesToUtf8(std::string_view rawBytes);

// Extracts the text payload from an ASS/SSA Dialogue or FFmpeg AVSubtitleRect::ass line
// and strips {\...} override tags, HTML tags, and normalizes \N line breaks.
[[nodiscard]] std::string CleanSubtitleText(std::string_view raw);
[[nodiscard]] std::string ExtractAssPayload(std::string_view assLine);

[[nodiscard]] std::vector<SubtitleCue> ParseSrtOrVtt(std::string_view content);
[[nodiscard]] std::vector<SubtitleCue> ParseAssOrSsa(std::string_view content);
[[nodiscard]] std::vector<SubtitleCue> ParseSubtitleFile(std::string_view path, std::string_view rawBytes);

// Returns combined active subtitle text at timeSec (sorted cues expected), or empty string if none.
[[nodiscard]] std::string ActiveSubtitleTextAt(const std::vector<SubtitleCue>& cues, double timeSec);
}
