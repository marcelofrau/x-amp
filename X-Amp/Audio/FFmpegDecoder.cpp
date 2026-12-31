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
#include <libavutil/version.h>
#include <libswresample/swresample.h>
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
constexpr int kAvioBufferSize = 32768;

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

void FillMetadataFromContext(
    AVFormatContext* fmtCtx,
    AVStream* stream,
    const AVCodec* codec,
    std::string_view path,
    TrackMetadata& meta)
{
    meta.valid = true;
    meta.codec = Core::BadgeForFormat(path);
    if (meta.codec == "AUD" && codec && codec->name)
        meta.codec = UpperBadge(codec->name);

    if (fmtCtx->duration > 0 && fmtCtx->duration != AV_NOPTS_VALUE)
        meta.durationSec = static_cast<double>(fmtCtx->duration) / static_cast<double>(AV_TIME_BASE);
    else if (stream && stream->duration > 0 && stream->duration != AV_NOPTS_VALUE)
        meta.durationSec = static_cast<double>(stream->duration) * av_q2d(stream->time_base);

    if (stream && stream->codecpar)
    {
        if (stream->codecpar->sample_rate > 0)
            meta.sampleRate = static_cast<std::uint32_t>(stream->codecpar->sample_rate);
        if (stream->codecpar->ch_layout.nb_channels > 0)
            meta.channels = static_cast<std::uint32_t>(stream->codecpar->ch_layout.nb_channels);
        if (stream->codecpar->bit_rate > 0)
            meta.bitrateKbps = static_cast<std::uint32_t>(stream->codecpar->bit_rate / 1000);
    }
    if (meta.bitrateKbps == 0 && fmtCtx->bit_rate > 0)
        meta.bitrateKbps = static_cast<std::uint32_t>(fmtCtx->bit_rate / 1000);

    const auto readTag = [&](const char* key) -> std::string {
        if (AVDictionaryEntry* e = av_dict_get(fmtCtx->metadata, key, nullptr, 0))
            if (e->value && *e->value) return e->value;
        if (stream && stream->metadata)
        {
            if (AVDictionaryEntry* e = av_dict_get(stream->metadata, key, nullptr, 0))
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
            " swresample=" + std::to_string(swresample_version()) + ")");
    }
}

TrackMetadata FFmpegDecoder::ProbeMetadata(std::string_view utf8Path)
{
    LogVersionOnce();
    TrackMetadata meta{};

    FFmpegDecoder probe;
    std::string err;
    if (!probe.Open(utf8Path, &err))
    {
        meta.valid = false;
        meta.errorMessage = err;
        return meta;
    }
    meta = probe.Metadata();
    probe.Close();
    return meta;
}

bool FFmpegDecoder::Open(std::string_view utf8Path, std::string* outError)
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

    const AVCodec* decoder = nullptr;
    m_streamIndex = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (m_streamIndex < 0 || !decoder)
    {
        const std::string err = "No supported audio stream found";
        Close();
        if (outError) *outError = err;
        return false;
    }

    AVStream* stream = m_fmtCtx->streams[m_streamIndex];
    m_codecCtx = avcodec_alloc_context3(decoder);
    if (!m_codecCtx)
    {
        Close();
        if (outError) *outError = "avcodec_alloc_context3 failed";
        return false;
    }

    ret = avcodec_parameters_to_context(m_codecCtx, stream->codecpar);
    if (ret < 0)
    {
        const std::string err = "Codec params failed: " + AvErrorString(ret);
        Close();
        if (outError) *outError = err;
        return false;
    }

    ret = avcodec_open2(m_codecCtx, decoder, nullptr);
    if (ret < 0)
    {
        const std::string err = "Codec open failed: " + AvErrorString(ret);
        Close();
        if (outError) *outError = err;
        return false;
    }

    AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_STEREO;
    AVChannelLayout inLayout{};
    if (m_codecCtx->ch_layout.nb_channels > 0)
        av_channel_layout_copy(&inLayout, &m_codecCtx->ch_layout);
    else
        av_channel_layout_default(&inLayout, 2);

    ret = swr_alloc_set_opts2(
        &m_swrCtx,
        &outLayout,
        AV_SAMPLE_FMT_FLTP,
        kTargetSampleRate,
        &inLayout,
        m_codecCtx->sample_fmt,
        m_codecCtx->sample_rate > 0 ? m_codecCtx->sample_rate : kTargetSampleRate,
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

    m_packet = av_packet_alloc();
    m_frame = av_frame_alloc();
    if (!m_packet || !m_frame)
    {
        Close();
        if (outError) *outError = "Failed to allocate AVPacket/AVFrame";
        return false;
    }

    m_meta = {};
    FillMetadataFromContext(m_fmtCtx, stream, decoder, utf8Path, m_meta);
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_eofReached = false;
    return true;
}

