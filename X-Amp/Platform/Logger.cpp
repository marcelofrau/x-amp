#include "Logger.h"

#include <winrt/Windows.Storage.h>

#include <chrono>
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
std::mutex g_mutex;
std::ofstream g_output;
std::filesystem::path g_path;

std::string TimestampUtc()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &time);
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    std::ostringstream stream;
    stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.'
           << std::setw(3) << std::setfill('0') << milliseconds.count() << 'Z';
    return stream.str();
}
}

void Logger::Initialize()
{
    std::lock_guard lock(g_mutex);
    if (g_output.is_open())
        return;

    const auto localFolder = winrt::Windows::Storage::ApplicationData::Current().LocalFolder();
    const std::filesystem::path localPath(localFolder.Path().c_str());
    const std::filesystem::path logs = localPath / "logs";
    std::filesystem::create_directories(logs);
    g_path = logs / "xamp.log";
    g_output.open(g_path, std::ios::binary | std::ios::app);
}

void Logger::Shutdown()
{
    std::lock_guard lock(g_mutex);
    if (g_output.is_open())
        g_output.close();
}

void Logger::Info(std::string_view component, std::string_view message)
{
    std::lock_guard lock(g_mutex);
    if (!g_output.is_open())
        return;
    g_output << TimestampUtc() << " INFO " << component << ' ' << message << '\n';
    g_output.flush();
}

void Logger::Flush()
{
    std::lock_guard lock(g_mutex);
    if (g_output.is_open())
        g_output.flush();
}
}
