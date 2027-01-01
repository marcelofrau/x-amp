#pragma once

#include "Core/Dsp/Analyzer.h"
#include "Core/Dsp/Equalizer.h"
#include "Core/Synth/DemoSynth.h"
#include "FFmpegDecoder.h"
#include "XAudio2Output.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace XAmp::Audio
{
enum class PlaybackState : std::uint8_t
{
    Stopped,
    Playing,
    Paused,
    Error,
};

struct PlaybackSnapshot
{
    PlaybackState state = PlaybackState::Stopped;
    bool isDemo = false;
    bool hasVideo = false;
    std::size_t demoIdx = 0;
    double positionSec = 0.0;
    double durationSec = 0.0;
    std::uint32_t sampleRate = 48000;
    std::uint32_t bitrateKbps = 0;
    std::uint32_t channels = 2;
    std::uint32_t videoWidth = 0;
    std::uint32_t videoHeight = 0;
    std::string codec = "AUD";
    std::string videoCodec;
    std::string title;
    std::string artist;
    std::string path;
    std::string errorMessage;
    std::uint64_t trackEndedSeq = 0;

    // Embedded audio & subtitle streams + live active subtitle line
    std::vector<AudioTrackInfo> audioTracks;
    int activeAudioStreamIndex = -1;
    std::vector<SubtitleTrackInfo> subtitleTracks;
    int activeSubtitleStreamIndex = -1;
    std::string activeExternalSubtitlePath;
    std::string activeSubtitleText;
};

struct VideoFrameSnapshot
{
    std::uint64_t seq = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

class AudioEngine
{
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void Start();
    void Shutdown();

    void LoadDemo(std::size_t demoIdx, bool autoPlay, double startPosSec = 0.0);
    void LoadFile(std::string path, bool autoPlay, double startPosSec = 0.0);
    void Play();
    void Pause();
    void TogglePlayPause();
    void Stop();
    void SeekSeconds(double seconds);

    void SelectAudioStream(int streamIndex);
    void SelectEmbeddedSubtitle(int streamIndex);
    void SelectExternalSubtitle(std::string path);
    void DisableSubtitles();

    void SetVolume(std::uint32_t volume0To100);
    void SetBalance(std::int32_t balanceMinus100To100);
    void SetMuted(bool muted);
    void SetEq(bool enabled, std::size_t presetIdx, float preampDb, const std::array<float, Core::Dsp::kNumEqBands>& bands);

    void OnSuspend();
    void OnResume();

    [[nodiscard]] PlaybackSnapshot Snapshot() const;
    // Zero-copy swap into caller's reusable buffer when a newer video frame is ready!
    bool SwapLatestVideoFrame(std::uint64_t lastSeenSeq, VideoFrameSnapshot& ioFrame);
    // Thread-safe copy of last published RGBA frame for diagnostic /dump endpoint (only runs on demand).
    bool CopyLatestVideoFrameForDump(VideoFrameSnapshot& outFrame) const;

    void UpdateAnalyzerForUi(float deltaSeconds);
    [[nodiscard]] const Core::Dsp::Analyzer& Analyzer() const noexcept { return m_analyzer; }
    [[nodiscard]] Core::Dsp::GraphicEq EqCurvePreview() const;

private:
    enum class CmdKind
    {
        LoadDemo,
        LoadFile,
        Play,
        Pause,
        TogglePlayPause,
        Stop,
        Seek,
        SelectAudioStream,
        SelectEmbeddedSubtitle,
        SelectExternalSubtitle,
        DisableSubtitles,
        SetMix,
        SetEq,
        Suspend,
        Resume,
        Shutdown,
    };

    struct Command
    {
        CmdKind kind = CmdKind::Stop;
        std::size_t demoIdx = 0;
        int streamIndex = -1;
        std::string path;
        bool flag = false;
        double seconds = 0.0;
        std::uint32_t volume = 82;
        std::int32_t balance = 0;
        std::size_t eqPreset = 0;
        float eqPreamp = 0.0f;
        std::array<float, Core::Dsp::kNumEqBands> eqBands{};
    };

    void PushCommand(Command cmd);
    void WorkerMain();
    void HandleCommand(const Command& cmd);
    [[nodiscard]] double CurrentPositionSec() const;
    void PublishSnapshot();
    void PublishVideoFrame(std::vector<std::uint8_t>& convertedRgba, std::uint32_t width, std::uint32_t height);
    void ClearPublishedVideoFrame();
    void PumpVideoFrameAtCurrentPos();

    XAudio2Output m_output;
    FFmpegDecoder m_decoder;
    Core::Synth::FmSynth m_demoSynth{ 0, Core::Dsp::kOutputSampleRate };
    Core::Dsp::GraphicEq m_eq{ Core::Dsp::kOutputSampleRate };
    Core::Dsp::OutputGainRamp m_gainRamp{ Core::Dsp::kOutputSampleRate };
    Core::Dsp::Analyzer m_analyzer{ Core::Dsp::kOutputSampleRate };

    std::thread m_worker;
    mutable std::mutex m_cmdMutex;
    std::condition_variable m_cmdCv;
    std::deque<Command> m_commands;
    std::atomic<bool> m_stopRequested{ false };

    mutable std::mutex m_stateMutex;
    PlaybackSnapshot m_published{};
    Core::Dsp::TrackerLiveOverride m_publishedTracker{};

    mutable std::mutex m_videoMutex;
    VideoFrameSnapshot m_publishedVideo{};
    VideoFrameSnapshot m_lastDumpVideo{};
    std::vector<std::uint8_t> m_workerRgbaScratch;

    // Worker-owned playback state
    PlaybackState m_state = PlaybackState::Stopped;
    bool m_isDemo = false;
    bool m_hasAudioStream = false;
    bool m_hasVideoStream = false;
    std::size_t m_demoIdx = 0;
    bool m_hasSource = false;
    bool m_wasPlayingBeforeSuspend = false;
    bool m_audioClockAnchored = false;
    double m_durationSec = 0.0;
    double m_seekBaseSec = 0.0;
    std::chrono::steady_clock::time_point m_videoClockStart{};
    std::uint64_t m_samplesPlayedAtBase = 0;
    std::uint64_t m_decodedFramesSinceSeek = 0;
    std::uint32_t m_sampleRate = 48000;
    std::uint32_t m_bitrateKbps = 0;
    std::uint32_t m_channels = 2;
    std::uint32_t m_videoWidth = 0;
    std::uint32_t m_videoHeight = 0;
    std::string m_codec = "AUD";
    std::string m_videoCodec;
    std::string m_title;
    std::string m_artist;
    std::string m_path;
    std::string m_error;
    std::uint64_t m_trackEndedSeq = 0;
    std::vector<Core::SubtitleCue> m_externalSubCues;
    std::string m_activeExternalSubPath;

    std::uint32_t m_volume = 82;
    std::int32_t m_balance = 0;
    bool m_muted = false;
};
}
