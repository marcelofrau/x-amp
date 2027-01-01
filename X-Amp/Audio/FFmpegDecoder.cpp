#include "FFmpegDecoder.h"
#include "Core/Formats.h"
#include "Platform/Logger.h"
#include "Platform/Win32FileSystem.h"

#include <Windows.h>
#include <fileapifromapp.h>

#pragma warning(push)
#pragma warning(disable : 4244)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libavutil/version.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>

namespace XAmp::Audio
{
struct FFmpegDecoder::AppFileHandle
{
    HANDLE handle = INVALID_HANDLE_VALUE;
    std::int64_t size = -1;

    ~AppFileHandle()
    {
        if (handle != INVALID_HANDLE_VALUE)
        {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
    }
};

namespace
{
constexpr int kAvioBufferSize = 65536;

std::string AvErrorString(int errnum)
{
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(errnum, buf, sizeof(buf));
    return buf;
}

int AvioReadPacket(void* opaque, std::uint8_t* buf, int bufSize)
{
    auto* f = static_cast<FFmpegDecoder::AppFileHandle*>(opaque);
    if (!f || f->handle == INVALID_HANDLE_VALUE)
        return AVERROR(EBADF);

    DWORD bytesRead = 0;
    if (!ReadFile(f->handle, buf, static_cast<DWORD>(bufSize), &bytesRead, nullptr))
        return AVERROR(EIO);
    if (bytesRead == 0)
        return AVERROR_EOF;
    return static_cast<int>(bytesRead);
}

std::int64_t AvioSeek(void* opaque, std::int64_t offset, int whence)
{
    auto* f = static_cast<FFmpegDecoder::AppFileHandle*>(opaque);
    if (!f || f->handle == INVALID_HANDLE_VALUE)
        return AVERROR(EBADF);

    if (whence == AVSEEK_SIZE)
        return f->size;

    DWORD moveMethod = FILE_BEGIN;
    switch (whence & ~AVSEEK_FORCE)
    {
    case SEEK_SET: moveMethod = FILE_BEGIN; break;
    case SEEK_CUR: moveMethod = FILE_CURRENT; break;
    case SEEK_END: moveMethod = FILE_END; break;
    default: return AVERROR(EINVAL);
    }

    LARGE_INTEGER dist{};
    dist.QuadPart = offset;
    LARGE_INTEGER newPos{};
    if (!SetFilePointerEx(f->handle, dist, &newPos, moveMethod))
        return AVERROR(EIO);
    return newPos.QuadPart;
}

FFmpegDecoder::AppFileHandle* OpenAppFile(std::string_view utf8Path)
{
    std::wstring wide = Platform::Win32FileSystem::Utf8ToWide(utf8Path);
    if (wide.empty())
        return nullptr;
    if (wide.size() >= 240 && !wide.starts_with(L"\\\\?\\"))
        wide = L"\\\\?\\" + wide;

    CREATEFILE2_EXTENDED_PARAMETERS params{};
    params.dwSize = sizeof(params);
    params.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
    params.dwFileFlags = FILE_FLAG_SEQUENTIAL_SCAN;

    HANDLE h = CreateFile2FromAppW(
        wide.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        OPEN_EXISTING,
        &params);
    if (h == INVALID_HANDLE_VALUE)
        return nullptr;

    auto* out = new FFmpegDecoder::AppFileHandle();
    out->handle = h;
    LARGE_INTEGER sz{};
    if (GetFileSizeEx(h, &sz))
        out->size = sz.QuadPart;
    return out;
}

std::string UpperBadge(const char* name)
{
    if (!name || !*name)
        return "AUD";
    std::string out(name);
    if (out.size() > 6)
        out.resize(6);
    for (char& c : out)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

void ComputeScaledVideoSize(int srcW, int srcH, int maxW, int maxH, int& outW, int& outH)
{
    if (srcW <= 0 || srcH <= 0)
    {
        outW = 0;
        outH = 0;
        return;
    }

    double scale = 1.0;
    if (srcW > maxW)
        scale = std::min(scale, static_cast<double>(maxW) / static_cast<double>(srcW));
    if (srcH > maxH)
        scale = std::min(scale, static_cast<double>(maxH) / static_cast<double>(srcH));

    outW = std::max(2, static_cast<int>(std::lround(srcW * scale)) & ~1);
    outH = std::max(2, static_cast<int>(std::lround(srcH * scale)) & ~1);
}

void FillMetadataFromContext(
    AVFormatContext* fmtCtx,
    AVStream* audioStream,
    const AVCodec* audioCodec,
    AVStream* videoStream,
    const AVCodec* videoCodec,
    std::string_view path,
    TrackMetadata& meta)
{
    meta.valid = true;
    meta.hasAudio = (audioStream != nullptr);
    meta.hasVideo = (videoStream != nullptr);

    meta.codec = Core::BadgeForFormat(path);
    if (meta.codec == "AUD")
    {
        if (videoCodec && videoCodec->name)
            meta.codec = UpperBadge(videoCodec->name);
        else if (audioCodec && audioCodec->name)
            meta.codec = UpperBadge(audioCodec->name);
    }

    if (fmtCtx->duration > 0 && fmtCtx->duration != AV_NOPTS_VALUE)
        meta.durationSec = static_cast<double>(fmtCtx->duration) / static_cast<double>(AV_TIME_BASE);
    else if (audioStream && audioStream->duration > 0 && audioStream->duration != AV_NOPTS_VALUE)
        meta.durationSec = static_cast<double>(audioStream->duration) * av_q2d(audioStream->time_base);
    else if (videoStream && videoStream->duration > 0 && videoStream->duration != AV_NOPTS_VALUE)
        meta.durationSec = static_cast<double>(videoStream->duration) * av_q2d(videoStream->time_base);

    if (audioStream && audioStream->codecpar)
    {
        if (audioStream->codecpar->sample_rate > 0)
            meta.sampleRate = static_cast<std::uint32_t>(audioStream->codecpar->sample_rate);
        if (audioStream->codecpar->ch_layout.nb_channels > 0)
            meta.channels = static_cast<std::uint32_t>(audioStream->codecpar->ch_layout.nb_channels);
        if (audioStream->codecpar->bit_rate > 0)
            meta.bitrateKbps = static_cast<std::uint32_t>(audioStream->codecpar->bit_rate / 1000);
    }

    if (videoStream && videoStream->codecpar)
    {
        if (videoStream->codecpar->width > 0)
            meta.videoWidth = static_cast<std::uint32_t>(videoStream->codecpar->width);
        if (videoStream->codecpar->height > 0)
            meta.videoHeight = static_cast<std::uint32_t>(videoStream->codecpar->height);
        if (videoCodec && videoCodec->name)
            meta.videoCodec = UpperBadge(videoCodec->name);
    }

    if (meta.bitrateKbps == 0 && fmtCtx->bit_rate > 0)
        meta.bitrateKbps = static_cast<std::uint32_t>(fmtCtx->bit_rate / 1000);

    const auto readTag = [&](const char* key) -> std::string {
        if (AVDictionaryEntry* e = av_dict_get(fmtCtx->metadata, key, nullptr, 0))
            if (e->value && *e->value) return e->value;
        if (audioStream && audioStream->metadata)
        {
            if (AVDictionaryEntry* e = av_dict_get(audioStream->metadata, key, nullptr, 0))
                if (e->value && *e->value) return e->value;
        }
        if (videoStream && videoStream->metadata)
        {
            if (AVDictionaryEntry* e = av_dict_get(videoStream->metadata, key, nullptr, 0))
                if (e->value && *e->value) return e->value;
        }
        return {};
    };
    meta.title = readTag("title");
    meta.artist = readTag("artist");
}
}

FFmpegDecoder::~FFmpegDecoder()
{
    Close();
}

void FFmpegDecoder::LogVersionOnce()
{
    static std::atomic<bool> logged{ false };
    if (!logged.exchange(true))
    {
        Platform::Logger::Info(
            "ffmpeg",
            std::string("loaded FFmpeg ") + av_version_info() +
            " (avformat=" + std::to_string(avformat_version()) +
            " avcodec=" + std::to_string(avcodec_version()) +
            " swresample=" + std::to_string(swresample_version()) +
            " swscale=" + std::to_string(swscale_version()) + ")");
    }
}

TrackMetadata FFmpegDecoder::ProbeMetadata(std::string_view utf8Path)
{
    LogVersionOnce();
    TrackMetadata meta{};

    FFmpegDecoder probe;
    std::string err;
    if (!probe.Open(utf8Path, &err, false))
    {
        meta.valid = false;
        meta.errorMessage = err;
        return meta;
    }
    meta = probe.Metadata();
    probe.Close();
    return meta;
}

bool FFmpegDecoder::Open(std::string_view utf8Path, std::string* outError, bool openVideoDecoder)
{
    LogVersionOnce();
    Close();

    m_fileHandle = OpenAppFile(utf8Path);
    if (!m_fileHandle)
    {
        const std::string err = "Could not open file: " + std::string(utf8Path);
        if (outError) *outError = err;
        return false;
    }

    auto* avioBuf = static_cast<std::uint8_t*>(av_malloc(kAvioBufferSize));
    if (!avioBuf)
    {
        Close();
        if (outError) *outError = "Out of memory allocating AVIO buffer";
        return false;
    }

    m_avioCtx = avio_alloc_context(
        avioBuf,
        kAvioBufferSize,
        0,
        m_fileHandle,
        &AvioReadPacket,
        nullptr,
        &AvioSeek);
    if (!m_avioCtx)
    {
        av_free(avioBuf);
        Close();
        if (outError) *outError = "avio_alloc_context failed";
        return false;
    }

    m_fmtCtx = avformat_alloc_context();
    if (!m_fmtCtx)
    {
        Close();
        if (outError) *outError = "avformat_alloc_context failed";
        return false;
    }
    m_fmtCtx->pb = m_avioCtx;
    m_fmtCtx->flags |= AVFMT_FLAG_CUSTOM_IO;

    const std::string pathCopy(utf8Path);
    int ret = avformat_open_input(&m_fmtCtx, pathCopy.c_str(), nullptr, nullptr);
    if (ret < 0)
    {
        const std::string err = "FFmpeg open failed: " + AvErrorString(ret);
        Close();
        if (outError) *outError = err;
        return false;
    }

    ret = avformat_find_stream_info(m_fmtCtx, nullptr);
    if (ret < 0)
    {
        const std::string err = "FFmpeg stream info failed: " + AvErrorString(ret);
        Close();
        if (outError) *outError = err;
        return false;
    }

    const AVCodec* audioDecoder = nullptr;
    m_audioStreamIndex = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, &audioDecoder, 0);
    if (m_audioStreamIndex < 0 || !audioDecoder)
    {
        m_audioStreamIndex = -1;
        audioDecoder = nullptr;
    }

