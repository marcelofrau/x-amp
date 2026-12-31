#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Platform
{
enum class LogLevel
{
    Debug,
    Info,
    Warn,
    Error,
};

class Logger
{
public:
    static void Initialize();
    static void Shutdown();
    static void Log(LogLevel level, std::string_view component, std::string_view message);
    static void Debug(std::string_view component, std::string_view message);
    static void Info(std::string_view component, std::string_view message);
    static void Warn(std::string_view component, std::string_view message);
    static void Error(std::string_view component, std::string_view message);
    static void Flush();

    [[nodiscard]] static std::filesystem::path LocalFolderPath();
    [[nodiscard]] static std::filesystem::path LogFilePath();
    [[nodiscard]] static std::vector<std::string> RecentLines(std::size_t maxLines = 12);
};
}
