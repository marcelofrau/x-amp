#pragma once

#include <string_view>

namespace XAmp::Platform
{
class Logger
{
public:
    static void Initialize();
    static void Shutdown();
    static void Info(std::string_view component, std::string_view message);
    static void Flush();
};
}
