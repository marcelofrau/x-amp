#include "XAudio2Output.h"
#include "Platform/Logger.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace XAmp::Audio
{
namespace
{
std::string HrString(HRESULT hr)
{
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned int>(hr));
    return buf;
}
}

XAudio2Output::~XAudio2Output()
{
    Shutdown();
}

bool XAudio2Output::Initialize()
{
    if (m_sourceVoice)
        return true;

    m_deviceLost.store(false, std::memory_order_release);
    m_queuedCount.store(0, std::memory_order_release);
    m_nextBuffer = 0;

    HRESULT hr = XAudio2Create(m_xaudio.ReleaseAndGetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr))
    {
        Platform::Logger::Error("audio", "XAudio2Create failed (" + HrString(hr) + ")");
        return false;
    }

    m_xaudio->RegisterForCallbacks(this);

    hr = m_xaudio->CreateMasteringVoice(&m_masteringVoice, XAUDIO2_DEFAULT_CHANNELS,
        XAUDIO2_DEFAULT_SAMPLERATE, 0, nullptr, nullptr, AudioCategory_Media);
    if (FAILED(hr))
    {
        Platform::Logger::Error("audio", "CreateMasteringVoice failed (" + HrString(hr) + ")");
        Shutdown();
        return false;
    }

    XAUDIO2_VOICE_DETAILS masterDetails{};
    m_masteringVoice->GetVoiceDetails(&masterDetails);

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wfx.nChannels = static_cast<WORD>(kChannels);
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 32;
    wfx.nBlockAlign = static_cast<WORD>(wfx.nChannels * (wfx.wBitsPerSample / 8));
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize = 0;

    hr = m_xaudio->CreateSourceVoice(
        &m_sourceVoice,
        &wfx,
        0,
        XAUDIO2_DEFAULT_FREQ_RATIO,
        this);
    if (FAILED(hr))
    {
        Platform::Logger::Error("audio", "CreateSourceVoice(48k f32 stereo) failed (" + HrString(hr) + ")");
        Shutdown();
        return false;
    }

    Platform::Logger::Info(
        "audio",
        "XAudio2 initialized mastering=" + std::to_string(masterDetails.InputSampleRate) + "Hz/" +
        std::to_string(masterDetails.InputChannels) + "ch source=48000Hz/2ch/f32 pool=" +
        std::to_string(kPoolSize) + "x10ms category=AudioCategory_Media source=explicit");
    return true;
}

void XAudio2Output::Shutdown()
{
    if (m_sourceVoice)
    {
        m_sourceVoice->Stop(0);
        m_sourceVoice->FlushSourceBuffers();
        m_sourceVoice->DestroyVoice();
        m_sourceVoice = nullptr;
    }
    if (m_masteringVoice)
    {
        m_masteringVoice->DestroyVoice();
        m_masteringVoice = nullptr;
    }
    if (m_xaudio)
    {
        m_xaudio->UnregisterForCallbacks(this);
        m_xaudio.Reset();
    }
    m_queuedCount.store(0, std::memory_order_release);
    m_running = false;
}

void XAudio2Output::Start()
{
    if (!m_sourceVoice || m_running)
        return;
    if (SUCCEEDED(m_sourceVoice->Start(0)))
        m_running = true;
}

void XAudio2Output::Pause()
{
    if (!m_sourceVoice || !m_running)
        return;
    m_sourceVoice->Stop(0);
    m_running = false;
}

void XAudio2Output::Flush()
{
    if (!m_sourceVoice)
        return;
    m_sourceVoice->Stop(0);
    m_sourceVoice->FlushSourceBuffers();
    m_running = false;
    m_queuedCount.store(0, std::memory_order_release);
}

bool XAudio2Output::SubmitInterleavedStereo(const float* interleaved, std::size_t frames)
{
    if (!m_sourceVoice || !interleaved || frames == 0 || frames > kFramesPerBuffer)
        return false;
    if (m_queuedCount.load(std::memory_order_acquire) >= kPoolSize)
        return false;

    auto& slot = m_pool[m_nextBuffer];
    m_nextBuffer = (m_nextBuffer + 1) % kPoolSize;
    std::memcpy(slot.data(), interleaved, frames * kChannels * sizeof(float));

    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(frames * kChannels * sizeof(float));
    buf.pAudioData = reinterpret_cast<const BYTE*>(slot.data());

    m_queuedCount.fetch_add(1, std::memory_order_acq_rel);
    const HRESULT hr = m_sourceVoice->SubmitSourceBuffer(&buf);
    if (FAILED(hr))
    {
        m_queuedCount.fetch_sub(1, std::memory_order_acq_rel);
        m_deviceLost.store(true, std::memory_order_release);
        return false;
    }
    return true;
}

std::uint64_t XAudio2Output::SamplesPlayed() const noexcept
{
    if (!m_sourceVoice)
        return 0;
    XAUDIO2_VOICE_STATE state{};
    m_sourceVoice->GetState(&state, 0);
    return state.SamplesPlayed;
}

void STDMETHODCALLTYPE XAudio2Output::OnBufferEnd(void*) noexcept
{
    std::size_t current = m_queuedCount.load(std::memory_order_acquire);
    while (current > 0 && !m_queuedCount.compare_exchange_weak(
        current, current - 1, std::memory_order_acq_rel))
    {
    }
}

void STDMETHODCALLTYPE XAudio2Output::OnVoiceError(void*, HRESULT) noexcept
{
    m_deviceLost.store(true, std::memory_order_release);
}

void STDMETHODCALLTYPE XAudio2Output::OnCriticalError(HRESULT) noexcept
{
    m_deviceLost.store(true, std::memory_order_release);
}
}
