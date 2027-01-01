#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Platform
{
struct ProbeControlResult
{
    bool ok = true;
    int httpStatus = 200;
    std::string message;
};

struct ProbeServerConfig
{
    std::filesystem::path localFolder;
    std::filesystem::path logFilePath;
    std::uint16_t port = 8765;

    std::function<std::string()> getStatusJson;
    std::function<std::string(bool reset)> getPerfJson;
    std::function<std::string()> getPlaylistJson;
    std::function<std::string(std::string_view dirPath)> getFilesJson;
    std::function<bool(std::vector<std::uint8_t>& outBmp)> getVideoDumpBmp;
    std::function<ProbeControlResult(std::string_view route, std::string_view query)> onControl;
};

class ProbeServer
{
public:
    ProbeServer() = default;
    ~ProbeServer();

    ProbeServer(const ProbeServer&) = delete;
    ProbeServer& operator=(const ProbeServer&) = delete;

    void Start(ProbeServerConfig config);
    void Stop();

    [[nodiscard]] bool IsRunning() const noexcept;
    [[nodiscard]] std::uint16_t BoundPort() const noexcept;

private:
    struct Impl;
    Impl* m_impl = nullptr;
};
}
