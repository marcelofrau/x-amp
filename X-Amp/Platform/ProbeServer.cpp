#include "ProbeServer.h"

#include "Core/PerfMetrics.h"
#include "Core/ProbeHelpers.h"
#include "Platform/Logger.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <share.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace XAmp::Platform
{
struct ProbeServer::Impl
{
    ProbeServerConfig config;
    std::atomic<bool> running{ false };
    std::atomic<std::uint16_t> boundPort{ 0 };
    std::thread thread;

    static void SendAll(SOCKET sock, const char* data, std::size_t len)
    {
        std::size_t sent = 0;
        while (sent < len)
        {
            const int chunk = static_cast<int>(std::min<std::size_t>(len - sent, 65536));
            const int n = send(sock, data + sent, chunk, 0);
            if (n <= 0)
                break;
            sent += static_cast<std::size_t>(n);
        }
    }

    static void SendResponse(
        SOCKET sock,
        int code,
        const char* status,
        const char* contentType,
        const void* body,
        std::size_t bodyLen,
        const std::string& extraHeaders = {})
    {
        char header[512]{};
        const int n = std::snprintf(
            header,
            sizeof(header),
            "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
            "Access-Control-Allow-Origin: *\r\nConnection: close\r\n%s\r\n",
            code,
            status,
            contentType,
            bodyLen,
            extraHeaders.c_str());
        if (n > 0)
            SendAll(sock, header, static_cast<std::size_t>(n));
        if (body && bodyLen > 0)
            SendAll(sock, static_cast<const char*>(body), bodyLen);
    }

    static void SendJson(SOCKET sock, int code, const char* status, const std::string& json)
    {
        SendResponse(sock, code, status, "application/json; charset=utf-8", json.data(), json.size());
    }

    void HandleLogs(SOCKET sock, const std::string& query) const
    {
        const std::string which = Core::QueryParam(query, "file");
        std::filesystem::path logPath = config.logFilePath;
        if (which == "backup" && !config.localFolder.empty())
            logPath = config.localFolder / "logs" / "xamp.1.log";

        Logger::Flush();
        FILE* f = _wfsopen(logPath.c_str(), L"rb", _SH_DENYNO);
        if (!f)
        {
            SendResponse(sock, 404, "Not Found", "text/plain; charset=utf-8", "log file not found\n", 19);
            return;
        }

        _fseeki64(f, 0, SEEK_END);
        const long long total = _ftelli64(f);
        const std::string sinceStr = Core::QueryParam(query, "since");
        const std::string tailStr = Core::QueryParam(query, "tail");

        std::string out;
        constexpr long long kMaxBytes = 512 * 1024;
        if (!sinceStr.empty())
        {
            long long since = std::strtoll(sinceStr.c_str(), nullptr, 10);
            if (since < 0)
                since = 0;
            if (since < total)
            {
                const long long toRead = std::min(total - since, kMaxBytes);
                _fseeki64(f, since, SEEK_SET);
                out.resize(static_cast<std::size_t>(toRead));
                const std::size_t got = std::fread(out.data(), 1, static_cast<std::size_t>(toRead), f);
                out.resize(got);
            }
        }
        else
        {
            const int tailLines = tailStr.empty() ? 200 : std::clamp(std::atoi(tailStr.c_str()), 1, 5000);
            const long long readFrom = std::max<long long>(0, total - kMaxBytes);
            const long long toRead = total - readFrom;
            _fseeki64(f, readFrom, SEEK_SET);
            std::string buf(static_cast<std::size_t>(toRead), '\0');
            const std::size_t got = std::fread(buf.data(), 1, static_cast<std::size_t>(toRead), f);
            buf.resize(got);
            out = Core::TailLines(buf, tailLines);
        }
        std::fclose(f);

        const std::string extra = "X-Log-Size: " + std::to_string(total) + "\r\n";
        SendResponse(sock, 200, "OK", "text/plain; charset=utf-8", out.data(), out.size(), extra);
    }

    void HandleConfig(SOCKET sock) const
    {
        if (config.localFolder.empty())
        {
            SendResponse(sock, 404, "Not Found", "text/plain; charset=utf-8", "local folder unavailable\n", 25);
            return;
        }
        const auto cfgPath = config.localFolder / "config.ini";
        FILE* f = _wfsopen(cfgPath.c_str(), L"rb", _SH_DENYNO);
        if (!f)
        {
            SendResponse(sock, 200, "OK", "text/plain; charset=utf-8", "", 0);
            return;
        }
        _fseeki64(f, 0, SEEK_END);
        const long long total = _ftelli64(f);
        std::string out;
        if (total > 0 && total <= 512 * 1024)
        {
            _fseeki64(f, 0, SEEK_SET);
            out.resize(static_cast<std::size_t>(total));
            const std::size_t got = std::fread(out.data(), 1, static_cast<std::size_t>(total), f);
            out.resize(got);
        }
        std::fclose(f);
        SendResponse(sock, 200, "OK", "text/plain; charset=utf-8", out.data(), out.size());
    }

    void HandleMode(SOCKET sock, const std::string& query) const
    {
        auto& mode = Core::PerfMetrics::Global().Mode();
        if (Core::QueryParam(query, "reset") == "1")
        {
            mode.skipSwsScale.store(false, std::memory_order_relaxed);
            mode.skipVideoUpload.store(false, std::memory_order_relaxed);
            mode.vsyncEnabled.store(true, std::memory_order_relaxed);
            mode.maxVideoHeight.store(720, std::memory_order_relaxed);
            mode.skipLoopFilter.store(-1, std::memory_order_relaxed);
            mode.videoThreads.store(0, std::memory_order_relaxed);
            Logger::Info("probe", "diagnostic mode reset to defaults");
        }

        const auto setBool = [&](const char* key, std::atomic<bool>& target) {
            const std::string v = Core::QueryParam(query, key);
            if (!v.empty())
                target.store(v == "1" || v == "true", std::memory_order_relaxed);
        };
        const auto setInt = [&](const char* key, std::atomic<int>& target, int lo, int hi) {
            const std::string v = Core::QueryParam(query, key);
            if (!v.empty())
                target.store(std::clamp(std::atoi(v.c_str()), lo, hi), std::memory_order_relaxed);
        };

        setBool("skip_sws", mode.skipSwsScale);
        setBool("skip_upload", mode.skipVideoUpload);
        setBool("vsync", mode.vsyncEnabled);
        setInt("max_height", mode.maxVideoHeight, 0, 2160);
        setInt("skip_loop_filter", mode.skipLoopFilter, -1, 2);
        setInt("threads", mode.videoThreads, 0, 32);

        if (config.getStatusJson)
            SendJson(sock, 200, "OK", config.getStatusJson());
        else
            SendJson(sock, 200, "OK", "{}");
    }

    void HandleClient(SOCKET sock) const
    {
        DWORD timeoutMs = 2500;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

        char req[4096]{};
        const int n = recv(sock, req, static_cast<int>(sizeof(req) - 1), 0);
        if (n <= 0)
            return;

        char method[16]{};
        char rawTarget[2048]{};
        if (sscanf_s(req, "%15s %2047s", method, static_cast<unsigned>(sizeof(method)),
                     rawTarget, static_cast<unsigned>(sizeof(rawTarget))) != 2)
        {
            SendJson(sock, 400, "Bad Request", "{\"error\":\"malformed request\"}");
            return;
        }

        std::string path;
        std::string query;
        Core::SplitHttpTarget(rawTarget, path, query);

        if (path == "/" || path == "/status")
        {
            const std::string body = config.getStatusJson ? config.getStatusJson() : "{}";
            SendJson(sock, 200, "OK", body);
        }
        else if (path == "/perf")
        {
            const bool reset = (Core::QueryParam(query, "reset") == "1");
            const std::string body = config.getPerfJson ? config.getPerfJson(reset) : "{}";
            SendJson(sock, 200, "OK", body);
        }
        else if (path == "/logs")
        {
            HandleLogs(sock, query);
        }
        else if (path == "/config")
        {
            HandleConfig(sock);
        }
        else if (path == "/playlist")
        {
            const std::string body = config.getPlaylistJson ? config.getPlaylistJson() : "[]";
            SendJson(sock, 200, "OK", body);
        }
        else if (path == "/files")
        {
            const std::string dir = Core::UrlDecode(Core::QueryParam(query, "path"));
            const std::string body = config.getFilesJson ? config.getFilesJson(dir) : "[]";
            SendJson(sock, 200, "OK", body);
        }
        else if (path == "/mode")
        {
            HandleMode(sock, query);
        }
        else if (path == "/dump")
        {
            std::vector<std::uint8_t> bmp;
            if (!config.getVideoDumpBmp || !config.getVideoDumpBmp(bmp) || bmp.empty())
            {
                SendJson(sock, 503, "Service Unavailable", "{\"error\":\"no decoded video frame available\"}");
                return;
            }
            SendResponse(sock, 200, "OK", "image/bmp", bmp.data(), bmp.size());
        }
        else if (path == "/play" || path == "/pause" || path == "/stop" ||
                 path == "/next" || path == "/prev" || path == "/seek" ||
                 path == "/fullscreen" || path == "/message" || path == "/key")
        {
            if (!Core::IsProbeControlAuthorized(method, std::string_view(req, static_cast<std::size_t>(n))))
            {
                SendJson(sock, 403, "Forbidden", "{\"error\":\"control routes require POST and X-XAmp-Control: 1\"}");
                return;
            }
            if (!config.onControl)
            {
                SendJson(sock, 503, "Service Unavailable", "{\"error\":\"control handler unavailable\"}");
                return;
            }
            const ProbeControlResult res = config.onControl(path, query);
            const char* statusText = (res.httpStatus == 200) ? "OK" : (res.httpStatus == 400 ? "Bad Request" : "Conflict");
            if (res.ok)
            {
                const std::string st = config.getStatusJson ? config.getStatusJson() : "{}";
                SendJson(sock, 200, "OK", "{\"ok\":true,\"message\":\"" + Core::JsonEscape(res.message) + "\",\"status\":" + st + "}");
            }
            else
            {
                SendJson(sock, res.httpStatus, statusText, "{\"ok\":false,\"error\":\"" + Core::JsonEscape(res.message) + "\"}");
            }
        }
        else
        {
            SendJson(
                sock,
                404,
                "Not Found",
                "{\"error\":\"unknown route\",\"routes\":[\"/status\",\"/perf\",\"/logs\",\"/config\","
                "\"/playlist\",\"/files\",\"/mode\",\"/dump\",\"/play\",\"/pause\",\"/stop\",\"/next\",\"/prev\","
                "\"/seek\",\"/fullscreen\",\"/message\"]}");
        }
    }

    void RunLoop()
    {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        {
            Logger::Warn("probe", "WSAStartup failed");
            running.store(false, std::memory_order_release);
            return;
        }

        SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock == INVALID_SOCKET)
        {
            Logger::Warn("probe", "socket() failed: " + std::to_string(WSAGetLastError()));
            WSACleanup();
            running.store(false, std::memory_order_release);
            return;
        }

        int exclusive = 1;
        setsockopt(listenSock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);

        std::uint16_t port = config.port;
        int bound = SOCKET_ERROR;
        for (int attempt = 0; attempt < 4 && bound == SOCKET_ERROR; ++attempt)
        {
            if (attempt > 0)
                ++port;
            addr.sin_port = htons(port);
            bound = bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        }

        if (bound == SOCKET_ERROR || listen(listenSock, 4) == SOCKET_ERROR)
        {
            Logger::Warn("probe", "bind/listen failed on port " + std::to_string(port) +
                                      " (wsa=" + std::to_string(WSAGetLastError()) + ")");
            closesocket(listenSock);
            WSACleanup();
            running.store(false, std::memory_order_release);
            return;
        }

        boundPort.store(port, std::memory_order_release);
        Logger::Info("probe", "Live HTTP probe listening on TCP port " + std::to_string(port));

        while (running.load(std::memory_order_acquire))
        {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(listenSock, &rfds);
            timeval tv{ 0, 200000 }; // 200 ms poll for clean shutdown
            const int ready = select(0, &rfds, nullptr, nullptr, &tv);
            if (ready <= 0)
                continue;

            SOCKET client = accept(listenSock, nullptr, nullptr);
            if (client == INVALID_SOCKET)
                continue;

            HandleClient(client);
            closesocket(client);
        }

        closesocket(listenSock);
        WSACleanup();
        boundPort.store(0, std::memory_order_release);
        Logger::Info("probe", "Live HTTP probe stopped");
    }
};

ProbeServer::~ProbeServer()
{
    Stop();
}

void ProbeServer::Start(ProbeServerConfig config)
{
    if (m_impl)
        return;

    m_impl = new Impl();
    m_impl->config = std::move(config);
    m_impl->running.store(true, std::memory_order_release);
    m_impl->thread = std::thread(&Impl::RunLoop, m_impl);
}

void ProbeServer::Stop()
{
    if (!m_impl)
        return;

    m_impl->running.store(false, std::memory_order_release);
    if (m_impl->thread.joinable())
        m_impl->thread.join();

    delete m_impl;
    m_impl = nullptr;
}

bool ProbeServer::IsRunning() const noexcept
{
    return m_impl && m_impl->running.load(std::memory_order_acquire);
}

std::uint16_t ProbeServer::BoundPort() const noexcept
{
    return m_impl ? m_impl->boundPort.load(std::memory_order_acquire) : 0;
}
}
