#include "FFmpegDecoder.h"
#include "Core/Formats.h"
#include "Core/PerfMetrics.h"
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
#include <libavutil/hwcontext.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/pixfmt.h>
#include <libavutil/version.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#pragma warning(pop)

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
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

    void ApplyHdr10PqToSdrInPlace(std::uint8_t* rgba, std::size_t pixelCount, bool convertBt2020To709) noexcept
    {
        struct LutTables
        {
            std::array<float, 256> pqToLinear{};
            std::array<std::uint8_t, 512> sqrtToSrgb{};

            LutTables() noexcept
            {
                constexpr double m1 = 2610.0 / 16384.0;
                constexpr double m2 = (2523.0 / 4096.0) * 128.0;
                constexpr double c1 = 3424.0 / 4096.0;
                constexpr double c2 = (2413.0 / 4096.0) * 32.0;
                constexpr double c3 = (2392.0 / 4096.0) * 32.0;
                constexpr double kSdrRefNits = 160.0;

                for (int i = 0; i < 256; ++i)
                {
                    const double v = static_cast<double>(i) / 255.0;
                    const double p = std::pow(v, 1.0 / m2);
                    const double num = std::max(p - c1, 0.0);
                    const double den = std::max(c2 - c3 * p, 1e-12);
                    const double nits = 10000.0 * std::pow(num / den, 1.0 / m1);
                    pqToLinear[static_cast<std::size_t>(i)] = static_cast<float>(nits / kSdrRefNits);
                }

                for (int i = 0; i < 512; ++i)
                {
                    const double sq = static_cast<double>(i) / 511.0;
                    const double lin = sq * sq;
                    const double srgb = (lin <= 0.0031308)
                        ? (12.92 * lin)
                        : (1.055 * std::pow(lin, 1.0 / 2.4) - 0.055);
                    sqrtToSrgb[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(
                        std::clamp(std::lround(srgb * 255.0), 0l, 255l));
                }
            }
        };

        static const LutTables lut;
        constexpr float kInvPeakSq = 1.0f / (6.0f * 6.0f); // ~1000 nit HDR peak roll-off
        const float* pq = lut.pqToLinear.data();
        const std::uint8_t* srgb = lut.sqrtToSrgb.data();

        auto mapChannel = [srgb](float v) noexcept -> std::uint8_t {
            if (v <= 0.0f) return 0u;
            if (v >= 1.0f) return 255u;
            return srgb[static_cast<std::size_t>(std::sqrt(v) * 511.0f + 0.5f)];
        };

        if (convertBt2020To709)
        {
            for (std::size_t i = 0; i < pixelCount; ++i)
            {
                std::uint8_t* px = rgba + i * 4u;
                const float lr = pq[px[0]];
                const float lg = pq[px[1]];
                const float lb = pq[px[2]];

                float r = 1.660491f * lr - 0.587641f * lg - 0.072850f * lb;
                float g = -0.124550f * lr + 1.132900f * lg - 0.008349f * lb;
                float b = -0.018151f * lr - 0.100579f * lg + 1.118730f * lb;
                if (r < 0.0f) r = 0.0f;
                if (g < 0.0f) g = 0.0f;
                if (b < 0.0f) b = 0.0f;

                const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float scale = (1.0f + lum * kInvPeakSq) / (1.0f + lum);
                px[0] = mapChannel(r * scale);
                px[1] = mapChannel(g * scale);
                px[2] = mapChannel(b * scale);
            }
        }
        else
        {
            for (std::size_t i = 0; i < pixelCount; ++i)
            {
                std::uint8_t* px = rgba + i * 4u;
                const float r = pq[px[0]];
                const float g = pq[px[1]];
                const float b = pq[px[2]];
                const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float scale = (1.0f + lum * kInvPeakSq) / (1.0f + lum);
                px[0] = mapChannel(r * scale);
                px[1] = mapChannel(g * scale);
                px[2] = mapChannel(b * scale);
            }
        }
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

std::string NormalizeLangLabel(std::string_view raw)
{
    std::string low(raw);
    for (char& ch : low)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (low.empty() || low == "und") return "UND";
    if (low == "pob" || low == "pt-br" || low == "pt_br") return "PT-BR";
    if (low == "por" || low == "pt") return "PT";
    if (low == "eng" || low == "en") return "ENG";
    if (low == "spa" || low == "es") return "ESP";
    if (low == "jpn" || low == "ja") return "JPN";
    if (low == "fre" || low == "fra" || low == "fr") return "FRA";
    if (low == "ger" || low == "deu" || low == "de") return "DEU";
    if (low == "ita" || low == "it") return "ITA";
    const std::string copy(raw);
    return UpperBadge(copy.c_str());
}

std::string ChannelLayoutLabel(std::uint32_t channels)
{
    switch (channels)
    {
    case 1: return "1.0";
    case 2: return "2.0";
    case 6: return "5.1";
    case 8: return "7.1";
    default: return std::to_string(channels) + "ch";
    }
}

std::string StreamTag(const AVStream* stream, const char* key)
{
    if (!stream || !stream->metadata)
        return {};
    if (AVDictionaryEntry* e = av_dict_get(stream->metadata, key, nullptr, 0))
    {
        if (e->value && *e->value)
            return e->value;
    }
    return {};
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
        std::string hwTypes;
        AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
        while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE)
        {
            const char* name = av_hwdevice_get_type_name(type);
            if (name && *name)
            {
                if (!hwTypes.empty())
                    hwTypes += ",";
                hwTypes += name;
            }
        }
        if (hwTypes.empty())
            hwTypes = "none";
        Core::PerfMetrics::Global().SetHwAccelAvailable(hwTypes);

        Platform::Logger::Info(
            "ffmpeg",
            std::string("loaded FFmpeg ") + av_version_info() +
            " (avformat=" + std::to_string(avformat_version()) +
            " avcodec=" + std::to_string(avcodec_version()) +
            " swresample=" + std::to_string(swresample_version()) +
            " swscale=" + std::to_string(swscale_version()) +
            " hwaccel=[" + hwTypes + "])");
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

    EnumerateTracks();

    if (audioStream && audioDecoder)
    {
        if (!OpenAudioStream(m_audioStreamIndex, outError))
        {
            Close();
            return false;
        }
    }

    if (videoStream && videoDecoder && openVideoDecoder)
    {
        m_videoCodecCtx = avcodec_alloc_context3(videoDecoder);
        if (m_videoCodecCtx)
        {
            auto& mode = Core::PerfMetrics::Global().Mode();
            const int reqThreads = mode.videoThreads.load(std::memory_order_relaxed);
            const int reqSkipLoop = mode.skipLoopFilter.load(std::memory_order_relaxed);

            // Fast multi-threaded software decode tuned for Xbox Zen 2 & desktop CPUs
            m_videoCodecCtx->thread_count = reqThreads > 0 ? reqThreads : 0;
            m_videoCodecCtx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
            m_videoCodecCtx->flags2 |= AV_CODEC_FLAG2_FAST;
            if (reqSkipLoop == 0)
                m_videoCodecCtx->skip_loop_filter = AVDISCARD_DEFAULT;
            else if (reqSkipLoop == 1)
                m_videoCodecCtx->skip_loop_filter = AVDISCARD_NONREF;
            else if (reqSkipLoop == 2)
                m_videoCodecCtx->skip_loop_filter = AVDISCARD_ALL;
            else if (videoStream->codecpar && videoStream->codecpar->width > 1280)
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
            else
            {
                Core::VideoStreamTelemetry telem{};
                telem.codec = videoDecoder->name ? videoDecoder->name : "unknown";
                const char* fmtName = av_get_pix_fmt_name(m_videoCodecCtx->pix_fmt);
                telem.srcPixFmt = fmtName ? fmtName : "unknown";
                const char* csName = av_color_space_name(m_videoCodecCtx->colorspace);
                const char* cpName = av_color_primaries_name(m_videoCodecCtx->color_primaries);
                const char* trcName = av_color_transfer_name(m_videoCodecCtx->color_trc);
                const char* rngName = av_color_range_name(m_videoCodecCtx->color_range);
                telem.colorSpace = csName ? csName : "unknown";
                telem.colorPrimaries = cpName ? cpName : "unknown";
                telem.colorTrc = trcName ? trcName : "unknown";
                telem.colorRange = rngName ? rngName : "unknown";
                telem.isHdrPq = (m_videoCodecCtx->color_trc == AVCOL_TRC_SMPTE2084);
                if (videoStream->codecpar && videoStream->codecpar->coded_side_data &&
                    av_packet_side_data_get(
                        videoStream->codecpar->coded_side_data,
                        videoStream->codecpar->nb_coded_side_data,
                        AV_PKT_DATA_DOVI_CONF) != nullptr)
                {
                    telem.hasDolbyVision = true;
                }
                telem.srcWidth = m_videoCodecCtx->width;
                telem.srcHeight = m_videoCodecCtx->height;
                const AVRational fr = av_guess_frame_rate(m_fmtCtx, videoStream, nullptr);
                telem.streamFps = (fr.num > 0 && fr.den > 0) ? av_q2d(fr) : 0.0;
                telem.threadCount = m_videoCodecCtx->thread_count;
                telem.threadType = m_videoCodecCtx->active_thread_type;
                telem.hwAccelActive = "none (sw)";
                Core::PerfMetrics::Global().SetVideoStreamInfo(telem);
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
    ClearPacketQueues();
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_pendingStartPtsSec = 0.0;
    m_hasPendingPts = false;
    ClearVideoQueue();
    m_lastVideoPtsSec = 0.0;
    m_firstVideoEmitted = false;
    m_consecutiveLateFrames = 0;
    m_demuxEof = false;
    m_audioFlushedEof = false;
    m_videoFlushedEof = false;
    m_audioEof = (m_audioCodecCtx == nullptr);
    m_videoEof = (m_videoCodecCtx == nullptr);
    return true;
}

void FFmpegDecoder::EnumerateTracks()
{
    m_audioTracks.clear();
    m_subtitleTracks.clear();
    if (!m_fmtCtx)
        return;

    int audioNum = 0;
    int subNum = 0;
    for (unsigned i = 0; i < m_fmtCtx->nb_streams; ++i)
    {
        AVStream* st = m_fmtCtx->streams[i];
        if (!st || !st->codecpar)
            continue;

        if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
        {
            ++audioNum;
            AudioTrackInfo info{};
            info.streamIndex = static_cast<int>(i);
            info.language = NormalizeLangLabel(StreamTag(st, "language"));
            info.title = StreamTag(st, "title");
            const AVCodecDescriptor* desc = avcodec_descriptor_get(st->codecpar->codec_id);
            info.codec = (desc && desc->name) ? UpperBadge(desc->name) : "AUD";
            info.channels = st->codecpar->ch_layout.nb_channels > 0
                ? static_cast<std::uint32_t>(st->codecpar->ch_layout.nb_channels)
                : 2u;
            info.isDefault = (st->disposition & AV_DISPOSITION_DEFAULT) != 0;

            info.displayLabel = "#" + std::to_string(audioNum) + " " + info.language +
                " · " + info.codec + " " + ChannelLayoutLabel(info.channels);
            if (!info.title.empty())
                info.displayLabel += " (" + info.title + ")";
            m_audioTracks.push_back(std::move(info));
        }
        else if (st->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE)
        {
            ++subNum;
            SubtitleTrackInfo info{};
            info.streamIndex = static_cast<int>(i);
            info.language = NormalizeLangLabel(StreamTag(st, "language"));
            info.title = StreamTag(st, "title");
            const AVCodecDescriptor* desc = avcodec_descriptor_get(st->codecpar->codec_id);
            info.codec = (desc && desc->name) ? UpperBadge(desc->name) : "SUB";
            info.isText = desc && ((desc->props & AV_CODEC_PROP_TEXT_SUB) != 0);
            info.isDefault = (st->disposition & AV_DISPOSITION_DEFAULT) != 0;
            info.isForced = (st->disposition & AV_DISPOSITION_FORCED) != 0;

            info.displayLabel = "#" + std::to_string(subNum) + " " + info.language;
            if (!info.title.empty())
                info.displayLabel += " · " + info.title;
            else if (info.isForced)
                info.displayLabel += " · Forced";
            info.displayLabel += " [" + info.codec + "]";
            if (!info.isText)
                info.displayLabel += " (Bitmap)";
            m_subtitleTracks.push_back(std::move(info));
        }
    }
}

bool FFmpegDecoder::OpenAudioStream(int streamIndex, std::string* outError)
{
    if (!m_fmtCtx || streamIndex < 0 || static_cast<unsigned>(streamIndex) >= m_fmtCtx->nb_streams)
        return false;

    AVStream* audioStream = m_fmtCtx->streams[streamIndex];
    if (!audioStream || !audioStream->codecpar || audioStream->codecpar->codec_type != AVMEDIA_TYPE_AUDIO)
        return false;

    const AVCodec* audioDecoder = avcodec_find_decoder(audioStream->codecpar->codec_id);
    if (!audioDecoder)
    {
        if (outError) *outError = "Unsupported audio codec";
        return false;
    }

    AVCodecContext* newCtx = avcodec_alloc_context3(audioDecoder);
    if (!newCtx)
    {
        if (outError) *outError = "avcodec_alloc_context3 (audio) failed";
        return false;
    }

    int ret = avcodec_parameters_to_context(newCtx, audioStream->codecpar);
    if (ret < 0)
    {
        avcodec_free_context(&newCtx);
        if (outError) *outError = "Audio codec params failed: " + AvErrorString(ret);
        return false;
    }

    ret = avcodec_open2(newCtx, audioDecoder, nullptr);
    if (ret < 0)
    {
        avcodec_free_context(&newCtx);
        if (outError) *outError = "Audio codec open failed: " + AvErrorString(ret);
        return false;
    }

    AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
    AVChannelLayout inLayout{};
    if (newCtx->ch_layout.nb_channels > 0)
        av_channel_layout_copy(&inLayout, &newCtx->ch_layout);
    else
        av_channel_layout_default(&inLayout, 2);

    SwrContext* newSwr = nullptr;
    ret = swr_alloc_set_opts2(
        &newSwr,
        &outLayout,
        AV_SAMPLE_FMT_FLTP,
        kTargetSampleRate,
        &inLayout,
        newCtx->sample_fmt,
        newCtx->sample_rate > 0 ? newCtx->sample_rate : kTargetSampleRate,
        0,
        nullptr);
    av_channel_layout_uninit(&inLayout);
    if (ret < 0 || !newSwr || swr_init(newSwr) < 0)
    {
        if (newSwr) swr_free(&newSwr);
        avcodec_free_context(&newCtx);
        if (outError) *outError = "SwrContext init failed";
        return false;
    }

    if (m_swrCtx) swr_free(&m_swrCtx);
    if (m_audioCodecCtx) avcodec_free_context(&m_audioCodecCtx);
    m_audioCodecCtx = newCtx;
    m_swrCtx = newSwr;
    m_audioStreamIndex = streamIndex;

    if (audioStream->codecpar->sample_rate > 0)
        m_meta.sampleRate = static_cast<std::uint32_t>(audioStream->codecpar->sample_rate);
    if (audioStream->codecpar->ch_layout.nb_channels > 0)
        m_meta.channels = static_cast<std::uint32_t>(audioStream->codecpar->ch_layout.nb_channels);
    if (audioStream->codecpar->bit_rate > 0)
        m_meta.bitrateKbps = static_cast<std::uint32_t>(audioStream->codecpar->bit_rate / 1000);
    return true;
}

bool FFmpegDecoder::SelectAudioStream(int streamIndex)
{
    if (!m_fmtCtx || streamIndex == m_audioStreamIndex)
        return (streamIndex == m_audioStreamIndex);

    std::string err;
    if (!OpenAudioStream(streamIndex, &err))
    {
        Platform::Logger::Warn("ffmpeg", "SelectAudioStream(" + std::to_string(streamIndex) + ") failed: " + err);
        return false;
    }

    ClearPacketQueues();
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_hasPendingPts = false;
    m_audioFlushedEof = false;
    m_audioEof = false;
    Platform::Logger::Info("ffmpeg", "switched audio stream to index " + std::to_string(streamIndex));
    return true;
}

bool FFmpegDecoder::SelectSubtitleStream(int streamIndex)
{
    m_embeddedSubCues.clear();
    if (m_subCodecCtx)
        avcodec_free_context(&m_subCodecCtx);
    m_subtitleStreamIndex = -1;

    if (!m_fmtCtx || streamIndex < 0 || static_cast<unsigned>(streamIndex) >= m_fmtCtx->nb_streams)
        return true;

    AVStream* subStream = m_fmtCtx->streams[streamIndex];
    if (!subStream || !subStream->codecpar || subStream->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE)
        return false;

    const AVCodecDescriptor* desc = avcodec_descriptor_get(subStream->codecpar->codec_id);
    if (!desc || (desc->props & AV_CODEC_PROP_TEXT_SUB) == 0)
    {
        Platform::Logger::Warn("ffmpeg", "SelectSubtitleStream(" + std::to_string(streamIndex) + "): bitmap subtitles not supported");
        return false;
    }

    const AVCodec* subDecoder = avcodec_find_decoder(subStream->codecpar->codec_id);
    if (!subDecoder)
        return false;

    AVCodecContext* ctx = avcodec_alloc_context3(subDecoder);
    if (!ctx)
        return false;

    if (avcodec_parameters_to_context(ctx, subStream->codecpar) < 0 ||
        avcodec_open2(ctx, subDecoder, nullptr) < 0)
    {
        avcodec_free_context(&ctx);
        return false;
    }

    m_subCodecCtx = ctx;
    m_subtitleStreamIndex = streamIndex;
    Platform::Logger::Info("ffmpeg", "selected embedded subtitle stream " + std::to_string(streamIndex));
    return true;
}

std::string FFmpegDecoder::ActiveEmbeddedSubtitleAt(double timeSec)
{
    while (!m_embeddedSubCues.empty() && m_embeddedSubCues.front().endSec < timeSec - 2.5)
        m_embeddedSubCues.pop_front();

    std::string out;
    for (const auto& cue : m_embeddedSubCues)
    {
        if (cue.startSec <= timeSec && timeSec < cue.endSec)
        {
            if (!out.empty()) out.push_back('\n');
            out.append(cue.text);
        }
    }
    return out;
}

void FFmpegDecoder::ClearPacketQueues()
{
    for (AVPacket* pkt : m_audioPktQueue)
        av_packet_free(&pkt);
    m_audioPktQueue.clear();
    for (AVPacket* pkt : m_videoPktQueue)
        av_packet_free(&pkt);
    m_videoPktQueue.clear();
}

void FFmpegDecoder::ClearVideoQueue()
{
    for (auto& item : m_videoQueue)
    {
        if (item.frame)
            av_frame_free(&item.frame);
    }
    m_videoQueue.clear();
    Core::PerfMetrics::Global().videoQueueDepth.store(0, std::memory_order_relaxed);
}

void FFmpegDecoder::Close()
{
    ClearPacketQueues();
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
    if (m_subCodecCtx) avcodec_free_context(&m_subCodecCtx);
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
    m_subtitleStreamIndex = -1;
    m_embeddedSubCues.clear();
    m_audioTracks.clear();
    m_subtitleTracks.clear();
    m_swsSrcW = 0;
    m_swsSrcH = 0;
    m_swsSrcFmt = -1;
    m_swsSrcSpace = -1;
    m_swsSrcRange = -1;
    m_swsMaxH = 0;
    m_videoOutW = 0;
    m_videoOutH = 0;
    m_accumVideoDecodeMs = 0.0;
    m_consecutiveLateFrames = 0;
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_pendingStartPtsSec = 0.0;
    m_hasPendingPts = false;
    m_lastVideoPtsSec = 0.0;
    m_firstVideoEmitted = false;
    m_demuxEof = false;
    m_audioFlushedEof = false;
    m_videoFlushedEof = false;
    m_audioEof = false;
    m_videoEof = false;
    Core::PerfMetrics::Global().skipFrameNonRefActive.store(false, std::memory_order_relaxed);
    Core::PerfMetrics::Global().ClearVideoStreamInfo();
}

bool FFmpegDecoder::SeekSeconds(double seconds, double currentPosSec)
{
    if (!m_fmtCtx || !IsOpen())
        return false;

    const double clamped = std::max(0.0, seconds);
    const std::int64_t targetTs = static_cast<std::int64_t>(clamped * static_cast<double>(AV_TIME_BASE));
    int ret = -1;

    // When seeking forward in video files (long H.264/HEVC GOPs of 2-10s), AVSEEK_FLAG_BACKWARD
    // alone can snap back to the SAME prior keyframe so small forward jumps never advance.
    // Constrain minTs strictly ahead of currentPosSec first so forward seeks always make progress,
    // falling back to backward keyframe seek near EOF where no later keyframe exists.
    if (m_videoCodecCtx && currentPosSec >= 0.0 && clamped > currentPosSec + 0.25)
    {
        const std::int64_t minTs = static_cast<std::int64_t>((currentPosSec + 0.25) * static_cast<double>(AV_TIME_BASE));
        ret = avformat_seek_file(m_fmtCtx, -1, minTs, targetTs, INT64_MAX, 0);
    }
    if (ret < 0)
    {
        ret = avformat_seek_file(m_fmtCtx, -1, INT64_MIN, targetTs, targetTs, AVSEEK_FLAG_BACKWARD);
    }
    if (ret < 0)
        return false;

    if (m_audioCodecCtx) avcodec_flush_buffers(m_audioCodecCtx);
    if (m_subCodecCtx) avcodec_flush_buffers(m_subCodecCtx);
    m_embeddedSubCues.clear();
    if (m_videoCodecCtx)
    {
        avcodec_flush_buffers(m_videoCodecCtx);
        m_videoCodecCtx->skip_frame = AVDISCARD_DEFAULT;
    }
    ClearPacketQueues();
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_pendingStartPtsSec = clamped;
    m_hasPendingPts = false;
    ClearVideoQueue();
    m_lastVideoPtsSec = clamped;
    m_firstVideoEmitted = false;
    m_consecutiveLateFrames = 0;
    m_accumVideoDecodeMs = 0.0;
    m_demuxEof = false;
    m_audioFlushedEof = false;
    m_videoFlushedEof = false;
    m_audioEof = (m_audioCodecCtx == nullptr);
    m_videoEof = (m_videoCodecCtx == nullptr);
    Core::PerfMetrics::Global().skipFrameNonRefActive.store(false, std::memory_order_relaxed);
    return true;
}

bool FFmpegDecoder::EnsureSwsContext(const AVFrame* frame)
{
    if (!frame || frame->width <= 0 || frame->height <= 0 || frame->format < 0)
        return false;

    const int srcW = frame->width;
    const int srcH = frame->height;
    const int srcPixFmt = frame->format;
    const AVColorSpace colorSpace = (frame->colorspace != AVCOL_SPC_UNSPECIFIED)
        ? frame->colorspace
        : (m_videoCodecCtx ? m_videoCodecCtx->colorspace : AVCOL_SPC_UNSPECIFIED);
    const AVColorRange colorRange = (frame->color_range != AVCOL_RANGE_UNSPECIFIED)
        ? frame->color_range
        : (m_videoCodecCtx ? m_videoCodecCtx->color_range : AVCOL_RANGE_UNSPECIFIED);
    const int srcRange = (colorRange == AVCOL_RANGE_JPEG) ? 1 : 0;

    int swsCs = SWS_CS_ITU601;
    switch (colorSpace)
    {
    case AVCOL_SPC_BT2020_NCL:
    case AVCOL_SPC_BT2020_CL:
        swsCs = SWS_CS_BT2020;
        break;
    case AVCOL_SPC_BT709:
        swsCs = SWS_CS_ITU709;
        break;
    case AVCOL_SPC_SMPTE240M:
        swsCs = SWS_CS_SMPTE240M;
        break;
    case AVCOL_SPC_FCC:
        swsCs = SWS_CS_FCC;
        break;
    case AVCOL_SPC_UNSPECIFIED:
        swsCs = (srcW >= 1280 || srcH >= 720) ? SWS_CS_ITU709 : SWS_CS_ITU601;
        break;
    default:
        swsCs = SWS_CS_ITU601;
        break;
    }

    const int targetMaxH = Core::PerfMetrics::Global().Mode().maxVideoHeight.load(std::memory_order_relaxed);
    if (m_swsCtx &&
        m_swsSrcW == srcW &&
        m_swsSrcH == srcH &&
        m_swsSrcFmt == srcPixFmt &&
        m_swsSrcSpace == swsCs &&
        m_swsSrcRange == srcRange &&
        m_swsMaxH == targetMaxH)
    {
        return true;
    }

    if (m_swsCtx)
    {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }

    const int maxH = targetMaxH <= 0 ? 8192 : targetMaxH;
    const int maxW = targetMaxH <= 0 ? 8192 : std::max(2, (targetMaxH * 16) / 9);
    int outW = 0;
    int outH = 0;
    ComputeScaledVideoSize(srcW, srcH, maxW, maxH, outW, outH);
    if (outW <= 0 || outH <= 0)
        return false;

    // SWS_BILINEAR avoids SWS_FAST_BILINEAR chroma/10-bit artifacts while remaining fast on Xbox Zen 2!
    m_swsCtx = sws_getContext(
        srcW,
        srcH,
        static_cast<AVPixelFormat>(srcPixFmt),
        outW,
        outH,
        AV_PIX_FMT_RGBA,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr);
    if (!m_swsCtx)
        return false;

    const int* invTable = sws_getCoefficients(swsCs);
    const int* dstTable = sws_getCoefficients(SWS_CS_ITU709);
    sws_setColorspaceDetails(m_swsCtx, invTable, srcRange, dstTable, 1, 0, 1 << 16, 1 << 16);

    m_swsSrcW = srcW;
    m_swsSrcH = srcH;
    m_swsSrcFmt = srcPixFmt;
    m_swsSrcSpace = swsCs;
    m_swsSrcRange = srcRange;
    m_swsMaxH = targetMaxH;
    m_videoOutW = outW;
    m_videoOutH = outH;

    auto telem = Core::PerfMetrics::Global().StreamInfoSnapshot();
    const char* fmtName = av_get_pix_fmt_name(static_cast<AVPixelFormat>(srcPixFmt));
    if (fmtName) telem.srcPixFmt = fmtName;
    if (const char* cs = av_color_space_name(colorSpace)) telem.colorSpace = cs;
    if (const char* cp = av_color_primaries_name(frame->color_primaries)) telem.colorPrimaries = cp;
    if (const char* trc = av_color_transfer_name(frame->color_trc)) telem.colorTrc = trc;
    if (const char* rng = av_color_range_name(colorRange)) telem.colorRange = rng;
    telem.isHdrPq = (frame->color_trc == AVCOL_TRC_SMPTE2084);
    if (av_frame_get_side_data(frame, AV_FRAME_DATA_DOVI_METADATA) != nullptr ||
        av_frame_get_side_data(frame, AV_FRAME_DATA_DOVI_RPU_BUFFER) != nullptr)
    {
        telem.hasDolbyVision = true;
    }
    telem.srcWidth = srcW;
    telem.srcHeight = srcH;
    telem.outWidth = outW;
    telem.outHeight = outH;
    Core::PerfMetrics::Global().SetVideoStreamInfo(telem);
    return true;
}

void FFmpegDecoder::DrainAudioFrames()
{
    if (!m_audioCodecCtx || !m_swrCtx || m_audioEof)
        return;

    AVStream* audioStream = m_audioStreamIndex >= 0 ? m_fmtCtx->streams[m_audioStreamIndex] : nullptr;
    const double timeBase = audioStream ? av_q2d(audioStream->time_base) : 0.0;

    while (true)
    {
        const int ret = avcodec_receive_frame(m_audioCodecCtx, m_audioFrame);
        if (ret == 0)
        {
            const std::int64_t ts = m_audioFrame->best_effort_timestamp;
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
                if (oldSize == m_pendingOffset && ts != AV_NOPTS_VALUE && timeBase > 0.0)
                {
                    m_pendingStartPtsSec = static_cast<double>(ts) * timeBase;
                    m_hasPendingPts = true;
                }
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
    auto& perf = Core::PerfMetrics::Global();
    std::uint32_t decodedThisCall = 0;

    while (true)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const int ret = avcodec_receive_frame(m_videoCodecCtx, m_videoFrame);
        const double recvMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        m_accumVideoDecodeMs += recvMs;

        if (ret == 0)
        {
            ++decodedThisCall;
            perf.videoFramesDecoded.fetch_add(1, std::memory_order_relaxed);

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
                    perf.videoFramesDroppedQueueFull.fetch_add(1, std::memory_order_relaxed);
                }
                m_videoQueue.push_back({ ptsSec, queued });
                perf.videoQueueDepth.store(static_cast<std::uint32_t>(m_videoQueue.size()), std::memory_order_relaxed);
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

    if (decodedThisCall > 0)
    {
        const double perFrameMs = m_accumVideoDecodeMs / static_cast<double>(decodedThisCall);
        for (std::uint32_t i = 0; i < decodedThisCall; ++i)
            perf.RecordVideoDecode(perFrameMs);
        m_accumVideoDecodeMs = 0.0;
    }
}

bool FFmpegDecoder::DemuxOnePacket()
{
    if (!m_fmtCtx || m_demuxEof)
        return false;

    auto& perf = Core::PerfMetrics::Global();
    const auto tRead0 = std::chrono::steady_clock::now();
    const int ret = av_read_frame(m_fmtCtx, m_packet);
    const double readMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tRead0).count();
    perf.RecordDemuxRead(readMs);

    if (ret == AVERROR_EOF)
    {
        m_demuxEof = true;
        return false;
    }
    if (ret < 0)
    {
        m_demuxEof = true;
        return false;
    }

    if (m_packet->stream_index == m_audioStreamIndex && m_audioCodecCtx)
    {
        AVPacket* queued = av_packet_alloc();
        if (queued)
        {
            av_packet_move_ref(queued, m_packet);
            m_audioPktQueue.push_back(queued);
        }
        else
        {
            av_packet_unref(m_packet);
        }
    }
    else if (m_packet->stream_index == m_videoStreamIndex && m_videoCodecCtx)
    {
        perf.videoPacketsRead.fetch_add(1, std::memory_order_relaxed);
        AVPacket* queued = av_packet_alloc();
        if (queued)
        {
            av_packet_move_ref(queued, m_packet);
            m_videoPktQueue.push_back(queued);
        }
        else
        {
            av_packet_unref(m_packet);
        }
    }
    else if (m_packet->stream_index == m_subtitleStreamIndex && m_subCodecCtx)
    {
        AVSubtitle sub{};
        int gotSub = 0;
        const int dec = avcodec_decode_subtitle2(m_subCodecCtx, &sub, &gotSub, m_packet);
        if (dec >= 0 && gotSub)
        {
            AVStream* subStream = m_fmtCtx->streams[m_subtitleStreamIndex];
            const double tb = subStream ? av_q2d(subStream->time_base) : 0.0;
            double basePts = 0.0;
            if (sub.pts != AV_NOPTS_VALUE)
                basePts = static_cast<double>(sub.pts) / static_cast<double>(AV_TIME_BASE);
            else if (m_packet->pts != AV_NOPTS_VALUE && tb > 0.0)
                basePts = static_cast<double>(m_packet->pts) * tb;

            const double startSec = basePts + static_cast<double>(sub.start_display_time) / 1000.0;
            double endSec = startSec + 4.0;
            if (sub.end_display_time > sub.start_display_time && sub.end_display_time < 600000u)
                endSec = basePts + static_cast<double>(sub.end_display_time) / 1000.0;
            else if (m_packet->duration > 0 && tb > 0.0)
                endSec = startSec + static_cast<double>(m_packet->duration) * tb;

            std::string combined;
            for (unsigned r = 0; r < sub.num_rects; ++r)
            {
                const AVSubtitleRect* rect = sub.rects[r];
                if (!rect) continue;
                std::string piece;
                if (rect->type == SUBTITLE_ASS && rect->ass)
                    piece = Core::CleanSubtitleText(Core::ExtractAssPayload(rect->ass));
                else if (rect->type == SUBTITLE_TEXT && rect->text)
                    piece = Core::CleanSubtitleText(rect->text);
                if (!piece.empty())
                {
                    if (!combined.empty()) combined.push_back('\n');
                    combined.append(piece);
                }
            }

            if (!combined.empty())
            {
                if (m_embeddedSubCues.size() >= 64)
                    m_embeddedSubCues.pop_front();
                m_embeddedSubCues.push_back({ startSec, endSec, std::move(combined) });
            }
            avsubtitle_free(&sub);
        }
        av_packet_unref(m_packet);
    }
    else
    {
        av_packet_unref(m_packet);
    }
    return true;
}

bool FFmpegDecoder::FeedNextAudioPacket()
{
    if (!m_audioCodecCtx || m_audioEof)
        return false;

    int demuxGuard = 0;
    while (m_audioPktQueue.empty() && !m_demuxEof && demuxGuard < 128)
    {
        if (m_videoPktQueue.size() >= kMaxVideoPackets)
            break;
        if (!DemuxOnePacket())
            break;
        ++demuxGuard;
    }

    if (!m_audioPktQueue.empty())
    {
        AVPacket* pkt = m_audioPktQueue.front();
        m_audioPktQueue.pop_front();
        avcodec_send_packet(m_audioCodecCtx, pkt);
        av_packet_free(&pkt);
        DrainAudioFrames();
        return true;
    }

    if (m_demuxEof && !m_audioFlushedEof)
    {
        m_audioFlushedEof = true;
        avcodec_send_packet(m_audioCodecCtx, nullptr);
        DrainAudioFrames();
        return true;
    }
    return false;
}

bool FFmpegDecoder::FeedNextVideoPacket()
{
    if (!m_videoCodecCtx || m_videoEof)
        return false;

    int demuxGuard = 0;
    while (m_videoPktQueue.empty() && !m_demuxEof && demuxGuard < 128)
    {
        if (m_audioPktQueue.size() >= kMaxAudioPackets)
            break;
        if (!DemuxOnePacket())
            break;
        ++demuxGuard;
    }

    if (!m_videoPktQueue.empty())
    {
        AVPacket* pkt = m_videoPktQueue.front();
        m_videoPktQueue.pop_front();
        const auto tSend0 = std::chrono::steady_clock::now();
        avcodec_send_packet(m_videoCodecCtx, pkt);
        m_accumVideoDecodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tSend0).count();
        av_packet_free(&pkt);
        DrainVideoFrames();
        return true;
    }

    if (m_demuxEof && !m_videoFlushedEof)
    {
        m_videoFlushedEof = true;
        avcodec_send_packet(m_videoCodecCtx, nullptr);
        DrainVideoFrames();
        return true;
    }
    return false;
}

std::size_t FFmpegDecoder::DecodeFrames(
    float* outL,
    float* outR,
    std::size_t maxFrames,
    bool& outEof,
    double* outFirstSamplePtsSec,
    bool* outHasPts)
{
    outEof = false;
    if (outHasPts)
        *outHasPts = false;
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
            m_hasPendingPts = false;

            DrainAudioFrames();
            while (m_pendingL.empty() && !m_audioEof)
            {
                if (!FeedNextAudioPacket())
                {
                    DrainAudioFrames();
                    if (m_demuxEof && m_audioPktQueue.empty())
                        break;
                }
            }

            if (m_pendingL.empty())
            {
                outEof = m_audioEof || (m_demuxEof && m_audioPktQueue.empty());
                break;
            }
        }

        if (written == 0 && m_hasPendingPts)
        {
            if (outFirstSamplePtsSec)
                *outFirstSamplePtsSec = m_pendingStartPtsSec;
            if (outHasPts)
                *outHasPts = true;
        }

        const std::size_t available = m_pendingL.size() - m_pendingOffset;
        const std::size_t take = std::min(available, maxFrames - written);
        std::memcpy(outL + written, m_pendingL.data() + m_pendingOffset, take * sizeof(float));
        std::memcpy(outR + written, m_pendingR.data() + m_pendingOffset, take * sizeof(float));
        m_pendingOffset += take;
        if (m_hasPendingPts)
            m_pendingStartPtsSec += static_cast<double>(take) / static_cast<double>(kTargetSampleRate);
        written += take;
    }

    return written;
}

bool FFmpegDecoder::PeekNextVideoPts(double& outPtsSec) const noexcept
{
    if (m_videoQueue.empty())
        return false;
    outPtsSec = m_videoQueue.front().ptsSec;
    return true;
}

bool FFmpegDecoder::PumpVideoUntilPts(double targetPtsSec, bool& outEof)
{
    outEof = false;
    if (!m_videoCodecCtx)
    {
        outEof = true;
        return false;
    }

    // Keep decoded video frames buffered slightly ahead of targetPtsSec so frame-threaded
    // decoders (e.g. 9-thread HEVC with B-frame DPB) never fall behind the audio clock!
    constexpr std::size_t kDesiredBufferFrames = 6;
    int guard = 0;
    while (!m_videoEof && m_videoQueue.size() < kMaxQueuedVideoFrames - 1 && guard < 48)
    {
        const bool hasEnoughFuture =
            m_videoQueue.size() >= kDesiredBufferFrames &&
            m_videoQueue.back().ptsSec >= targetPtsSec;
        if (hasEnoughFuture)
            break;

        if (!FeedNextVideoPacket())
        {
            DrainVideoFrames();
            if (m_demuxEof && m_videoPktQueue.empty())
                break;
        }
        ++guard;
    }

    outEof = (m_videoEof || (m_demuxEof && m_videoPktQueue.empty())) && m_videoQueue.empty();
    return !m_videoQueue.empty();
}

bool FFmpegDecoder::PopVideoFrameForPts(
    double masterPtsSec,
    std::vector<std::uint8_t>& reusableRgba,
    std::uint32_t& outWidth,
    std::uint32_t& outHeight)
{
    auto& perf = Core::PerfMetrics::Global();
    if (m_videoQueue.empty())
    {
        perf.videoQueueStarved.fetch_add(1, std::memory_order_relaxed);
        perf.videoQueueDepth.store(0, std::memory_order_relaxed);
        return false;
    }

    AVFrame* chosen = nullptr;
    double chosenPts = 0.0;
    constexpr double kLeadSec = 0.010;

    if (!m_firstVideoEmitted)
    {
        // Always emit the first landed frame immediately after Open/Seek (including forward
        // keyframe seeks or seeking while paused) so video updates without stalling.
        chosen = m_videoQueue.front().frame;
        chosenPts = m_videoQueue.front().ptsSec;
        m_videoQueue.pop_front();
        m_firstVideoEmitted = true;
    }

    while (!m_videoQueue.empty() && m_videoQueue.front().ptsSec <= masterPtsSec + kLeadSec)
    {
        if (chosen)
        {
            av_frame_free(&chosen); // Skipped overdue frame with ZERO sws_scale cost!
            perf.videoFramesDroppedOverdue.fetch_add(1, std::memory_order_relaxed);
        }
        chosen = m_videoQueue.front().frame;
        chosenPts = m_videoQueue.front().ptsSec;
        m_videoQueue.pop_front();
        m_firstVideoEmitted = true;
    }

    perf.videoQueueDepth.store(static_cast<std::uint32_t>(m_videoQueue.size()), std::memory_order_relaxed);
    if (!chosen)
        return false;

    const double lagSec = masterPtsSec - chosenPts;
    perf.RecordAvSyncLag(lagSec * 1000.0);

    // Only engage AVDISCARD_NONREF if video stays genuinely >350ms behind for 8+ consecutive frames
    if (m_videoCodecCtx)
    {
        if (lagSec > 0.35)
        {
            if (++m_consecutiveLateFrames >= 8)
                m_videoCodecCtx->skip_frame = AVDISCARD_NONREF;
        }
        else if (lagSec < 0.08)
        {
            m_consecutiveLateFrames = 0;
            m_videoCodecCtx->skip_frame = AVDISCARD_DEFAULT;
        }
        perf.skipFrameNonRefActive.store(m_videoCodecCtx->skip_frame == AVDISCARD_NONREF, std::memory_order_relaxed);

        const int reqSkipLoop = perf.Mode().skipLoopFilter.load(std::memory_order_relaxed);
        if (reqSkipLoop == 0)
            m_videoCodecCtx->skip_loop_filter = AVDISCARD_DEFAULT;
        else if (reqSkipLoop == 1)
            m_videoCodecCtx->skip_loop_filter = AVDISCARD_NONREF;
        else if (reqSkipLoop == 2)
            m_videoCodecCtx->skip_loop_filter = AVDISCARD_ALL;
    }

    bool ok = false;
    if (EnsureSwsContext(chosen))
    {
        const std::size_t rowBytes = static_cast<std::size_t>(m_videoOutW) * 4u;
        const std::size_t neededBytes = rowBytes * static_cast<std::size_t>(m_videoOutH);
        if (reusableRgba.size() != neededBytes)
            reusableRgba.assign(neededBytes, 0);

        if (!perf.Mode().skipSwsScale.load(std::memory_order_relaxed))
        {
            std::uint8_t* dstData[4] = { reusableRgba.data(), nullptr, nullptr, nullptr };
            int dstLinesize[4] = { static_cast<int>(rowBytes), 0, 0, 0 };
            const auto tSws0 = std::chrono::steady_clock::now();
            sws_scale(
                m_swsCtx,
                chosen->data,
                chosen->linesize,
                0,
                chosen->height,
                dstData,
                dstLinesize);

            const AVColorTransferCharacteristic trc = (chosen->color_trc != AVCOL_TRC_UNSPECIFIED)
                ? chosen->color_trc
                : (m_videoCodecCtx ? m_videoCodecCtx->color_trc : AVCOL_TRC_UNSPECIFIED);
            if (trc == AVCOL_TRC_SMPTE2084)
            {
                const AVColorPrimaries pri = (chosen->color_primaries != AVCOL_PRI_UNSPECIFIED)
                    ? chosen->color_primaries
                    : (m_videoCodecCtx ? m_videoCodecCtx->color_primaries : AVCOL_PRI_UNSPECIFIED);
                ApplyHdr10PqToSdrInPlace(
                    reusableRgba.data(),
                    static_cast<std::size_t>(m_videoOutW) * static_cast<std::size_t>(m_videoOutH),
                    pri == AVCOL_PRI_BT2020);
            }
            const double swsMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tSws0).count();
            perf.RecordSwsScale(swsMs);
        }

        perf.videoFramesConverted.fetch_add(1, std::memory_order_relaxed);
        outWidth = static_cast<std::uint32_t>(m_videoOutW);
        outHeight = static_cast<std::uint32_t>(m_videoOutH);
        ok = true;
    }

    av_frame_free(&chosen);
    return ok;
}
}