void FFmpegDecoder::Close()
{
    if (m_frame) av_frame_free(&m_frame);
    if (m_packet) av_packet_free(&m_packet);
    if (m_swrCtx) swr_free(&m_swrCtx);
    if (m_codecCtx) avcodec_free_context(&m_codecCtx);
    if (m_fmtCtx) avformat_close_input(&m_fmtCtx);
    if (m_avioCtx)
    {
        av_freep(&m_avioCtx->buffer);
        avio_context_free(&m_avioCtx);
    }
    delete m_fileHandle;
    m_fileHandle = nullptr;
    m_streamIndex = -1;
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_eofReached = false;
}

bool FFmpegDecoder::SeekSeconds(double seconds)
{
    if (!m_fmtCtx || !m_codecCtx || m_streamIndex < 0)
        return false;

    const double clamped = std::max(0.0, seconds);
    const std::int64_t targetTs = static_cast<std::int64_t>(clamped * static_cast<double>(AV_TIME_BASE));
    const int ret = avformat_seek_file(m_fmtCtx, -1, INT64_MIN, targetTs, targetTs, 0);
    if (ret < 0)
        return false;

    avcodec_flush_buffers(m_codecCtx);
    m_pendingL.clear();
    m_pendingR.clear();
    m_pendingOffset = 0;
    m_eofReached = false;
    return true;
}

bool FFmpegDecoder::DecodeNextPacketIntoBuffer(bool& outEof)
{
    outEof = false;
    if (!m_fmtCtx || !m_codecCtx || !m_swrCtx)
    {
        outEof = true;
        return false;
    }

    while (true)
    {
        int ret = avcodec_receive_frame(m_codecCtx, m_frame);
        if (ret == 0)
        {
            const int maxOut = swr_get_out_samples(m_swrCtx, m_frame->nb_samples) + 32;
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
                const_cast<const std::uint8_t**>(m_frame->extended_data),
                m_frame->nb_samples);
            av_frame_unref(m_frame);

            if (converted > 0)
            {
                m_pendingL.resize(oldSize + static_cast<std::size_t>(converted));
                m_pendingR.resize(oldSize + static_cast<std::size_t>(converted));
                return true;
            }
            m_pendingL.resize(oldSize);
            m_pendingR.resize(oldSize);
            continue;
        }

        if (ret == AVERROR_EOF)
        {
            m_eofReached = true;
            outEof = true;
            return false;
        }

        if (ret != AVERROR(EAGAIN))
        {
            m_eofReached = true;
            outEof = true;
            return false;
        }

        if (m_eofReached)
        {
            outEof = true;
            return false;
        }

        while (true)
        {
            ret = av_read_frame(m_fmtCtx, m_packet);
            if (ret == AVERROR_EOF)
            {
                avcodec_send_packet(m_codecCtx, nullptr);
                break;
            }
            if (ret < 0)
            {
                m_eofReached = true;
                outEof = true;
                return false;
            }
            if (m_packet->stream_index == m_streamIndex)
            {
                avcodec_send_packet(m_codecCtx, m_packet);
                av_packet_unref(m_packet);
                break;
            }
            av_packet_unref(m_packet);
        }
    }
}

std::size_t FFmpegDecoder::DecodeFrames(float* outL, float* outR, std::size_t maxFrames, bool& outEof)
{
    outEof = false;
    std::size_t written = 0;

    while (written < maxFrames)
    {
        if (m_pendingOffset >= m_pendingL.size())
        {
            m_pendingL.clear();
            m_pendingR.clear();
            m_pendingOffset = 0;
            bool eof = false;
            if (!DecodeNextPacketIntoBuffer(eof))
            {
                outEof = eof;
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
}
