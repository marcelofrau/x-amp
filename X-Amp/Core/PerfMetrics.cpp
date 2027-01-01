#include "PerfMetrics.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace XAmp::Core
{
namespace
{
std::string FormatStatsJson(const PerfStats& s)
{
    char buf[192]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "{\"avg\":%.3f,\"min\":%.3f,\"p50\":%.3f,\"p95\":%.3f,\"max\":%.3f,\"samples\":%zu}",
        s.avg,
        s.minVal,
        s.p50,
        s.p95,
        s.maxVal,
        s.samples);
    return buf;
}

template <std::size_t N>
PerfStats StatsFromDoubleRing(const std::array<double, N>& items, std::size_t count) noexcept
{
    return ComputePerfStats(items.data(), count);
}
}

PerfMetrics& PerfMetrics::Global() noexcept
{
    static PerfMetrics instance;
    return instance;
}

PerfMetrics::PerfMetrics()
    : m_resetTime(std::chrono::steady_clock::now())
{
}

void PerfMetrics::Reset()
{
    std::lock_guard lock(m_mutex);
    m_resetTime = std::chrono::steady_clock::now();
    m_renderRing.Clear();
    m_videoUploadOnlyRing.Clear();
    m_demuxReadRing.Clear();
    m_videoDecodeRing.Clear();
    m_swsScaleRing.Clear();
    m_avSyncLagRing.Clear();
    m_workerWorkRing.Clear();
    m_audioDecodeRing.Clear();
    m_totalRenderFrames = 0;
    m_slowGt20Total = 0;
    m_slowGt33Total = 0;

    videoPacketsRead.store(0, std::memory_order_relaxed);
    videoFramesDecoded.store(0, std::memory_order_relaxed);
    videoFramesDroppedQueueFull.store(0, std::memory_order_relaxed);
    videoFramesDroppedOverdue.store(0, std::memory_order_relaxed);
    videoFramesConverted.store(0, std::memory_order_relaxed);
    videoFramesUploaded.store(0, std::memory_order_relaxed);
    videoQueueStarved.store(0, std::memory_order_relaxed);
    audioUnderruns.store(0, std::memory_order_relaxed);
    audioDecodeCalls.store(0, std::memory_order_relaxed);
}

void PerfMetrics::RecordRenderFrame(const RenderFrameSample& sample)
{
    std::lock_guard lock(m_mutex);
    m_renderRing.Push(sample);
    ++m_totalRenderFrames;
    if (sample.frameTotalMs > 20.0)
        ++m_slowGt20Total;
    if (sample.frameTotalMs > 33.33)
        ++m_slowGt33Total;
    if (sample.hadVideoUpload)
        m_videoUploadOnlyRing.Push(sample.videoUploadMs);
}

void PerfMetrics::RecordVideoUploadOnly(double uploadMs)
{
    std::lock_guard lock(m_mutex);
    m_videoUploadOnlyRing.Push(uploadMs);
}

void PerfMetrics::RecordDemuxRead(double readMs)
{
    std::lock_guard lock(m_mutex);
    m_demuxReadRing.Push(readMs);
}

void PerfMetrics::RecordVideoDecode(double decodeMs)
{
    std::lock_guard lock(m_mutex);
    m_videoDecodeRing.Push(decodeMs);
}

void PerfMetrics::RecordSwsScale(double swsMs)
{
    std::lock_guard lock(m_mutex);
    m_swsScaleRing.Push(swsMs);
}

void PerfMetrics::RecordAvSyncLag(double lagMs)
{
    std::lock_guard lock(m_mutex);
    m_avSyncLagRing.Push(lagMs);
}

void PerfMetrics::RecordWorkerTick(double workerMs, double audioDecodeMs)
{
    std::lock_guard lock(m_mutex);
    m_workerWorkRing.Push(workerMs);
    if (audioDecodeMs > 0.0)
        m_audioDecodeRing.Push(audioDecodeMs);
}

void PerfMetrics::SetVideoStreamInfo(const VideoStreamTelemetry& info)
{
    std::lock_guard lock(m_mutex);
    const std::string savedAvail = m_hwAccelAvailable;
    m_streamInfo = info;
    if (m_streamInfo.hwAccelAvailable.empty())
        m_streamInfo.hwAccelAvailable = savedAvail;
}

void PerfMetrics::ClearVideoStreamInfo()
{
    std::lock_guard lock(m_mutex);
    m_streamInfo = {};
    m_streamInfo.hwAccelAvailable = m_hwAccelAvailable;
}

