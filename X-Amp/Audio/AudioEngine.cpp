#include "AudioEngine.h"
#include "Platform/Logger.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace XAmp::Audio
{
AudioEngine::AudioEngine()
{
    m_gainRamp.SetTarget(m_volume, m_balance, m_muted);
    m_gainRamp.SnapToTarget();
}

AudioEngine::~AudioEngine()
{
    Shutdown();
}

void AudioEngine::Start()
{
    if (m_worker.joinable())
        return;
    m_stopRequested.store(false, std::memory_order_release);
    m_worker = std::thread(&AudioEngine::WorkerMain, this);
}

void AudioEngine::Shutdown()
{
    if (!m_worker.joinable())
        return;
    m_stopRequested.store(true, std::memory_order_release);
    PushCommand({ .kind = CmdKind::Shutdown });
    m_worker.join();
}

void AudioEngine::PushCommand(Command cmd)
{
    {
        std::lock_guard lock(m_cmdMutex);
        m_commands.push_back(std::move(cmd));
    }
    m_cmdCv.notify_one();
}

void AudioEngine::LoadDemo(std::size_t demoIdx, bool autoPlay, double startPosSec)
{
    Command cmd;
    cmd.kind = CmdKind::LoadDemo;
    cmd.demoIdx = demoIdx;
    cmd.flag = autoPlay;
    cmd.seconds = startPosSec;
    PushCommand(std::move(cmd));
}

void AudioEngine::LoadFile(std::string path, bool autoPlay, double startPosSec)
{
    Command cmd;
    cmd.kind = CmdKind::LoadFile;
    cmd.path = std::move(path);
    cmd.flag = autoPlay;
    cmd.seconds = startPosSec;
    PushCommand(std::move(cmd));
}

void AudioEngine::Play() { PushCommand({ .kind = CmdKind::Play }); }
void AudioEngine::Pause() { PushCommand({ .kind = CmdKind::Pause }); }
void AudioEngine::TogglePlayPause() { PushCommand({ .kind = CmdKind::TogglePlayPause }); }
void AudioEngine::Stop() { PushCommand({ .kind = CmdKind::Stop }); }

void AudioEngine::SeekSeconds(double seconds)
{
    Command cmd;
    cmd.kind = CmdKind::Seek;
    cmd.seconds = seconds;
    PushCommand(std::move(cmd));
}

void AudioEngine::SetVolume(std::uint32_t volume0To100)
{
    m_volume = std::clamp(volume0To100, 0u, 100u);
    Command cmd;
    cmd.kind = CmdKind::SetMix;
    cmd.volume = m_volume;
    cmd.balance = m_balance;
    cmd.flag = m_muted;
    PushCommand(std::move(cmd));
}

void AudioEngine::SetBalance(std::int32_t balanceMinus100To100)
{
    m_balance = std::clamp(balanceMinus100To100, -100, 100);
    Command cmd;
    cmd.kind = CmdKind::SetMix;
    cmd.volume = m_volume;
    cmd.balance = m_balance;
    cmd.flag = m_muted;
    PushCommand(std::move(cmd));
}

void AudioEngine::SetMuted(bool muted)
{
    m_muted = muted;
    Command cmd;
    cmd.kind = CmdKind::SetMix;
    cmd.volume = m_volume;
    cmd.balance = m_balance;
    cmd.flag = m_muted;
    PushCommand(std::move(cmd));
}

void AudioEngine::SetEq(
    bool enabled,
    std::size_t presetIdx,
    float preampDb,
    const std::array<float, Core::Dsp::kNumEqBands>& bands)
{
    Command cmd;
    cmd.kind = CmdKind::SetEq;
    cmd.flag = enabled;
    cmd.eqPreset = presetIdx;
    cmd.eqPreamp = preampDb;
    cmd.eqBands = bands;
    PushCommand(std::move(cmd));
}

void AudioEngine::OnSuspend() { PushCommand({ .kind = CmdKind::Suspend }); }
void AudioEngine::OnResume() { PushCommand({ .kind = CmdKind::Resume }); }

PlaybackSnapshot AudioEngine::Snapshot() const
{
    std::lock_guard lock(m_stateMutex);
    return m_published;
}

bool AudioEngine::SwapLatestVideoFrame(std::uint64_t lastSeenSeq, VideoFrameSnapshot& ioFrame)
{
    std::lock_guard lock(m_videoMutex);
    if (m_publishedVideo.seq == lastSeenSeq)
        return false;
    ioFrame.seq = m_publishedVideo.seq;
    ioFrame.width = m_publishedVideo.width;
    ioFrame.height = m_publishedVideo.height;
    ioFrame.rgba.swap(m_publishedVideo.rgba);
    return true;
}

Core::Dsp::GraphicEq AudioEngine::EqCurvePreview() const
{
    std::lock_guard lock(m_stateMutex);
    return m_eq;
}

void AudioEngine::UpdateAnalyzerForUi(float deltaSeconds)
{
    bool playing = false;
    bool isVideo = false;
    Core::Dsp::TrackerLiveOverride tracker{};
    {
        std::lock_guard lock(m_stateMutex);
        playing = (m_published.state == PlaybackState::Playing);
        isVideo = m_published.hasVideo;
        tracker = m_publishedTracker;
    }
    // Skip FFT/VU/analyzer CPU work completely during video playback!
    if (isVideo)
        return;
    m_analyzer.Update(deltaSeconds, playing, tracker.valid ? &tracker : nullptr);
}

double AudioEngine::CurrentPositionSec() const
{
    double pos = m_seekBaseSec;
    if (!m_hasSource)
        return 0.0;

    if (m_isDemo || m_hasAudioStream)
    {
        if (m_output.IsInitialized())
        {
            const std::uint64_t played = m_output.SamplesPlayed();
            const std::uint64_t deltaSamples = played >= m_samplesPlayedAtBase ? (played - m_samplesPlayedAtBase) : 0;
            pos = m_seekBaseSec + static_cast<double>(deltaSamples) / static_cast<double>(XAudio2Output::kSampleRate);
        }
        else
        {
            pos = m_seekBaseSec + static_cast<double>(m_decodedFramesSinceSeek) / static_cast<double>(XAudio2Output::kSampleRate);
        }
    }
    else if (m_hasVideoStream)
    {
        if (m_state == PlaybackState::Playing)
        {
            const auto now = std::chrono::steady_clock::now();
            pos = m_seekBaseSec + std::chrono::duration<double>(now - m_videoClockStart).count();
        }
    }

    if (m_durationSec > 0.0)
        pos = std::clamp(pos, 0.0, m_durationSec);
    return pos;
}

void AudioEngine::PublishVideoFrame(std::vector<std::uint8_t>& convertedRgba, std::uint32_t width, std::uint32_t height)
{
    std::lock_guard lock(m_videoMutex);
    m_publishedVideo.width = width;
    m_publishedVideo.height = height;
    m_publishedVideo.rgba.swap(convertedRgba);
    ++m_publishedVideo.seq;
}

void AudioEngine::ClearPublishedVideoFrame()
{
    std::lock_guard lock(m_videoMutex);
    if (m_publishedVideo.width != 0 || m_publishedVideo.height != 0 || !m_publishedVideo.rgba.empty())
    {
        m_publishedVideo.width = 0;
        m_publishedVideo.height = 0;
        m_publishedVideo.rgba.clear();
        ++m_publishedVideo.seq;
    }
}

void AudioEngine::PumpVideoFrameAtCurrentPos()
{
    if (!m_hasVideoStream || m_isDemo)
        return;

    const double pos = CurrentPositionSec();
    bool unusedEof = false;
    m_decoder.PumpVideoUntilPts(pos, unusedEof);
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    if (m_decoder.PopVideoFrameForPts(pos, m_workerRgbaScratch, w, h))
        PublishVideoFrame(m_workerRgbaScratch, w, h);
}

void AudioEngine::PublishSnapshot()
{
    const double pos = CurrentPositionSec();

    std::lock_guard lock(m_stateMutex);
    m_published.state = m_state;
    m_published.isDemo = m_isDemo;
    m_published.hasVideo = m_hasVideoStream;
    m_published.demoIdx = m_demoIdx;
    m_published.positionSec = pos;
    m_published.durationSec = m_durationSec;
    m_published.sampleRate = m_sampleRate;
    m_published.bitrateKbps = m_bitrateKbps;
    m_published.channels = m_channels;
    m_published.videoWidth = m_videoWidth;
    m_published.videoHeight = m_videoHeight;
    m_published.codec = m_codec;
    m_published.videoCodec = m_videoCodec;
    m_published.title = m_title;
    m_published.artist = m_artist;
    m_published.path = m_path;
    m_published.errorMessage = m_error;
    m_published.trackEndedSeq = m_trackEndedSeq;

    if (m_isDemo && m_hasSource)
        m_publishedTracker = m_demoSynth.Snapshot();
    else
        m_publishedTracker.valid = false;
}

void AudioEngine::HandleCommand(const Command& cmd)
{
    switch (cmd.kind)
    {
    case CmdKind::LoadDemo:
    {
        m_output.Flush();
        m_decoder.Close();
        ClearPublishedVideoFrame();
        m_eq.ResetFilterStates();
        m_analyzer.Clear();

        const auto demos = Core::Synth::DemoSongs();
        m_demoIdx = cmd.demoIdx % demos.size();
        const auto& song = demos[m_demoIdx];
        m_demoSynth.Reset(m_demoIdx);
        if (cmd.seconds > 0.0)
            m_demoSynth.SeekSeconds(cmd.seconds);

        m_isDemo = true;
        m_hasAudioStream = true;
        m_hasVideoStream = false;
        m_hasSource = true;
        m_durationSec = song.durationSec;
        m_seekBaseSec = std::clamp(cmd.seconds, 0.0, m_durationSec);
        m_samplesPlayedAtBase = m_output.SamplesPlayed();
        m_decodedFramesSinceSeek = 0;
        m_sampleRate = XAudio2Output::kSampleRate;
        m_bitrateKbps = 1411;
        m_channels = 2;
        m_videoWidth = 0;
        m_videoHeight = 0;
        m_codec = song.formatTag;
        m_videoCodec.clear();
        m_title = song.title;
        m_artist = song.artist;
        m_path = "demo://" + std::to_string(m_demoIdx);
        m_error.clear();

        m_state = cmd.flag ? PlaybackState::Playing : PlaybackState::Paused;
        if (m_state == PlaybackState::Playing)
            m_output.Start();

        Platform::Logger::Info("audio", "loaded demo #" + std::to_string(m_demoIdx) + " \"" + m_title + "\"");
        PublishSnapshot();
        break;
    }

    case CmdKind::LoadFile:
    {
        m_output.Flush();
        m_decoder.Close();
        ClearPublishedVideoFrame();
        m_eq.ResetFilterStates();
        m_analyzer.Clear();

        std::string err;
        if (!m_decoder.Open(cmd.path, &err, true))
        {
            m_isDemo = false;
            m_hasAudioStream = false;
            m_hasVideoStream = false;
            m_hasSource = false;
            m_videoWidth = 0;
            m_videoHeight = 0;
            m_videoCodec.clear();
            m_state = PlaybackState::Error;
            m_path = cmd.path;
            m_error = err;
            Platform::Logger::Error("audio", "open failed for \"" + cmd.path + "\": " + err);
            PublishSnapshot();
            break;
        }

        const auto& meta = m_decoder.Metadata();
        m_isDemo = false;
        m_hasAudioStream = m_decoder.HasAudio();
        m_hasVideoStream = m_decoder.HasVideo();
        m_hasSource = true;
        m_durationSec = meta.durationSec;
        m_sampleRate = meta.sampleRate;
        m_bitrateKbps = meta.bitrateKbps;
        m_channels = meta.channels;
        m_videoWidth = meta.videoWidth;
        m_videoHeight = meta.videoHeight;
        m_codec = meta.codec;
        m_videoCodec = meta.videoCodec;
        m_title = meta.title;
        m_artist = meta.artist;
        m_path = cmd.path;
        m_error.clear();

        if (cmd.seconds > 0.0)
            m_decoder.SeekSeconds(cmd.seconds);

        m_seekBaseSec = std::max(0.0, cmd.seconds);
        m_videoClockStart = std::chrono::steady_clock::now();
        m_samplesPlayedAtBase = m_output.SamplesPlayed();
        m_decodedFramesSinceSeek = 0;

        // Decode first video frame immediately so even a paused video renders cleanly
        if (m_hasVideoStream)
            PumpVideoFrameAtCurrentPos();

        m_state = cmd.flag ? PlaybackState::Playing : PlaybackState::Paused;
        if (m_state == PlaybackState::Playing && m_hasAudioStream)
            m_output.Start();

        Platform::Logger::Info(
            "audio",
            "loaded file \"" + cmd.path + "\" codec=" + m_codec +
            (m_hasVideoStream ? (" video=" + m_videoCodec + " " + std::to_string(m_videoWidth) + "x" + std::to_string(m_videoHeight)) : "") +
            " sr=" + std::to_string(m_sampleRate) + " bitrate=" + std::to_string(m_bitrateKbps) + "kbps");
        PublishSnapshot();
        break;
    }

    case CmdKind::Play:
        if (m_hasSource)
        {
            if (m_hasVideoStream && !m_hasAudioStream && m_state != PlaybackState::Playing)
                m_videoClockStart = std::chrono::steady_clock::now();
            m_state = PlaybackState::Playing;
            if (m_isDemo || m_hasAudioStream)
                m_output.Start();
            PublishSnapshot();
        }
        break;

    case CmdKind::Pause:
        if (m_state == PlaybackState::Playing)
        {
            if (m_hasVideoStream && !m_hasAudioStream)
                m_seekBaseSec = CurrentPositionSec();
            if (m_isDemo || m_hasAudioStream)
                m_output.Pause();
            m_state = PlaybackState::Paused;
            PublishSnapshot();
        }
        break;

    case CmdKind::TogglePlayPause:
        if (m_state == PlaybackState::Playing)
        {
            if (m_hasVideoStream && !m_hasAudioStream)
                m_seekBaseSec = CurrentPositionSec();
            if (m_isDemo || m_hasAudioStream)
                m_output.Pause();
            m_state = PlaybackState::Paused;
        }
        else if (m_hasSource)
        {
            if (m_hasVideoStream && !m_hasAudioStream)
                m_videoClockStart = std::chrono::steady_clock::now();
            m_state = PlaybackState::Playing;
            if (m_isDemo || m_hasAudioStream)
                m_output.Start();
        }
        PublishSnapshot();
        break;

    case CmdKind::Stop:
        m_output.Flush();
        m_eq.ResetFilterStates();
        m_analyzer.Clear();
        if (m_hasSource)
        {
            if (m_isDemo)
                m_demoSynth.SeekSeconds(0.0);
            else
                m_decoder.SeekSeconds(0.0);
        }
        m_seekBaseSec = 0.0;
        m_videoClockStart = std::chrono::steady_clock::now();
        m_samplesPlayedAtBase = m_output.SamplesPlayed();
        m_decodedFramesSinceSeek = 0;
        m_state = PlaybackState::Stopped;
        if (m_hasVideoStream)
            PumpVideoFrameAtCurrentPos();
        PublishSnapshot();
        break;

    case CmdKind::Seek:
        if (m_hasSource)
        {
            const double target = m_durationSec > 0.0
                ? std::clamp(cmd.seconds, 0.0, std::max(0.0, m_durationSec - 0.1))
                : std::max(0.0, cmd.seconds);
            const bool wasPlaying = (m_state == PlaybackState::Playing);
            m_output.Flush();
            m_eq.ResetFilterStates();
            if (m_isDemo)
                m_demoSynth.SeekSeconds(target);
            else
                m_decoder.SeekSeconds(target);
            m_seekBaseSec = target;
            m_videoClockStart = std::chrono::steady_clock::now();
            m_samplesPlayedAtBase = m_output.SamplesPlayed();
            m_decodedFramesSinceSeek = 0;
            if (m_hasVideoStream)
                PumpVideoFrameAtCurrentPos();
            if (wasPlaying && (m_isDemo || m_hasAudioStream))
                m_output.Start();
            PublishSnapshot();
        }
        break;

    case CmdKind::SetMix:
        m_gainRamp.SetTarget(cmd.volume, cmd.balance, cmd.flag);
        break;

    case CmdKind::SetEq:
        {
            std::lock_guard lock(m_stateMutex);
            m_eq.SetAll(cmd.flag, cmd.eqPreset, cmd.eqPreamp, cmd.eqBands);
            m_eq.Recompute();
        }
        break;

    case CmdKind::Suspend:
        m_wasPlayingBeforeSuspend = (m_state == PlaybackState::Playing);
        if (m_wasPlayingBeforeSuspend)
        {
            if (m_hasVideoStream && !m_hasAudioStream)
                m_seekBaseSec = CurrentPositionSec();
            if (m_isDemo || m_hasAudioStream)
                m_output.Pause();
            m_state = PlaybackState::Paused;
            PublishSnapshot();
        }
        break;

    case CmdKind::Resume:
        if (m_wasPlayingBeforeSuspend && m_hasSource)
        {
            m_wasPlayingBeforeSuspend = false;
            if (m_hasVideoStream && !m_hasAudioStream)
                m_videoClockStart = std::chrono::steady_clock::now();
            m_state = PlaybackState::Playing;
            if (m_isDemo || m_hasAudioStream)
                m_output.Start();
            PublishSnapshot();
        }
        break;

    case CmdKind::Shutdown:
        break;
    }
}

void AudioEngine::WorkerMain()
{
    m_output.Initialize();

    std::array<float, XAudio2Output::kFramesPerBuffer> bufL{};
    std::array<float, XAudio2Output::kFramesPerBuffer> bufR{};
    std::array<float, XAudio2Output::kFramesPerBuffer * 2> interleaved{};

    while (!m_stopRequested.load(std::memory_order_acquire))
    {
        // Drain pending commands
        while (true)
        {
            Command cmd;
            {
                std::lock_guard lock(m_cmdMutex);
                if (m_commands.empty())
                    break;
                cmd = std::move(m_commands.front());
                m_commands.pop_front();
            }
            if (cmd.kind == CmdKind::Shutdown)
                break;
            HandleCommand(cmd);
        }

        if (m_stopRequested.load(std::memory_order_acquire))
            break;

        if (m_output.ConsumeDeviceLostFlag())
        {
            Platform::Logger::Warn("audio", "XAudio2 device lost; reinitializing output");
            const double resumePos = Snapshot().positionSec;
            const bool resumePlay = (m_state == PlaybackState::Playing);
            m_output.Shutdown();
            if (m_output.Initialize() && m_hasSource)
            {
                m_seekBaseSec = resumePos;
                m_samplesPlayedAtBase = m_output.SamplesPlayed();
                if (resumePlay && (m_isDemo || m_hasAudioStream))
                    m_output.Start();
            }
        }

        if (m_state != PlaybackState::Playing || !m_hasSource)
        {
            std::unique_lock lock(m_cmdMutex);
            m_cmdCv.wait_for(lock, std::chrono::milliseconds(15), [this] {
                return !m_commands.empty() || m_stopRequested.load(std::memory_order_acquire);
            });
            continue;
        }

        // Silent video-only file (no audio stream)
        if (!m_isDemo && m_hasVideoStream && !m_hasAudioStream)
        {
            const double pos = CurrentPositionSec();
            bool videoEof = false;
            m_decoder.PumpVideoUntilPts(pos, videoEof);
            std::uint32_t w = 0;
            std::uint32_t h = 0;
            if (m_decoder.PopVideoFrameForPts(pos, m_workerRgbaScratch, w, h))
                PublishVideoFrame(m_workerRgbaScratch, w, h);

            if (videoEof && (m_durationSec <= 0.0 || pos >= m_durationSec - 0.05))
            {
                m_state = PlaybackState::Stopped;
                ++m_trackEndedSeq;
                PublishSnapshot();
            }
            else
            {
                PublishSnapshot();
                std::unique_lock lock(m_cmdMutex);
                m_cmdCv.wait_for(lock, std::chrono::milliseconds(6), [this] {
                    return !m_commands.empty() || m_stopRequested.load(std::memory_order_acquire);
                });
            }
            continue;
        }

        if (!m_output.IsInitialized())
        {
            std::unique_lock lock(m_cmdMutex);
            m_cmdCv.wait_for(lock, std::chrono::milliseconds(15), [this] {
                return !m_commands.empty() || m_stopRequested.load(std::memory_order_acquire);
            });
            continue;
        }

        // Keep 12 buffers (120 ms) queued for rock-solid audio even during heavy video keyframes.
        bool trackEnded = false;
        while (m_output.QueuedBuffers() < 12 && !m_stopRequested.load(std::memory_order_acquire))
        {
            std::size_t produced = 0;
            bool eof = false;

            if (m_isDemo)
            {
                const bool more = m_demoSynth.RenderStereo(bufL.data(), bufR.data(), XAudio2Output::kFramesPerBuffer);
                produced = XAudio2Output::kFramesPerBuffer;
                eof = !more;
            }
            else
            {
                produced = m_decoder.DecodeFrames(bufL.data(), bufR.data(), XAudio2Output::kFramesPerBuffer, eof);
            }

            if (produced > 0)
            {
                m_eq.ProcessBlock(bufL.data(), bufR.data(), produced);
                // Skip analyzer/VU FFT computation when playing video to dedicate CPU to smooth video decode!
                if (!m_hasVideoStream)
                    m_analyzer.PushSamples(bufL.data(), bufR.data(), produced);
                m_gainRamp.ProcessBlock(bufL.data(), bufR.data(), produced);

                for (std::size_t i = 0; i < produced; ++i)
                {
                    interleaved[i * 2] = bufL[i];
                    interleaved[i * 2 + 1] = bufR[i];
                }
                m_output.SubmitInterleavedStereo(interleaved.data(), produced);
                m_decodedFramesSinceSeek += produced;
            }

            if (eof)
            {
                trackEnded = true;
                break;
            }
        }

        // Sync video frames to the XAudio2 master audio clock (zero-copy swap, zero swscale on skipped frames!)
        if (!m_isDemo && m_hasVideoStream)
        {
            std::uint32_t w = 0;
            std::uint32_t h = 0;
            if (m_decoder.PopVideoFrameForPts(CurrentPositionSec(), m_workerRgbaScratch, w, h))
                PublishVideoFrame(m_workerRgbaScratch, w, h);
        }

        if (trackEnded && m_output.QueuedBuffers() == 0)
        {
            m_state = PlaybackState::Stopped;
            ++m_trackEndedSeq;
            PublishSnapshot();
        }
        else
        {
            PublishSnapshot();
            std::unique_lock lock(m_cmdMutex);
            m_cmdCv.wait_for(lock, std::chrono::milliseconds(m_hasVideoStream ? 5 : 8), [this] {
                return !m_commands.empty() || m_stopRequested.load(std::memory_order_acquire);
            });
        }
    }

    m_decoder.Close();
    ClearPublishedVideoFrame();
    m_output.Shutdown();
}
}
