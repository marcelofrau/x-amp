#pragma once

#include "VisualHost.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <winrt/Windows.UI.Core.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace XAmp::Platform
{
class D3D12Renderer
{
public:
    D3D12Renderer() = default;
    ~D3D12Renderer();

    D3D12Renderer(const D3D12Renderer&) = delete;
    D3D12Renderer& operator=(const D3D12Renderer&) = delete;

    void Initialize(
        const winrt::Windows::UI::Core::CoreWindow& window,
        std::uint32_t width,
        std::uint32_t height);
    void Shutdown();
    void Resize(std::uint32_t width, std::uint32_t height);
    void BeginFrame(float deltaSeconds);
    HRESULT EndFrame();
    void WaitForGpu();
    // Called only on the render thread while no new frames are submitted.
    bool BeginBackgroundTrim();
    bool TryBackgroundTrim();

    void InvalidateImGuiDeviceObjects();
    bool CreateImGuiDeviceObjects();

    void SetClearColor(float r, float g, float b, float a = 1.0f) noexcept;

    // Zero-stall pipelined RGBA8 video frame upload (returns ImTextureID handle or 0).
    [[nodiscard]] std::uintptr_t UpdateVideoFrame(
        const std::uint8_t* rgbaPixels,
        std::uint32_t width,
        std::uint32_t height,
        std::uint32_t strideBytes);
    void ClearVideoTexture();
    [[nodiscard]] std::uintptr_t VideoTextureId() const noexcept { return m_videoTextureId; }
    [[nodiscard]] std::uint32_t VideoWidth() const noexcept { return m_videoWidth; }
    [[nodiscard]] std::uint32_t VideoHeight() const noexcept { return m_videoHeight; }

    // Static RGBA8 texture atlas upload for Winamp Classic skins (SRV slot 2).
    [[nodiscard]] std::uintptr_t UpdateSkinAtlas(
        const std::uint8_t* rgbaPixels,
        std::uint32_t width,
        std::uint32_t height);
    void ClearSkinAtlas();
    [[nodiscard]] std::uintptr_t SkinAtlasTextureId() const noexcept { return m_skinTextureId; }

    // A picture file as a texture (SRV slots 4 and up); 0 if it cannot be read.
    // Loading over a picture needs ClearPictures first.
    static constexpr std::uint32_t kPictureCount = 2;
    [[nodiscard]] std::uintptr_t LoadPicture(std::uint32_t index, const std::filesystem::path& path);
    void ClearPictures();

    // Draws the GPU visual with this id and gives its texture (SRV slot 3), or 0 if there is none.
    [[nodiscard]] std::uintptr_t ShowVisual(std::string_view id, int width, int height, const Core::Dsp::Analyzer& sound, float deltaSeconds)
    {
        return m_visuals.Show(id, width, height, sound, deltaSeconds, [this] { WaitForGpu(); });
    }

    struct RenderTimings
    {
        double waitFenceMs = 0.0;
        double recordExecMs = 0.0;
        double presentMs = 0.0;
    };

    [[nodiscard]] bool IsInitialized() const noexcept { return m_device != nullptr && m_imguiBackendInitialized; }
    [[nodiscard]] std::uint32_t Width() const noexcept { return m_width; }
    [[nodiscard]] std::uint32_t Height() const noexcept { return m_height; }
    [[nodiscard]] const std::string& AdapterName() const noexcept { return m_adapterName; }
    [[nodiscard]] const std::string& FeatureLevelName() const noexcept { return m_featureLevelName; }
    [[nodiscard]] RenderTimings LastRenderTimings() const noexcept { return m_lastRenderTimings; }

private:
    static constexpr std::uint32_t kFrameCount = 3;
    static constexpr std::uint32_t kSrvDescriptorCount = 64;

    struct FrameResources
    {
        Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
        Microsoft::WRL::ComPtr<ID3D12Resource> target;
        Microsoft::WRL::ComPtr<ID3D12Resource> videoUpload;
        std::uint64_t videoUploadSize = 0;
        bool hasPendingVideoCopy = false;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT videoFootprint{};
        D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
        std::uint64_t fenceValue = 0;
    };

    struct Picture
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> texture;
        Microsoft::WRL::ComPtr<ID3D12Resource> upload;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        bool pendingCopy = false;
    };

    void CreateDeviceResources();
    void CreateWindowResources(const winrt::Windows::UI::Core::CoreWindow& window);
    void CreateRenderTargets();
    void ReleaseRenderTargets();
    void ReleaseVideoResources();
    bool EnsureVideoTexture(std::uint32_t width, std::uint32_t height);
    void ReleaseSkinResources();
    void WaitForFence(std::uint64_t value);

    winrt::Windows::UI::Core::CoreWindow m_window{ nullptr };
    Microsoft::WRL::ComPtr<IDXGIFactory4> m_factory;
    Microsoft::WRL::ComPtr<ID3D12Device> m_device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_queue;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> m_swapChain;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_srvHeap;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_commandList;
    Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_videoTexture;
    D3D12_RESOURCE_STATES m_videoTexState = D3D12_RESOURCE_STATE_COMMON;
    std::uint32_t m_srvIncrement = 0;
    std::uint32_t m_videoWidth = 0;
    std::uint32_t m_videoHeight = 0;
    std::uintptr_t m_videoTextureId = 0;

    Microsoft::WRL::ComPtr<ID3D12Resource> m_skinTexture;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_skinUpload;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT m_skinFootprint{};
    D3D12_RESOURCE_STATES m_skinTexState = D3D12_RESOURCE_STATE_COMMON;
    bool m_hasPendingSkinCopy = false;
    std::uintptr_t m_skinTextureId = 0;
    std::array<Picture, kPictureCount> m_pictures{};
    VisualHost m_visuals;
    std::array<FrameResources, kFrameCount> m_frames{};
    HANDLE m_fenceEvent = nullptr;
    std::uint64_t m_nextFenceValue = 1;
    std::uint64_t m_backgroundTrimFence = 0;
    std::uint32_t m_rtvIncrement = 0;
    std::uint32_t m_width = 1;
    std::uint32_t m_height = 1;
    std::array<float, 4> m_clearColor{ 0.063f, 0.094f, 0.125f, 1.0f };
    std::string m_adapterName = "Unknown GPU";
    std::string m_featureLevelName = "11_0";
    RenderTimings m_lastRenderTimings{};
    bool m_imguiBackendInitialized = false;
};
}