void PerfMetrics::SetHwAccelAvailable(std::string availableList)
{
    std::lock_guard lock(m_mutex);
    m_hwAccelAvailable = std::move(availableList);
    m_streamInfo.hwAccelAvailable = m_hwAccelAvailable;
}

VideoStreamTelemetry PerfMetrics::StreamInfoSnapshot() const
{
    std::lock_guard lock(m_mutex);
    return m_streamInfo;
}

PerfMetrics::QuickRates PerfMetrics::SnapshotRates() const
{
    std::lock_guard lock(m_mutex);
    QuickRates r{};
    const double elapsedSec = std::max(
        0.001,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - m_resetTime).count());

    if (m_renderRing.count > 0)
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < m_renderRing.count; ++i)
            sum += m_renderRing.items[i].frameTotalMs;
        r.avgFrameMs = sum / static_cast<double>(m_renderRing.count);
        if (r.avgFrameMs > 0.001)
            r.uiFps = 1000.0 / r.avgFrameMs;
    }

    r.videoDecodeFps = static_cast<double>(videoFramesDecoded.load(std::memory_order_relaxed)) / elapsedSec;
    r.videoConvertFps = static_cast<double>(videoFramesConverted.load(std::memory_order_relaxed)) / elapsedSec;
    r.videoUploadFps = static_cast<double>(videoFramesUploaded.load(std::memory_order_relaxed)) / elapsedSec;
    r.avgDecodeMs = StatsFromDoubleRing(m_videoDecodeRing.items, m_videoDecodeRing.count).avg;
    r.avgSwsMs = StatsFromDoubleRing(m_swsScaleRing.items, m_swsScaleRing.count).avg;
    r.avgUploadMs = StatsFromDoubleRing(m_videoUploadOnlyRing.items, m_videoUploadOnlyRing.count).avg;
    return r;
}