    // Locate best real video stream (skip embedded cover art on MP3/FLAC)
    const AVCodec* videoDecoder = nullptr;
    m_videoStreamIndex = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, &videoDecoder, 0);
    if (m_videoStreamIndex >= 0 && videoDecoder)
    {
        AVStream* vs = m_fmtCtx->streams[m_videoStreamIndex];
        if ((vs->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0)
        {
            m_videoStreamIndex = -1;
            videoDecoder = nullptr;
        }
    }
    else
    {
        m_videoStreamIndex = -1;
        videoDecoder = nullptr;
    }

    if (m_audioStreamIndex < 0 && m_videoStreamIndex < 0)
    {
        const std::string err = "No supported audio or video stream found";
        Close();
        if (outError) *outError = err;
        return false;
    }

    AVStream* audioStream = m_audioStreamIndex >= 0 ? m_fmtCtx->streams[m_audioStreamIndex] : nullptr;
    AVStream* videoStream = m_videoStreamIndex >= 0 ? m_fmtCtx->streams[m_videoStreamIndex] : nullptr;

    if (audioStream && audioDecoder)
    {
        m_audioCodecCtx = avcodec_alloc_context3(audioDecoder);
        if (!m_audioCodecCtx)
        {
            Close();
            if (outError) *outError = "avcodec_alloc_context3 (audio) failed";
            return false;
        }

        ret = avcodec_parameters_to_context(m_audioCodecCtx, audioStream->codecpar);
        if (ret < 0)
        {
            const std::string err = "Audio codec params failed: " + AvErrorString(ret);
            Close();
            if (outError) *outError = err;
            return false;
        }

        ret = avcodec_open2(m_audioCodecCtx, audioDecoder, nullptr);
        if (ret < 0)
        {
            const std::string err = "Audio codec open failed: " + AvErrorString(ret);
            Close();
            if (outError) *outError = err;
            return false;
        }

        AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
        AVChannelLayout inLayout{};
        if (m_audioCodecCtx->ch_layout.nb_channels > 0)
            av_channel_layout_copy(&inLayout, &m_audioCodecCtx->ch_layout);
        else
            av_channel_layout_default(&inLayout, 2);

        ret = swr_alloc_set_opts2(
            &m_swrCtx,
            &outLayout,
            AV_SAMPLE_FMT_FLTP,
            kTargetSampleRate,
            &inLayout,
            m_audioCodecCtx->sample_fmt,
            m_audioCodecCtx->sample_rate > 0 ? m_audioCodecCtx->sample_rate : kTargetSampleRate,
            0,
            nullptr);
        av_channel_layout_uninit(&inLayout);
        if (ret < 0 || !m_swrCtx || swr_init(m_swrCtx) < 0)
        {
            const std::string err = "SwrContext init failed";
            Close();
            if (outError) *outError = err;
            return false;
        }
    }

    if (videoStream && videoDecoder && openVideoDecoder)
    {
        m_videoCodecCtx = avcodec_alloc_context3(videoDecoder);
        if (m_videoCodecCtx)
        {
            // Fast multi-threaded software decode tuned for Xbox Zen 2 & desktop CPUs
            m_videoCodecCtx->thread_count = 0;
            m_videoCodecCtx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            m_videoCodecCtx->flags2 |= AV_CODEC_FLAG2_FAST;
            if (videoStream->codecpar && videoStream->codecpar->width > 1280)
                m_videoCodecCtx->skip_loop_filter = AVDISCARD_NONREF;

            if (avcodec_parameters_to_context(m_videoCodecCtx, videoStream->codecpar) < 0 ||
                avcodec_open2(m_videoCodecCtx, videoDecoder, nullptr) < 0)
            {
                Platform::Logger::Warn("ffmpeg", "video codec open failed; continuing audio-only if available");
                avcodec_free_context(&m_videoCodecCtx);
                m_videoStreamIndex = -1;
                videoStream = nullptr;
                videoDecoder = nullptr;
            }
        }
        else
        {
            m_videoStreamIndex = -1;
            videoStream = nullptr;
            videoDecoder = nullptr;
        }
    }

    if (!m_audioCodecCtx && !m_videoCodecCtx && openVideoDecoder)
    {
        const std::string err = "Failed to open audio or video decoder";
        Close();
        if (outError) *outError = err;
        return false;
    }

    m_packet = av_packet_alloc();
    m_audioFrame = av_frame_alloc();
    m_videoFrame = av_frame_alloc();
    if (!m_packet || !m_audioFrame || !m_videoFrame)
    {
        Close();
        if (outError) *outError = "Failed to allocate AVPacket/AVFrame";
        return false;
    }

    m_meta = {};
    FillMetadataFromContext(m_fmtCtx, audioStream, audioDecoder, videoStream, videoDecoder, utf8Path, m_meta);
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    ClearVideoQueue();
    m_lastVideoPtsSec = 0.0;
    m_firstVideoEmitted = false;
    m_demuxEof = false;
    m_audioEof = (m_audioCodecCtx == nullptr);
    m_videoEof = (m_videoCodecCtx == nullptr);
    return true;
}

void FFmpegDecoder::ClearVideoQueue()
{
    for (auto& item : m_videoQueue)
    {
        if (item.frame)
            av_frame_free(&item.frame);
    }
    m_videoQueue.clear();
}

void FFmpegDecoder::Close()
{
    ClearVideoQueue();
    if (m_videoFrame) av_frame_free(&m_videoFrame);
    if (m_audioFrame) av_frame_free(&m_audioFrame);
    if (m_packet) av_packet_free(&m_packet);
    if (m_swsCtx)
    {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }
    if (m_swrCtx) swr_free(&m_swrCtx);
    if (m_videoCodecCtx) avcodec_free_context(&m_videoCodecCtx);
    if (m_audioCodecCtx) avcodec_free_context(&m_audioCodecCtx);
    if (m_fmtCtx) avformat_close_input(&m_fmtCtx);
    if (m_avioCtx)
    {
        av_freep(&m_avioCtx->buffer);
        avio_context_free(&m_avioCtx);
    }
    delete m_fileHandle;
    m_fileHandle = nullptr;
    m_audioStreamIndex = -1;
    m_videoStreamIndex = -1;
    m_swsSrcW = 0;
    m_swsSrcH = 0;
    m_swsSrcFmt = -1;
    m_videoOutW = 0;
    m_videoOutH = 0;
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_lastVideoPtsSec = 0.0;
    m_firstVideoEmitted = false;
    m_demuxEof = false;
    m_audioEof = false;
    m_videoEof = false;
}

bool FFmpegDecoder::SeekSeconds(double seconds)
{
    if (!m_fmtCtx || !IsOpen())
        return false;

    const double clamped = std::max(0.0, seconds);
    const std::int64_t targetTs = static_cast<std::int64_t>(clamped * static_cast<double>(AV_TIME_BASE));
    const int ret = avformat_seek_file(m_fmtCtx, -1, INT64_MIN, targetTs, targetTs, AVSEEK_FLAG_BACKWARD);
    if (ret < 0)
        return false;

    if (m_audioCodecCtx) avcodec_flush_buffers(m_audioCodecCtx);
    if (m_videoCodecCtx)
    {
        avcodec_flush_buffers(m_videoCodecCtx);
        m_videoCodecCtx->skip_frame = AVDISCARD_DEFAULT;
    }
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    ClearVideoQueue();
    m_lastVideoPtsSec = clamped;
    m_firstVideoEmitted = false;
    m_demuxEof = false;
    m_audioEof = (m_audioCodecCtx == nullptr);
    m_videoEof = (m_videoCodecCtx == nullptr);
    return true;
}

bool FFmpegDecoder::EnsureSwsContext(int srcW, int srcH, int srcPixFmt)
{
    if (srcW <= 0 || srcH <= 0 || srcPixFmt < 0)
        return false;

    if (m_swsCtx && m_swsSrcW == srcW && m_swsSrcH == srcH && m_swsSrcFmt == srcPixFmt)
        return true;

    if (m_swsCtx)
    {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }

    int outW = 0;
    int outH = 0;
    ComputeScaledVideoSize(srcW, srcH, kMaxVideoWidth, kMaxVideoHeight, outW, outH);
    if (outW <= 0 || outH <= 0)
        return false;

    // SWS_FAST_BILINEAR gives 3-4x faster SIMD YUV->RGBA conversion on Xbox Zen 2!
    m_swsCtx = sws_getContext(
        srcW,
        srcH,
        static_cast<AVPixelFormat>(srcPixFmt),
        outW,
        outH,
        AV_PIX_FMT_RGBA,
        SWS_FAST_BILINEAR,
        nullptr,
        nullptr,
        nullptr);
    if (!m_swsCtx)
        return false;

    m_swsSrcW = srcW;
    m_swsSrcH = srcH;
    m_swsSrcFmt = srcPixFmt;
    m_videoOutW = outW;
    m_videoOutH = outH;
    return true;
}

void FFmpegDecoder::DrainAudioFrames()
{
    if (!m_audioCodecCtx || !m_swrCtx || m_audioEof)
        return;

    while (true)
    {
        const int ret = avcodec_receive_frame(m_audioCodecCtx, m_audioFrame);
        if (ret == 0)
        {
            const int maxOut = swr_get_out_samples(m_swrCtx, m_audioFrame->nb_samples) + 32;
            const std::size_t oldSize = m_pendingL.size();
            m_pendingL.resize(oldSize + static_cast<std::size_t>(maxOut));
            m_pendingR.resize(oldSize + static_cast<std::size_t>(maxOut));

            std::uint8_t* outPlanes[2] = {
                reinterpret_cast<std::uint8_t*>(m_pendingL.data() + oldSize),
                reinterpret_cast<std::uint8_t*>(m_pendingR.data() + oldSize),
            };
            const int converted = swr_convert(
                m_swrCtx,
                outPlanes,
                maxOut,
                const_cast<const std::uint8_t**>(m_audioFrame->extended_data),
                m_audioFrame->nb_samples);
            av_frame_unref(m_audioFrame);

            if (converted > 0)
            {
                m_pendingL.resize(oldSize + static_cast<std::size_t>(converted));
                m_pendingR.resize(oldSize + static_cast<std::size_t>(converted));
            }
            else
            {
                m_pendingL.resize(oldSize);
                m_pendingR.resize(oldSize);
            }
            continue;
        }

        if (ret == AVERROR_EOF)
            m_audioEof = true;
        break;
    }
}

void FFmpegDecoder::DrainVideoFrames()
{
    if (!m_videoCodecCtx || m_videoStreamIndex < 0 || m_videoEof)
        return;

    AVStream* videoStream = m_fmtCtx->streams[m_videoStreamIndex];
    const double timeBase = av_q2d(videoStream->time_base);

    while (true)
    {
        const int ret = avcodec_receive_frame(m_videoCodecCtx, m_videoFrame);
        if (ret == 0)
        {
            double ptsSec = m_lastVideoPtsSec;
            const std::int64_t ts = m_videoFrame->best_effort_timestamp;
            if (ts != AV_NOPTS_VALUE)
                ptsSec = static_cast<double>(ts) * timeBase;
            else
                ptsSec += (1.0 / 30.0);
            m_lastVideoPtsSec = ptsSec;

            // Store lightweight ref-counted raw AVFrame; defer sws_scale until display time so dropped frames cost ~0 CPU!
            AVFrame* queued = av_frame_alloc();
            if (queued)
            {
                av_frame_move_ref(queued, m_videoFrame);
                if (m_videoQueue.size() >= kMaxQueuedVideoFrames)
                {
                    if (m_videoQueue.front().frame)
                        av_frame_free(&m_videoQueue.front().frame);
                    m_videoQueue.pop_front();
                }
                m_videoQueue.push_back({ ptsSec, queued });
            }
            else
            {
                av_frame_unref(m_videoFrame);
            }
            continue;
        }

        if (ret == AVERROR_EOF)
            m_videoEof = true;
        break;
    }
}

bool FFmpegDecoder::ReadAndDispatchOnePacket()
{
    if (!m_fmtCtx || m_demuxEof)
        return false;

    const int ret = av_read_frame(m_fmtCtx, m_packet);
    if (ret == AVERROR_EOF)
    {
        m_demuxEof = true;
        if (m_audioCodecCtx) avcodec_send_packet(m_audioCodecCtx, nullptr);
        if (m_videoCodecCtx) avcodec_send_packet(m_videoCodecCtx, nullptr);
        DrainAudioFrames();
        DrainVideoFrames();
        return false;
    }
    if (ret < 0)
    {
        m_demuxEof = true;
        m_audioEof = true;
        m_videoEof = true;
        return false;
    }

    if (m_packet->stream_index == m_audioStreamIndex && m_audioCodecCtx)
    {
        avcodec_send_packet(m_audioCodecCtx, m_packet);
        av_packet_unref(m_packet);
        DrainAudioFrames();
    }
    else if (m_packet->stream_index == m_videoStreamIndex && m_videoCodecCtx)
    {
        avcodec_send_packet(m_videoCodecCtx, m_packet);
        av_packet_unref(m_packet);
        DrainVideoFrames();
    }
    else
    {
        av_packet_unref(m_packet);
    }
    return true;
}

std::size_t FFmpegDecoder::DecodeFrames(float* outL, float* outR, std::size_t maxFrames, bool& outEof)
{
    outEof = false;
    if (!m_audioCodecCtx)
    {
        outEof = true;
        return 0;
    }

    std::size_t written = 0;

    while (written < maxFrames)
    {
        if (m_pendingOffset >= m_pendingL.size())
        {
            m_pendingL.clear();
            m_pendingR.clear();
            m_pendingOffset = 0;

            DrainAudioFrames();
            while (m_pendingL.empty() && !m_audioEof)
            {
                if (!ReadAndDispatchOnePacket())
                {
                    DrainAudioFrames();
                    if (m_demuxEof)
                        break;
                }
            }

            if (m_pendingL.empty())
            {
                outEof = m_audioEof || m_demuxEof;
                break;
            }
        }

        const std::size_t available = m_pendingL.size() - m_pendingOffset;
        const std::size_t take = std::min(available, maxFrames - written);
        std::memcpy(outL + written, m_pendingL.data() + m_pendingOffset, take * sizeof(float));
        std::memcpy(outR + written, m_pendingR.data() + m_pendingOffset, take * sizeof(float));
        m_pendingOffset += take;
        written += take;
    }

    return written;
}

bool FFmpegDecoder::PumpVideoUntilPts(double targetPtsSec, bool& outEof)
{
    outEof = false;
    if (!m_videoCodecCtx)
    {
        outEof = true;
        return false;
    }

    int guard = 0;
    while (!m_videoEof && guard < 128)
    {
        if (!m_videoQueue.empty() && (m_videoQueue.back().ptsSec >= targetPtsSec || m_videoQueue.size() >= 4))
            break;
        if (!ReadAndDispatchOnePacket())
        {
            DrainVideoFrames();
            if (m_demuxEof)
                break;
        }
        ++guard;
    }

    outEof = (m_videoEof || m_demuxEof) && m_videoQueue.empty();
    return !m_videoQueue.empty();
}

bool FFmpegDecoder::PopVideoFrameForPts(
    double masterPtsSec,
    std::vector<std::uint8_t>& reusableRgba,
    std::uint32_t& outWidth,
    std::uint32_t& outHeight)
{
    if (m_videoQueue.empty())
        return false;

    AVFrame* chosen = nullptr;
    double chosenPts = 0.0;
    constexpr double kLeadSec = 0.016;

    if (!m_firstVideoEmitted && m_videoQueue.front().ptsSec <= masterPtsSec + 0.50)
    {
        chosen = m_videoQueue.front().frame;
        chosenPts = m_videoQueue.front().ptsSec;
        m_videoQueue.pop_front();
        m_firstVideoEmitted = true;
    }

    while (!m_videoQueue.empty() && m_videoQueue.front().ptsSec <= masterPtsSec + kLeadSec)
    {
        if (chosen)
            av_frame_free(&chosen); // Skipped overdue frame with ZERO sws_scale cost!
        chosen = m_videoQueue.front().frame;
        chosenPts = m_videoQueue.front().ptsSec;
        m_videoQueue.pop_front();
        m_firstVideoEmitted = true;
    }

    if (!chosen)
        return false;

    // Adaptive non-ref frame drop if decoder ever falls >180 ms behind audio clock
    if (m_videoCodecCtx)
    {
        const double lag = masterPtsSec - chosenPts;
        if (lag > 0.18)
            m_videoCodecCtx->skip_frame = AVDISCARD_NONREF;
        else if (lag < 0.05)
            m_videoCodecCtx->skip_frame = AVDISCARD_DEFAULT;
    }

    bool ok = false;
    if (EnsureSwsContext(chosen->width, chosen->height, chosen->format))
    {
        const std::size_t rowBytes = static_cast<std::size_t>(m_videoOutW) * 4u;
        const std::size_t neededBytes = rowBytes * static_cast<std::size_t>(m_videoOutH);
        if (reusableRgba.size() != neededBytes)
            reusableRgba.resize(neededBytes);

        std::uint8_t* dstData[4] = { reusableRgba.data(), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { static_cast<int>(rowBytes), 0, 0, 0 };
        sws_scale(
            m_swsCtx,
            chosen->data,
            chosen->linesize,
            0,
            chosen->height,
            dstData,
            dstLinesize);

        outWidth = static_cast<std::uint32_t>(m_videoOutW);
        outHeight = static_cast<std::uint32_t>(m_videoOutH);
        ok = true;
    }

    av_frame_free(&chosen);
    return ok;
}
}
