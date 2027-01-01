#pragma once

#include "Core/BrowserModel.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Platform
{
struct ScanResult
{
    std::vector<std::string> files;
    std::size_t errorCount = 0;
};

class Win32FileSystem
{
public:
    [[nodiscard]] static std::wstring Utf8ToWide(std::string_view utf8);
    [[nodiscard]] static std::string WideToUtf8(std::wstring_view wide);

    [[nodiscard]] static bool FileExists(std::string_view utf8Path);
    [[nodiscard]] static bool DirectoryExists(std::string_view utf8Path);
    static bool EnsureDirectoryExistsFromApp(std::string_view utf8Path);
    [[nodiscard]] static bool HasSubdirectories(std::string_view utf8Path);

    [[nodiscard]] static std::vector<Core::BrowserEntry> ListDrives();
    [[nodiscard]] static std::vector<Core::BrowserEntry> ListDirectory(
        std::string_view utf8DirPath,
        bool includeUnavailableFormats = false,
        std::string* outError = nullptr);
    [[nodiscard]] static ScanResult ScanDirectoryForAudio(
        std::string_view utf8DirPath,
        bool recursive,
        std::size_t maxDepth = 4);

    // Lists all external subtitle files (.srt, .vtt, .ass, .ssa) in the same folder as utf8VideoFilePath,
    // prioritizing files whose name begins with the video's filename stem.
    [[nodiscard]] static std::vector<std::string> ListSubtitleFilesInFolder(std::string_view utf8VideoFilePath);

    // Lists all regular files in utf8DirPath whose filename ends with lowerExt (case-insensitive, e.g. ".wsz").
    [[nodiscard]] static std::vector<std::string> ListFilesWithExtension(
        std::string_view utf8DirPath,
        std::string_view lowerExt);

    [[nodiscard]] static std::optional<std::string> ReadFileBytesFromApp(
        std::string_view utf8Path,
        std::size_t maxBytes = 8u * 1024u * 1024u);

    [[nodiscard]] static std::optional<std::string> ReadTextFile(const std::filesystem::path& path);
    static bool WriteTextFileAtomic(const std::filesystem::path& path, std::string_view content, std::string* outError = nullptr);
};
}
