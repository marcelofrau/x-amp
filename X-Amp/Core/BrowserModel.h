#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Core
{
enum class BrowserEntryKind
{
    Parent,
    Drive,
    Dir,
    File,
};

struct BrowserEntry
{
    std::string name;
    std::string pathToken;
    BrowserEntryKind kind = BrowserEntryKind::File;
    std::string badge;
};

[[nodiscard]] bool IsWindowsDriveRoot(std::string_view path) noexcept;
[[nodiscard]] std::string ParentDirectoryPath(std::string_view path);
[[nodiscard]] std::string JoinWindowsPath(std::string_view base, std::string_view child);
[[nodiscard]] std::string TruncateMiddle(std::string_view text, std::size_t maxChars);
void SortBrowserEntries(std::vector<BrowserEntry>& entries);
}