std::string PerfMetrics::BuildPerfJson(bool resetAfter)
{
    std::string json;
    {
        std::lock_guard lock(m_mutex);

        const auto now = std::chrono::steady_clock::now();
        const double elapsedMs = std::max(1.0, std::chrono::duration<double, std::milli>(now - m_resetTime).count());
        const double elapsedSec = elapsedMs / 1000.0;

        const std::size_t n = m_renderRing.count;
        std::array<double, kWindowSize> frameTotal{};
        std::array<double, kWindowSize> videoSwap{};
        std::array<double, kWindowSize> videoUpload{};
        std::array<double, kWindowSize> uiMs{};
        std::array<double, kWindowSize> waitFence{};
        std::array<double, kWindowSize> recordExec{};
        std::array<double, kWindowSize> present{};

        std::uint32_t slowGt20Win = 0;
        std::uint32_t slowGt33Win = 0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto& s = m_renderRing.items[i];
            frameTotal[i] = s.frameTotalMs;
            videoSwap[i] = s.videoSwapMs;
            videoUpload[i] = s.videoUploadMs;
            uiMs[i] = s.uiMs;
            waitFence[i] = s.renderWaitFenceMs;
            recordExec[i] = s.renderRecordExecMs;
            present[i] = s.presentMs;
            if (s.frameTotalMs > 20.0) ++slowGt20Win;
            if (s.frameTotalMs > 33.33) ++slowGt33Win;
        }

        const PerfStats stFrameTotal = ComputePerfStats(frameTotal.data(), n);
        const PerfStats stVideoSwap = ComputePerfStats(videoSwap.data(), n);
        const PerfStats stVideoUpload = ComputePerfStats(videoUpload.data(), n);
        const PerfStats stVideoUploadOnly = StatsFromDoubleRing(m_videoUploadOnlyRing.items, m_videoUploadOnlyRing.count);
        const PerfStats stUi = ComputePerfStats(uiMs.data(), n);
        const PerfStats stWaitFence = ComputePerfStats(waitFence.data(), n);
        const PerfStats stRecordExec = ComputePerfStats(recordExec.data(), n);
        const PerfStats stPresent = ComputePerfStats(present.data(), n);

        const PerfStats stDemux = StatsFromDoubleRing(m_demuxReadRing.items, m_demuxReadRing.count);
        const PerfStats stDecode = StatsFromDoubleRing(m_videoDecodeRing.items, m_videoDecodeRing.count);
        const PerfStats stSws = StatsFromDoubleRing(m_swsScaleRing.items, m_swsScaleRing.count);
        const PerfStats stLag = StatsFromDoubleRing(m_avSyncLagRing.items, m_avSyncLagRing.count);
        const PerfStats stWorker = StatsFromDoubleRing(m_workerWorkRing.items, m_workerWorkRing.count);
        const PerfStats stAudioDec = StatsFromDoubleRing(m_audioDecodeRing.items, m_audioDecodeRing.count);

        const std::uint64_t pkts = videoPacketsRead.load(std::memory_order_relaxed);
        const std::uint64_t decoded = videoFramesDecoded.load(std::memory_order_relaxed);
        const std::uint64_t dropFull = videoFramesDroppedQueueFull.load(std::memory_order_relaxed);
        const std::uint64_t dropOverdue = videoFramesDroppedOverdue.load(std::memory_order_relaxed);
        const std::uint64_t converted = videoFramesConverted.load(std::memory_order_relaxed);
        const std::uint64_t uploaded = videoFramesUploaded.load(std::memory_order_relaxed);
        const std::uint64_t starved = videoQueueStarved.load(std::memory_order_relaxed);
        const std::uint64_t underruns = audioUnderruns.load(std::memory_order_relaxed);
        const std::uint64_t audioCalls = audioDecodeCalls.load(std::memory_order_relaxed);
        const std::uint32_t vqDepth = videoQueueDepth.load(std::memory_order_relaxed);
        const std::uint32_t aqBufs = audioQueuedBuffers.load(std::memory_order_relaxed);
        const bool skipNonRef = skipFrameNonRefActive.load(std::memory_order_relaxed);

        const double uiFps = stFrameTotal.avg > 0.001 ? (1000.0 / stFrameTotal.avg) : 0.0;
        const double decodeFps = static_cast<double>(decoded) / elapsedSec;
        const double convertFps = static_cast<double>(converted) / elapsedSec;
        const double uploadFps = static_cast<double>(uploaded) / elapsedSec;

        // Identify dominant bottleneck across video + render stages
        const char* dominant = "idle";
        double maxStage = 0.0;
        const std::pair<const char*, double> candidates[] = {
            { "video_decode", stDecode.avg },
            { "sws_scale", stSws.avg },
            { "video_upload", stVideoUploadOnly.avg },
            { "av_read_frame", stDemux.avg },
            { "ui_render", stUi.avg },
            { "render_wait_fence", stWaitFence.avg },
            { "render_record_exec", stRecordExec.avg },
            { "present_vsync", stPresent.avg },
            { "audio_decode", stAudioDec.avg },
        };
        for (const auto& [name, val] : candidates)
        {
            if (val > maxStage)
            {
                maxStage = val;
                dominant = name;
            }
        }

        char header[512]{};
        std::snprintf(
            header,
            sizeof(header),
            "{\"window_samples\":%zu,\"window_cap\":%zu,\"since_reset_ms\":%.1f,"
            "\"total_frames\":%llu,\"slow_gt20_window\":%u,\"slow_gt33_window\":%u,"
            "\"slow_gt20_total\":%llu,\"slow_gt33_total\":%llu,\"dominant_stage\":\"%s\","
            "\"rates\":{\"ui_fps\":%.2f,\"video_decode_fps\":%.2f,\"video_convert_fps\":%.2f,\"video_upload_fps\":%.2f},",
            n,
            kWindowSize,
            elapsedMs,
            static_cast<unsigned long long>(m_totalRenderFrames),
            slowGt20Win,
            slowGt33Win,
            static_cast<unsigned long long>(m_slowGt20Total),
            static_cast<unsigned long long>(m_slowGt33Total),
            dominant,
            uiFps,
            decodeFps,
            convertFps,
            uploadFps);

        std::ostringstream oss;
        oss << header;
        oss << "\"render\":{"
            << "\"frame_total_ms\":" << FormatStatsJson(stFrameTotal) << ','
            << "\"video_swap_ms\":" << FormatStatsJson(stVideoSwap) << ','
            << "\"video_upload_ms\":" << FormatStatsJson(stVideoUpload) << ','
            << "\"video_upload_only_ms\":" << FormatStatsJson(stVideoUploadOnly) << ','
            << "\"ui_ms\":" << FormatStatsJson(stUi) << ','
            << "\"wait_fence_ms\":" << FormatStatsJson(stWaitFence) << ','
            << "\"record_exec_ms\":" << FormatStatsJson(stRecordExec) << ','
            << "\"present_ms\":" << FormatStatsJson(stPresent)
            << "},";

        oss << "\"video\":{"
            << "\"av_read_frame_ms\":" << FormatStatsJson(stDemux) << ','
            << "\"decode_ms\":" << FormatStatsJson(stDecode) << ','
            << "\"sws_scale_ms\":" << FormatStatsJson(stSws) << ','
            << "\"av_sync_lag_ms\":" << FormatStatsJson(stLag) << ','
            << "\"worker_work_ms\":" << FormatStatsJson(stWorker) << ','
            << "\"audio_decode_ms\":" << FormatStatsJson(stAudioDec)
            << "},";

        char counters[512]{};
        std::snprintf(
            counters,
            sizeof(counters),
            "\"counters\":{\"video_packets_read\":%llu,\"video_frames_decoded\":%llu,"
            "\"video_frames_dropped_queue_full\":%llu,\"video_frames_dropped_overdue\":%llu,"
            "\"video_frames_converted\":%llu,\"video_frames_uploaded\":%llu,"
            "\"video_queue_starved\":%llu,\"video_queue_depth\":%u,"
            "\"audio_queued_buffers\":%u,\"audio_underruns\":%llu,\"audio_decode_calls\":%llu,"
            "\"skip_frame_nonref_active\":%s},",
            static_cast<unsigned long long>(pkts),
            static_cast<unsigned long long>(decoded),
            static_cast<unsigned long long>(dropFull),
            static_cast<unsigned long long>(dropOverdue),
            static_cast<unsigned long long>(converted),
            static_cast<unsigned long long>(uploaded),
            static_cast<unsigned long long>(starved),
            vqDepth,
            aqBufs,
            static_cast<unsigned long long>(underruns),
            static_cast<unsigned long long>(audioCalls),
            skipNonRef ? "true" : "false");
        oss << counters;

        char streamBuf[768]{};
        std::snprintf(
            streamBuf,
            sizeof(streamBuf),
            "\"stream\":{\"codec\":\"%s\",\"src_pix_fmt\":\"%s\","
            "\"color_space\":\"%s\",\"color_primaries\":\"%s\",\"color_trc\":\"%s\",\"color_range\":\"%s\","
            "\"has_dovi\":%s,\"is_hdr_pq\":%s,"
            "\"src_width\":%d,\"src_height\":%d,"
            "\"out_width\":%d,\"out_height\":%d,\"stream_fps\":%.3f,\"thread_count\":%d,\"thread_type\":%d,"
            "\"hwaccel_active\":\"%s\",\"hwaccel_available\":\"%s\"},",
            JsonEscape(m_streamInfo.codec).c_str(),
            JsonEscape(m_streamInfo.srcPixFmt).c_str(),
            JsonEscape(m_streamInfo.colorSpace).c_str(),
            JsonEscape(m_streamInfo.colorPrimaries).c_str(),
            JsonEscape(m_streamInfo.colorTrc).c_str(),
            JsonEscape(m_streamInfo.colorRange).c_str(),
            m_streamInfo.hasDolbyVision ? "true" : "false",
            m_streamInfo.isHdrPq ? "true" : "false",
            m_streamInfo.srcWidth,
            m_streamInfo.srcHeight,
            m_streamInfo.outWidth,
            m_streamInfo.outHeight,
            m_streamInfo.streamFps,
            m_streamInfo.threadCount,
            m_streamInfo.threadType,
            JsonEscape(m_streamInfo.hwAccelActive).c_str(),
            JsonEscape(m_streamInfo.hwAccelAvailable).c_str());
        oss << streamBuf;

        char modeBuf[256]{};
        std::snprintf(
            modeBuf,
            sizeof(modeBuf),
            "\"mode\":{\"skip_sws\":%s,\"skip_upload\":%s,\"vsync\":%s,"
            "\"max_video_height\":%d,\"skip_loop_filter\":%d,\"video_threads\":%d}}",
            m_mode.skipSwsScale.load(std::memory_order_relaxed) ? "true" : "false",
            m_mode.skipVideoUpload.load(std::memory_order_relaxed) ? "true" : "false",
            m_mode.vsyncEnabled.load(std::memory_order_relaxed) ? "true" : "false",
            m_mode.maxVideoHeight.load(std::memory_order_relaxed),
            m_mode.skipLoopFilter.load(std::memory_order_relaxed),
            m_mode.videoThreads.load(std::memory_order_relaxed));
        oss << modeBuf;

        json = oss.str();
    }

    if (resetAfter)
        Reset();

    return json;
}
}
