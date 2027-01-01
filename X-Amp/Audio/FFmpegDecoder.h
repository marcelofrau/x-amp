#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

struct AVFormatContext;
struct AVCodecContext;
struct AVIOContext;
struct AVPacket;
struct AVFrame;
struct SwrContext;
struct SwsContext;

namespace XAmp::Audio
{
struct TrackMetadata
{
    bool valid = false;
    bool hasAudio = false;
    bool hasVideo = false;
    std::string title;
    std::string artist;
    std::string codec;
    std::string videoCodec;
    double durationSec = 0.0;
    std::uint32_t sampleRate = 48000;
    std::uint32_t channels = 2;
    std::uint32_t bitrateKbps = 0;
    std::uint32_t videoWidth = 0;
    std::uint32_t videoHeight = 0;
    std::string errorMessage;
};

class FFmpegDecoder
{
public:
    static constexpr int kTargetSampleRate = 48000;
    static constexpr int kMaxVideoWidth = 1280;
    static constexpr int kMaxVideoHeight = 720;
    static constexpr std::size_t kMaxQueuedVideoFrames = 12;

    FFmpegDecoder() = default;
    ~FFmpegDecoder();

    FFmpegDecoder(const FFmpegDecoder&) = delete;
    FFmpegDecoder& operator=(const FFmpegDecoder&) = delete;

    static void LogVersionOnce();
    [[nodiscard]] static TrackMetadata ProbeMetadata(std::string_view utf8Path);

    bool Open(std::string_view utf8Path, std::string* outError = nullptr, bool openVideoDecoder = true);
    void Close();

    bool SeekSeconds(double seconds);
    std::size_t DecodeFrames(float* outL, float* outR, std::size_t maxFrames, bool& outEof);

    // Pumps packets until at least one raw video frame is buffered (for initial/seek preview or silent video).
    bool PumpVideoUntilPts(double targetPtsSec, bool& outEof);

    // Discards overdue raw AVFrames without running swscale, then converts ONLY the single winning frame
    // into the caller-reused RGBA buffer (zero per-frame heap allocations!).
    bool PopVideoFrameForPts(
        double masterPtsSec,
        std::vector<std::uint8_t>& reusableRgba,
        std::uint32_t& outWidth,
        std::uint32_t& outHeight);

    [[nodiscard]] bool IsOpen() const noexcept { return m_audioCodecCtx != nullptr || m_videoCodecCtx != nullptr; }
    [[nodiscard]] bool HasAudio() const noexcept { return m_audioCodecCtx != nullptr; }
    [[nodiscard]] bool HasVideo() const noexcept { return m_videoCodecCtx != nullptr; }
    [[nodiscard]] const TrackMetadata& Metadata() const noexcept { return m_meta; }

    struct AppFileHandle;

private:
    struct QueuedRawVideoFrame
    {
        double ptsSec = 0.0;
        AVFrame* frame = nullptr;
    };

    bool ReadAndDispatchOnePacket();
    void DrainAudioFrames();
    void DrainVideoFrames();
    void ClearVideoQueue();
    bool EnsureSwsContext(int srcW, int srcH, int srcPixFmt);

    AppFileHandle* m_fileHandle = nullptr;
    AVIOContext* m_avioCtx = nullptr;
    AVFormatContext* m_fmtCtx = nullptr;

    AVCodecContext* m_audioCodecCtx = nullptr;
    SwrContext* m_swrCtx = nullptr;
    int m_audioStreamIndex = -1;

    AVCodecContext* m_videoCodecCtx = nullptr;
    SwsContext* m_swsCtx = nullptr;
    int m_videoStreamIndex = -1;
    int m_swsSrcW = 0;
    int m_swsSrcH = 0;
    int m_swsSrcFmt = -1;
    int m_videoOutW = 0;
    int m_videoOutH = 0;

    AVPacket* m_packet = nullptr;
    AVFrame* m_audioFrame = nullptr;
    AVFrame* m_videoFrame = nullptr;
    TrackMetadata m_meta{};

    std::vector<float> m_pendingL;
    std::vector<float> m_pendingR;
    std::size_t m_pendingOffset = 0;

    std::deque<QueuedRawVideoFrame> m_videoQueue;
    double m_lastVideoPtsSec = 0.0;
    bool m_firstVideoEmitted = false;
    bool m_demuxEof = false;
    bool m_audioEof = false;
    bool m_videoEof = false;
};
}
