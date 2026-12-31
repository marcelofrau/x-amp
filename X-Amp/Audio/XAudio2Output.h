#pragma once

#include <xaudio2.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace XAmp::Audio
{
class XAudio2Output final
    : private IXAudio2VoiceCallback
    , private IXAudio2EngineCallback
{
public:
    static constexpr std::uint32_t kSampleRate = 48000;
    static constexpr std::uint32_t kChannels = 2;
    static constexpr std::size_t kFramesPerBuffer = 480; // 10 ms at 48 kHz
    static constexpr std::size_t kPoolSize = 16;         // 160 ms total queue capacity

    XAudio2Output() = default;
    ~XAudio2Output();

    XAudio2Output(const XAudio2Output&) = delete;
    XAudio2Output& operator=(const XAudio2Output&) = delete;

    bool Initialize();
    void Shutdown();

    void Start();
    void Pause();
    void Flush();

    bool SubmitInterleavedStereo(const float* interleaved, std::size_t frames);

    [[nodiscard]] bool IsInitialized() const noexcept { return m_sourceVoice != nullptr; }
    [[nodiscard]] std::size_t QueuedBuffers() const noexcept { return m_queuedCount.load(std::memory_order_acquire); }
    [[nodiscard]] std::size_t FreeBuffers() const noexcept { return kPoolSize - QueuedBuffers(); }
    [[nodiscard]] std::uint64_t SamplesPlayed() const noexcept;
    [[nodiscard]] bool ConsumeDeviceLostFlag() noexcept { return m_deviceLost.exchange(false, std::memory_order_acq_rel); }

private:
    // IXAudio2VoiceCallback (lock-free, no allocations, no logging)
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) noexcept override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() noexcept override {}
    void STDMETHODCALLTYPE OnStreamEnd() noexcept override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) noexcept override {}
    void STDMETHODCALLTYPE OnBufferEnd(void*) noexcept override;
    void STDMETHODCALLTYPE OnLoopEnd(void*) noexcept override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) noexcept override;

    // IXAudio2EngineCallback
    void STDMETHODCALLTYPE OnProcessingPassStart() noexcept override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() noexcept override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) noexcept override;

    Microsoft::WRL::ComPtr<IXAudio2> m_xaudio;
    IXAudio2MasteringVoice* m_masteringVoice = nullptr;
    IXAudio2SourceVoice* m_sourceVoice = nullptr;

    std::array<std::array<float, kFramesPerBuffer * kChannels>, kPoolSize> m_pool{};
    std::size_t m_nextBuffer = 0;
    std::atomic<std::size_t> m_queuedCount{ 0 };
    std::atomic<bool> m_deviceLost{ false };
    bool m_running = false;
};
}
