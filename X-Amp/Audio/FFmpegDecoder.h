#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct AVFormatContext;
struct AVCodecContext;
struct AVIOContext;
struct AVPacket;
struct AVFrame;
struct SwrContext;

namespace XAmp::Audio
{
struct TrackMetadata
{
    bool valid = false;
    std::string title;
    std::string artist;
    std::string codec;
    double durationSec = 0.0;
    std::uint32_t sampleRate = 48000;
    std::uint32_t channels = 2;
    std::uint32_t bitrateKbps = 0;
    std::string errorMessage;
};

class FFmpegDecoder
{
public:
    static constexpr int kTargetSampleRate = 48000;

    FFmpegDecoder() = default;
    ~FFmpegDecoder();

    FFmpegDecoder(const FFmpegDecoder&) = delete;
    FFmpegDecoder& operator=(const FFmpegDecoder&) = delete;

    static void LogVersionOnce();
    [[nodiscard]] static TrackMetadata ProbeMetadata(std::string_view utf8Path);

    bool Open(std::string_view utf8Path, std::string* outError = nullptr);
    void Close();

    bool SeekSeconds(double seconds);
    std::size_t DecodeFrames(float* outL, float* outR, std::size_t maxFrames, bool& outEof);

    [[nodiscard]] bool IsOpen() const noexcept { return m_codecCtx != nullptr; }
    [[nodiscard]] const TrackMetadata& Metadata() const noexcept { return m_meta; }

    struct AppFileHandle;

private:
    bool DecodeNextPacketIntoBuffer(bool& outEof);

    AppFileHandle* m_fileHandle = nullptr;
    AVIOContext* m_avioCtx = nullptr;
    AVFormatContext* m_fmtCtx = nullptr;
    AVCodecContext* m_codecCtx = nullptr;
    SwrContext* m_swrCtx = nullptr;
    AVPacket* m_packet = nullptr;
    AVFrame* m_frame = nullptr;
    int m_streamIndex = -1;
    TrackMetadata m_meta{};

    std::vector<float> m_pendingL;
    std::vector<float> m_pendingR;
    std::size_t m_pendingOffset = 0;
    bool m_eofReached = false;
};
}
