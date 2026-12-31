#pragma once

#include <cstdint>
#include <filesystem>
#include <system_error>

namespace XAmp::Core
{
inline constexpr std::uintmax_t kDefaultMaxLogBytes = 2u * 1024u * 1024u;

inline bool RotateLogIfNeeded(
    const std::filesystem::path& activeLogPath,
    const std::filesystem::path& backupLogPath,
    std::uintmax_t maxBytes = kDefaultMaxLogBytes)
{
    std::error_code ec;
    if (!std::filesystem::exists(activeLogPath, ec) || ec)
        return false;

    const std::uintmax_t currentSize = std::filesystem::file_size(activeLogPath, ec);
    if (ec || currentSize < maxBytes)
        return false;

    std::filesystem::remove(backupLogPath, ec);
    ec.clear();
    std::filesystem::rename(activeLogPath, backupLogPath, ec);
    return !ec;
}
}
