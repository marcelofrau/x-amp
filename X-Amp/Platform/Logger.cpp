#include "Logger.h"
#include "Core/LogRotation.h"

#include <Windows.h>
#include <winrt/Windows.Storage.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>

namespace XAmp::Platform
{
namespace
{
constexpr std::size_t kMaxRecentLines = 64;

std::mutex g_mutex;
std::ofstream g_output;
std::filesystem::path g_localFolder;
std::filesystem::path g_activePath;
std::filesystem::path g_backupPath;
std::uintmax_t g_bytesWritten = 0;
std::deque<std::string> g_recentLines;
bool g_initialized = false;

char LevelCode(LogLevel level) noexcept
{
    switch (level)
    {
    case LogLevel::Debug: return 'D';
    case LogLevel::Info:  return 'I';
    case LogLevel::Warn:  return 'W';
    case LogLevel::Error: return 'E';
    }
    return 'I';
}

std::string TimestampUtc()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &time);
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    std::ostringstream stream;
    stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.'
           << std::setw(3) << std::setfill('0') << milliseconds.count() << 'Z';
    return stream.str();
}

void OpenActiveFileLocked()
{
    if (g_output.is_open())
        g_output.close();

    Core::RotateLogIfNeeded(g_activePath, g_backupPath, Core::kDefaultMaxLogBytes);

    std::error_code ec;
    g_bytesWritten = std::filesystem::exists(g_activePath, ec) && !ec
        ? std::filesystem::file_size(g_activePath, ec)
        : 0;
    if (ec)
        g_bytesWritten = 0;

    g_output.open(g_activePath, std::ios::binary | std::ios::app);
}
}

void Logger::Initialize()
{
    std::lock_guard lock(g_mutex);
    if (g_initialized)
        return;

    const auto localFolder = winrt::Windows::Storage::ApplicationData::Current().LocalFolder();
    g_localFolder = std::filesystem::path(localFolder.Path().c_str());
    const std::filesystem::path logsDir = g_localFolder / "logs";
    std::filesystem::create_directories(logsDir);

    g_activePath = logsDir / "xamp.log";
    g_backupPath = logsDir / "xamp.1.log";
    OpenActiveFileLocked();
    g_initialized = true;
}

void Logger::Shutdown()
{
    std::lock_guard lock(g_mutex);
    if (g_output.is_open())
    {
        g_output.flush();
        g_output.close();
    }
    g_initialized = false;
}

void Logger::Log(LogLevel level, std::string_view component, std::string_view message)
{
    std::lock_guard lock(g_mutex);
    std::string line = TimestampUtc();
    line.push_back(' ');
    line.push_back(LevelCode(level));
    line.append(" [");
    line.append(component);
    line.append("] ");
    line.append(message);

    if (g_recentLines.size() >= kMaxRecentLines)
        g_recentLines.pop_front();
    g_recentLines.push_back(line);

#if defined(_DEBUG) || defined(XAMP_DEBUG_LOG)
    std::string debugLine = "X-Amp: " + line + "\n";
    OutputDebugStringA(debugLine.c_str());
#endif

    if (!g_output.is_open())
        return;

    if (g_bytesWritten + line.size() + 1 >= Core::kDefaultMaxLogBytes)
        OpenActiveFileLocked();

    if (g_output.is_open())
    {
        g_output.write(line.data(), static_cast<std::streamsize>(line.size()));
        g_output.put('\n');
        g_output.flush();
        g_bytesWritten += line.size() + 1;
    }
}

void Logger::Debug(std::string_view component, std::string_view message)
{
    Log(LogLevel::Debug, component, message);
}

void Logger::Info(std::string_view component, std::string_view message)
{
    Log(LogLevel::Info, component, message);
}

void Logger::Warn(std::string_view component, std::string_view message)
{
    Log(LogLevel::Warn, component, message);
}

void Logger::Error(std::string_view component, std::string_view message)
{
    Log(LogLevel::Error, component, message);
}

void Logger::Flush()
{
    std::lock_guard lock(g_mutex);
    if (g_output.is_open())
        g_output.flush();
}

std::filesystem::path Logger::LocalFolderPath()
{
    std::lock_guard lock(g_mutex);
    return g_localFolder;
}

std::filesystem::path Logger::LogFilePath()
{
    std::lock_guard lock(g_mutex);
    return g_activePath;
}

std::vector<std::string> Logger::RecentLines(std::size_t maxLines)
{
    std::lock_guard lock(g_mutex);
    const std::size_t count = std::min(maxLines, g_recentLines.size());
    std::vector<std::string> result;
    result.reserve(count);
    const std::size_t start = g_recentLines.size() - count;
    for (std::size_t i = start; i < g_recentLines.size(); ++i)
        result.push_back(g_recentLines[i]);
    return result;
}
}
