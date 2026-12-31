#include "BrowserModel.h"

#include <algorithm>
#include <cctype>

namespace XAmp::Core
{
namespace
{
bool LessIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept
{
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
        const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
        if (ca != cb)
            return ca < cb;
    }
    return a.size() < b.size();
}

int KindOrder(BrowserEntryKind kind) noexcept
{
    switch (kind)
    {
    case BrowserEntryKind::Parent: return 0;
    case BrowserEntryKind::Drive:  return 1;
    case BrowserEntryKind::Dir:    return 2;
    case BrowserEntryKind::File:   return 3;
    }
    return 4;
}
}

bool IsWindowsDriveRoot(std::string_view path) noexcept
{
    if (path.size() == 2 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':')
        return true;
    if (path.size() == 3 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':' &&
        (path[2] == '\\' || path[2] == '/'))
        return true;
    return false;
}

std::string ParentDirectoryPath(std::string_view path)
{
    while (path.size() > 3 && (path.back() == '\\' || path.back() == '/'))
        path.remove_suffix(1);
    if (IsWindowsDriveRoot(path) || path.empty())
        return {};

    const std::size_t slash = path.find_last_of("\\/");
    if (slash == std::string_view::npos)
        return {};
    if (slash == 2 && path[1] == ':')
        return std::string(path.substr(0, 3));
    return std::string(path.substr(0, slash));
}

std::string JoinWindowsPath(std::string_view base, std::string_view child)
{
    if (base.empty())
        return std::string(child);
    if (child.empty())
        return std::string(base);
    if (base.back() == '\\' || base.back() == '/')
        return std::string(base) + std::string(child);
    return std::string(base) + "\\" + std::string(child);
}

std::string TruncateMiddle(std::string_view text, std::size_t maxChars)
{
    if (text.size() <= maxChars || maxChars < 6)
        return std::string(text);
    const std::size_t head = (maxChars - 3) / 3;
    const std::size_t tail = maxChars - 3 - head;
    return std::string(text.substr(0, head)) + "..." + std::string(text.substr(text.size() - tail));
}

void SortBrowserEntries(std::vector<BrowserEntry>& entries)
{
    std::sort(entries.begin(), entries.end(), [](const BrowserEntry& a, const BrowserEntry& b) {
        const int ka = KindOrder(a.kind);
        const int kb = KindOrder(b.kind);
        if (ka != kb)
            return ka < kb;
        return LessIgnoreCaseAscii(a.name, b.name);
    });
}
}
