#pragma once

#include "Core/ProbeHelpers.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

namespace XAmp::Core
{
struct DiagnosticMode
{
    std::atomic<bool> skipSwsScale{ false };
    std::atomic<bool> skipVideoUpload{ false };
    std::atomic<bool> vsyncEnabled{ true };
    std::atomic<int> maxVideoHeight{ 720 };   // 0 = native, 480, 720 (default), 1080
    std::atomic<int> skipLoopFilter{ -1 };    // -1 = auto (>1280 NONREF), 0 = default, 1 = nonref, 2 = all
    std::atomic<int> videoThreads{ 0 };       // 0 = auto, >0 explicit
};

struct RenderFrameSample
{
    double frameTotalMs = 0.0;
    double videoSwapMs = 0.0;
    double videoUploadMs = 0.0;
    double uiMs = 0.0;
    double renderWaitFenceMs = 0.0;
    double renderRecordExecMs = 0.0;
    double presentMs = 0.0;
    bool hadVideoUpload = false;
};

struct VideoStreamTelemetry
{
    std::string codec;
    std::string srcPixFmt;
    std::string colorSpace;
    std::string colorPrimaries;
    std::string colorTrc;
    std::string colorRange;
    bool hasDolbyVision = false;
    bool isHdrPq = false;
    std::string hwAccelActive = "none (sw)";
    std::string hwAccelAvailable;
    int srcWidth = 0;
    int srcHeight = 0;
    int outWidth = 0;
    int outHeight = 0;
    double streamFps = 0.0;
    int threadCount = 0;
    int threadType = 0;
};

class PerfMetrics
{
public:
    static constexpr std::size_t kWindowSize = kPerfStatsMaxSamples;

    static PerfMetrics& Global() noexcept;

    PerfMetrics();

    DiagnosticMode& Mode() noexcept { return m_mode; }
    const DiagnosticMode& Mode() const noexcept { return m_mode; }

    void Reset();

    // Hot-path recording (zero heap allocations)
    void RecordRenderFrame(const RenderFrameSample& sample);
    void RecordVideoUploadOnly(double uploadMs);
    void RecordDemuxRead(double readMs);
    void RecordVideoDecode(double decodeMs);
    void RecordSwsScale(double swsMs);
    void RecordAvSyncLag(double lagMs);
    void RecordWorkerTick(double workerMs, double audioDecodeMs);

    void SetVideoStreamInfo(const VideoStreamTelemetry& info);
    void ClearVideoStreamInfo();
    void SetHwAccelAvailable(std::string availableList);
    [[nodiscard]] VideoStreamTelemetry StreamInfoSnapshot() const;

    // Atomic counters
    std::atomic<std::uint64_t> videoPacketsRead{ 0 };
    std::atomic<std::uint64_t> videoFramesDecoded{ 0 };
    std::atomic<std::uint64_t> videoFramesDroppedQueueFull{ 0 };
    std::atomic<std::uint64_t> videoFramesDroppedOverdue{ 0 };
    std::atomic<std::uint64_t> videoFramesConverted{ 0 };
    std::atomic<std::uint64_t> videoFramesUploaded{ 0 };
    std::atomic<std::uint64_t> videoQueueStarved{ 0 };
    std::atomic<std::uint64_t> audioUnderruns{ 0 };
    std::atomic<std::uint64_t> audioDecodeCalls{ 0 };
    std::atomic<std::uint32_t> videoQueueDepth{ 0 };
    std::atomic<std::uint32_t> audioQueuedBuffers{ 0 };
    std::atomic<bool> skipFrameNonRefActive{ false };

    struct QuickRates
    {
        double uiFps = 0.0;
        double videoDecodeFps = 0.0;
        double videoConvertFps = 0.0;
        double videoUploadFps = 0.0;
        double avgFrameMs = 0.0;
        double avgDecodeMs = 0.0;
        double avgSwsMs = 0.0;
        double avgUploadMs = 0.0;
    };

    [[nodiscard]] QuickRates SnapshotRates() const;
    [[nodiscard]] std::string BuildPerfJson(bool resetAfter);

private:
    template <typename T>
    struct RingBuffer
    {
        std::array<T, kWindowSize> items{};
        std::size_t head = 0;
        std::size_t count = 0;

        void Push(const T& item) noexcept
        {
            items[head] = item;
            head = (head + 1) % kWindowSize;
            if (count < kWindowSize)
                ++count;
        }

        void Clear() noexcept
        {
            head = 0;
            count = 0;
        }
    };

    DiagnosticMode m_mode;

    mutable std::mutex m_mutex;
    std::chrono::steady_clock::time_point m_resetTime;
    RingBuffer<RenderFrameSample> m_renderRing;
    RingBuffer<double> m_videoUploadOnlyRing;
    RingBuffer<double> m_demuxReadRing;
    RingBuffer<double> m_videoDecodeRing;
    RingBuffer<double> m_swsScaleRing;
    RingBuffer<double> m_avSyncLagRing;
    RingBuffer<double> m_workerWorkRing;
    RingBuffer<double> m_audioDecodeRing;

    std::uint64_t m_totalRenderFrames = 0;
    std::uint64_t m_slowGt20Total = 0;
    std::uint64_t m_slowGt33Total = 0;

    VideoStreamTelemetry m_streamInfo{};
    std::string m_hwAccelAvailable;
};
}
