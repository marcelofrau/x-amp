#include "D3D12Renderer.h"
#include "Core/PerfMetrics.h"
#include "Logger.h"

#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace XAmp::Platform
{
namespace
{
using Microsoft::WRL::ComPtr;

std::string FormatHResult(HRESULT hr)
{
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "0x%08X", static_cast<unsigned int>(hr));
    return buffer;
}

void CheckHr(HRESULT result, const char* operation)
{
    if (FAILED(result))
    {
        throw std::runtime_error(
            std::string(operation) + " failed (" + FormatHResult(result) + ")");
    }
}

std::string WideToUtf8(const wchar_t* wide)
{
    if (!wide || !*wide)
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1)
        return {};
    std::string utf8(static_cast<std::size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

const char* FeatureLevelToString(D3D_FEATURE_LEVEL level) noexcept
{
    switch (level)
    {
    case D3D_FEATURE_LEVEL_12_2: return "12_2";
    case D3D_FEATURE_LEVEL_12_1: return "12_1";
    case D3D_FEATURE_LEVEL_12_0: return "12_0";
    case D3D_FEATURE_LEVEL_11_1: return "11_1";
    case D3D_FEATURE_LEVEL_11_0: return "11_0";
    default: return "11_0";
    }
}

D3D12_RESOURCE_BARRIER TransitionBarrier(
    ID3D12Resource* resource,
    D3D12_RESOURCE_STATES before,
    D3D12_RESOURCE_STATES after) noexcept
{
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return barrier;
}
}

D3D12Renderer::~D3D12Renderer()
{
    Shutdown();
}

void D3D12Renderer::SetClearColor(float r, float g, float b, float a) noexcept
{
    m_clearColor = { r, g, b, a };
}

void D3D12Renderer::Initialize(
    const winrt::Windows::UI::Core::CoreWindow& window,
    std::uint32_t width,
    std::uint32_t height)
{
    if (m_device)
        return;

    m_window = window;
    m_width = std::max(1u, width);
    m_height = std::max(1u, height);

    CreateDeviceResources();
    CreateWindowResources(window);

    const D3D12_CPU_DESCRIPTOR_HANDLE fontCpu = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    const D3D12_GPU_DESCRIPTOR_HANDLE fontGpu = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    if (!ImGui_ImplDX12_Init(
            m_device.Get(),
            static_cast<int>(kFrameCount),
            DXGI_FORMAT_R8G8B8A8_UNORM,
            m_srvHeap.Get(),
            fontCpu,
            fontGpu))
    {
        throw std::runtime_error("ImGui_ImplDX12_Init failed");
    }
    m_imguiBackendInitialized = true;
    m_visuals.Open(m_device.Get(), m_queue.Get(),
        { fontCpu.ptr + static_cast<SIZE_T>(m_srvIncrement) * 3u },
        { fontGpu.ptr + static_cast<UINT64>(m_srvIncrement) * 3u });

    Logger::Info(
        "d3d12",
        "initialized adapter=\"" + m_adapterName +
        "\" feature_level=" + m_featureLevelName +
        " backbuffer=" + std::to_string(m_width) + "x" + std::to_string(m_height) +
        " buffers=" + std::to_string(kFrameCount));
}

void D3D12Renderer::Shutdown()
{
    if (!m_device)
        return;

    try
    {
        WaitForGpu();
    }
    catch (...)
    {
    }

    m_visuals.Close();
    if (m_imguiBackendInitialized)
    {
        ImGui_ImplDX12_Shutdown();
        m_imguiBackendInitialized = false;
    }

    ReleaseSkinResources();
    m_pictures = {};
    ReleaseVideoResources();
    ReleaseRenderTargets();
    for (FrameResources& frame : m_frames)
        frame.allocator.Reset();

    m_commandList.Reset();
    m_swapChain.Reset();
    m_srvHeap.Reset();
    m_rtvHeap.Reset();
    m_queue.Reset();
    m_fence.Reset();
    m_device.Reset();
    m_factory.Reset();

    if (m_fenceEvent)
    {
        CloseHandle(m_fenceEvent);
        m_fenceEvent = nullptr;
    }

    m_window = nullptr;
    Logger::Info("d3d12", "renderer shut down cleanly");
}

void D3D12Renderer::CreateDeviceResources()
{
    UINT factoryFlags = 0;
#if defined(_DEBUG)
    ComPtr<ID3D12Debug> debug;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(debug.GetAddressOf()))))
    {
        debug->EnableDebugLayer();
        factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
    }
#endif

    HRESULT hr = CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(m_factory.GetAddressOf()));
    if (FAILED(hr) && factoryFlags != 0)
    {
        factoryFlags = 0;
        hr = CreateDXGIFactory2(0, IID_PPV_ARGS(m_factory.GetAddressOf()));
    }
    CheckHr(hr, "CreateDXGIFactory2");

    ComPtr<IDXGIAdapter1> adapter;
    if (SUCCEEDED(m_factory->EnumAdapters1(0, adapter.GetAddressOf())) && adapter)
    {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)))
            m_adapterName = WideToUtf8(desc.Description);
    }

    CheckHr(
        D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(m_device.GetAddressOf())),
        "D3D12CreateDevice");

    constexpr D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_12_0,
        D3D_FEATURE_LEVEL_12_1,
    };
    D3D12_FEATURE_DATA_FEATURE_LEVELS levelQuery{};
    levelQuery.NumFeatureLevels = static_cast<UINT>(std::size(levels));
    levelQuery.pFeatureLevelsRequested = levels;
    if (SUCCEEDED(m_device->CheckFeatureSupport(
            D3D12_FEATURE_FEATURE_LEVELS, &levelQuery, sizeof(levelQuery))))
    {
        m_featureLevelName = FeatureLevelToString(levelQuery.MaxSupportedFeatureLevel);
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    CheckHr(
        m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(m_queue.GetAddressOf())),
        "CreateCommandQueue");

    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.NumDescriptors = kFrameCount;
    CheckHr(
        m_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(m_rtvHeap.GetAddressOf())),
        "CreateDescriptorHeap(RTV)");
    m_rtvIncrement = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
    srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvDesc.NumDescriptors = kSrvDescriptorCount;
    srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CheckHr(
        m_device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(m_srvHeap.GetAddressOf())),
        "CreateDescriptorHeap(SRV)");
    m_srvIncrement = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    for (FrameResources& frame : m_frames)
    {
        CheckHr(
            m_device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                IID_PPV_ARGS(frame.allocator.GetAddressOf())),
            "CreateCommandAllocator");
    }

    CheckHr(
        m_device->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_frames.front().allocator.Get(),
            nullptr,
            IID_PPV_ARGS(m_commandList.GetAddressOf())),
        "CreateCommandList");
    CheckHr(m_commandList->Close(), "Close initial command list");

    CheckHr(
        m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_fence.GetAddressOf())),
        "CreateFence");
    m_fenceEvent = CreateEventEx(nullptr, nullptr, 0, EVENT_ALL_ACCESS);
    if (!m_fenceEvent)
        throw std::runtime_error("CreateEventEx for D3D12 fence failed");
}

void D3D12Renderer::CreateWindowResources(const winrt::Windows::UI::Core::CoreWindow& window)
{
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = m_width;
    desc.Height = m_height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = kFrameCount;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    ComPtr<IDXGISwapChain1> swapChain;
    CheckHr(
        m_factory->CreateSwapChainForCoreWindow(
            m_queue.Get(),
            reinterpret_cast<IUnknown*>(winrt::get_abi(window)),
            &desc,
            nullptr,
            swapChain.GetAddressOf()),
        "CreateSwapChainForCoreWindow");
    CheckHr(swapChain.As(&m_swapChain), "Query IDXGISwapChain3");

    CreateRenderTargets();
}

void D3D12Renderer::CreateRenderTargets()
{
    D3D12_CPU_DESCRIPTOR_HANDLE handle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (std::uint32_t i = 0; i < kFrameCount; ++i)
    {
        FrameResources& frame = m_frames[i];
        CheckHr(
            m_swapChain->GetBuffer(i, IID_PPV_ARGS(frame.target.GetAddressOf())),
            "GetBuffer");
        frame.rtv = handle;
        m_device->CreateRenderTargetView(frame.target.Get(), nullptr, handle);
        handle.ptr += m_rtvIncrement;
    }
}

void D3D12Renderer::ReleaseRenderTargets()
{
    for (FrameResources& frame : m_frames)
    {
        frame.target.Reset();
        frame.fenceValue = 0;
    }
}

void D3D12Renderer::ReleaseVideoResources()
{
    m_videoTexture.Reset();
    m_videoTexState = D3D12_RESOURCE_STATE_COMMON;
    m_videoWidth = 0;
    m_videoHeight = 0;
    m_videoTextureId = 0;
    for (FrameResources& frame : m_frames)
    {
        frame.videoUpload.Reset();
        frame.videoUploadSize = 0;
        frame.hasPendingVideoCopy = false;
    }
}

void D3D12Renderer::ClearVideoTexture()
{
    if (!m_videoTexture)
        return;
    WaitForGpu();
    ReleaseVideoResources();
}

bool D3D12Renderer::EnsureVideoTexture(std::uint32_t width, std::uint32_t height)
{
    if (!m_device || !m_srvHeap || width == 0 || height == 0)
        return false;

    if (m_videoTexture && m_videoWidth == width && m_videoHeight == height)
        return true;

    WaitForGpu();
    ReleaseVideoResources();

    D3D12_RESOURCE_DESC texDesc{};
    texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    texDesc.Width = width;
    texDesc.Height = height;
    texDesc.DepthOrArraySize = 1;
    texDesc.MipLevels = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    D3D12_HEAP_PROPERTIES defaultHeap{};
    defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_device->CreateCommittedResource(
            &defaultHeap,
            D3D12_HEAP_FLAG_NONE,
            &texDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            IID_PPV_ARGS(m_videoTexture.GetAddressOf()))))
    {
        return false;
    }

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT numRows = 0;
    UINT64 rowSize = 0;
    UINT64 totalBytes = 0;
    m_device->GetCopyableFootprints(&texDesc, 0, 1, 0, &footprint, &numRows, &rowSize, &totalBytes);

    D3D12_RESOURCE_DESC upDesc{};
    upDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upDesc.Width = totalBytes;
    upDesc.Height = 1;
    upDesc.DepthOrArraySize = 1;
    upDesc.MipLevels = 1;
    upDesc.SampleDesc.Count = 1;
    upDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12_HEAP_PROPERTIES uploadHeap{};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
    for (FrameResources& frame : m_frames)
    {
        if (FAILED(m_device->CreateCommittedResource(
                &uploadHeap,
                D3D12_HEAP_FLAG_NONE,
                &upDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(frame.videoUpload.GetAddressOf()))))
        {
            ReleaseVideoResources();
            return false;
        }
        frame.videoUploadSize = totalBytes;
        frame.videoFootprint = footprint;
        frame.hasPendingVideoCopy = false;
    }

    // Bind video texture at SRV descriptor slot 1 (slot 0 is ImGui font atlas).
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;

    auto cpuHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    cpuHandle.ptr += static_cast<SIZE_T>(m_srvIncrement);
    m_device->CreateShaderResourceView(m_videoTexture.Get(), &srv, cpuHandle);

    auto gpuHandle = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    gpuHandle.ptr += static_cast<UINT64>(m_srvIncrement);

    m_videoTexState = D3D12_RESOURCE_STATE_COMMON;
    m_videoWidth = width;
    m_videoHeight = height;
    m_videoTextureId = static_cast<std::uintptr_t>(gpuHandle.ptr);
    return true;
}

std::uintptr_t D3D12Renderer::UpdateVideoFrame(
    const std::uint8_t* rgbaPixels,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t strideBytes)
{
    if (!m_swapChain || !rgbaPixels || width == 0 || height == 0)
        return m_videoTextureId;

    if (!EnsureVideoTexture(width, height))
        return 0;

    const std::uint32_t frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    FrameResources& frame = m_frames[frameIndex];
    WaitForFence(frame.fenceValue);

    std::uint8_t* mapped = nullptr;
    const D3D12_RANGE readRange{ 0, 0 };
    if (FAILED(frame.videoUpload->Map(0, &readRange, reinterpret_cast<void**>(&mapped))))
        return m_videoTextureId;

    const std::size_t copyRowBytes = static_cast<std::size_t>(width) * 4u;
    const std::size_t dstPitch = frame.videoFootprint.Footprint.RowPitch;
    for (std::uint32_t y = 0; y < height; ++y)
    {
        std::memcpy(
            mapped + frame.videoFootprint.Offset + static_cast<std::size_t>(y) * dstPitch,
            rgbaPixels + static_cast<std::size_t>(y) * strideBytes,
            copyRowBytes);
    }
    const D3D12_RANGE writeRange{ frame.videoFootprint.Offset, static_cast<SIZE_T>(frame.videoFootprint.Offset + frame.videoUploadSize) };
    frame.videoUpload->Unmap(0, &writeRange);
    frame.hasPendingVideoCopy = true;
    return m_videoTextureId;
}

void D3D12Renderer::ReleaseSkinResources()
{
    m_skinTexture.Reset();
    m_skinUpload.Reset();
    m_skinFootprint = {};
    m_skinTexState = D3D12_RESOURCE_STATE_COMMON;
    m_hasPendingSkinCopy = false;
    m_skinTextureId = 0;
}

void D3D12Renderer::ClearSkinAtlas()
{
    if (!m_device)
        return;
    WaitForGpu();
    ReleaseSkinResources();
}

std::uintptr_t D3D12Renderer::UpdateSkinAtlas(
    const std::uint8_t* rgbaPixels,
    std::uint32_t width,
    std::uint32_t height)
{
    if (!m_device || !m_srvHeap || !rgbaPixels || width == 0 || height == 0)
        return 0;

    WaitForGpu();
    ReleaseSkinResources();

    D3D12_RESOURCE_DESC texDesc{};
    texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    texDesc.Width = width;
    texDesc.Height = height;
    texDesc.DepthOrArraySize = 1;
    texDesc.MipLevels = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    D3D12_HEAP_PROPERTIES defaultHeap{};
    defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(m_device->CreateCommittedResource(
            &defaultHeap,
            D3D12_HEAP_FLAG_NONE,
            &texDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            IID_PPV_ARGS(m_skinTexture.GetAddressOf()))))
    {
        return 0;
    }

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT numRows = 0;
    UINT64 rowSize = 0;
    UINT64 totalBytes = 0;
    m_device->GetCopyableFootprints(&texDesc, 0, 1, 0, &footprint, &numRows, &rowSize, &totalBytes);

    D3D12_RESOURCE_DESC upDesc{};
    upDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    upDesc.Width = totalBytes;
    upDesc.Height = 1;
    upDesc.DepthOrArraySize = 1;
    upDesc.MipLevels = 1;
    upDesc.SampleDesc.Count = 1;
    upDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12_HEAP_PROPERTIES uploadHeap{};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
    if (FAILED(m_device->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &upDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(m_skinUpload.GetAddressOf()))))
    {
        ReleaseSkinResources();
        return 0;
    }

    std::uint8_t* mapped = nullptr;
    const D3D12_RANGE readRange{ 0, 0 };
    if (FAILED(m_skinUpload->Map(0, &readRange, reinterpret_cast<void**>(&mapped))))
    {
        ReleaseSkinResources();
        return 0;
    }

    const std::size_t copyRowBytes = static_cast<std::size_t>(width) * 4u;
    const std::size_t dstPitch = footprint.Footprint.RowPitch;
    for (std::uint32_t y = 0; y < height; ++y)
    {
        std::memcpy(
            mapped + footprint.Offset + static_cast<std::size_t>(y) * dstPitch,
            rgbaPixels + static_cast<std::size_t>(y) * copyRowBytes,
            copyRowBytes);
    }
    const D3D12_RANGE writeRange{ footprint.Offset, static_cast<SIZE_T>(footprint.Offset + totalBytes) };
    m_skinUpload->Unmap(0, &writeRange);

    // Bind skin atlas texture at SRV descriptor slot 2 (slot 0 = ImGui font, slot 1 = video).
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;

    auto cpuHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    cpuHandle.ptr += static_cast<SIZE_T>(m_srvIncrement) * 2u;
    m_device->CreateShaderResourceView(m_skinTexture.Get(), &srv, cpuHandle);

    auto gpuHandle = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    gpuHandle.ptr += static_cast<UINT64>(m_srvIncrement) * 2u;

    m_skinFootprint = footprint;
    m_skinTexState = D3D12_RESOURCE_STATE_COMMON;
    m_hasPendingSkinCopy = true;
    m_skinTextureId = static_cast<std::uintptr_t>(gpuHandle.ptr);
    return m_skinTextureId;
}

void D3D12Renderer::ClearPictures()
{
    if (!m_device)
        return;
    WaitForGpu();
    m_pictures = {};
}

std::uintptr_t D3D12Renderer::LoadPicture(std::uint32_t index, const std::filesystem::path& path)
{
    if (!m_device || index >= kPictureCount)
        return 0;

    try
    {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> source;
        ComPtr<IWICFormatConverter> converter;
        CheckHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)), "Create WIC factory");
        CheckHr(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder), "Open picture");
        CheckHr(decoder->GetFrame(0, &source), "Read picture");
        CheckHr(wic->CreateFormatConverter(&converter), "CreateFormatConverter");
        CheckHr(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom), "Convert picture");
        UINT width = 0;
        UINT height = 0;
        CheckHr(converter->GetSize(&width, &height), "Get picture size");

        Picture picture;
        D3D12_RESOURCE_DESC texDesc{};
        texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texDesc.Width = width;
        texDesc.Height = height;
        texDesc.DepthOrArraySize = 1;
        texDesc.MipLevels = 1;
        texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        CheckHr(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &texDesc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&picture.texture)), "Create picture texture");

        UINT64 totalBytes = 0;
        m_device->GetCopyableFootprints(&texDesc, 0, 1, 0, &picture.footprint, nullptr, nullptr, &totalBytes);
        D3D12_RESOURCE_DESC upDesc{};
        upDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        upDesc.Width = totalBytes;
        upDesc.Height = 1;
        upDesc.DepthOrArraySize = 1;
        upDesc.MipLevels = 1;
        upDesc.SampleDesc.Count = 1;
        upDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        CheckHr(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &upDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&picture.upload)), "Create picture upload");

        std::uint8_t* mapped = nullptr;
        const D3D12_RANGE readRange{ 0, 0 };
        CheckHr(picture.upload->Map(0, &readRange, reinterpret_cast<void**>(&mapped)), "Map picture upload");
        const HRESULT copied = converter->CopyPixels(
            nullptr, picture.footprint.Footprint.RowPitch, static_cast<UINT>(totalBytes), mapped);
        picture.upload->Unmap(0, nullptr);
        CheckHr(copied, "Decode picture");

        const std::uint32_t slot = 4u + index;
        auto cpuHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        cpuHandle.ptr += static_cast<SIZE_T>(m_srvIncrement) * slot;
        m_device->CreateShaderResourceView(picture.texture.Get(), nullptr, cpuHandle);
        auto gpuHandle = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
        gpuHandle.ptr += static_cast<UINT64>(m_srvIncrement) * slot;

        picture.pendingCopy = true;
        m_pictures[index] = std::move(picture);
        return static_cast<std::uintptr_t>(gpuHandle.ptr);
    }
    catch (const std::exception& e)
    {
        Logger::Warn("d3d12", "could not load " + path.filename().string() + ": " + e.what());
        return 0;
    }
}

void D3D12Renderer::Resize(std::uint32_t width, std::uint32_t height)
{
    width = std::max(1u, width);
    height = std::max(1u, height);
    if (!m_swapChain || (m_width == width && m_height == height))
    {
        m_width = width;
        m_height = height;
        return;
    }

    WaitForGpu();
    ReleaseRenderTargets();
    CheckHr(
        m_swapChain->ResizeBuffers(kFrameCount, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0),
        "ResizeBuffers");
    m_width = width;
    m_height = height;
    CreateRenderTargets();

    Logger::Info(
        "d3d12",
        "resized backbuffer=" + std::to_string(m_width) + "x" + std::to_string(m_height));
}

void D3D12Renderer::InvalidateImGuiDeviceObjects()
{
    if (!m_imguiBackendInitialized)
        return;
    WaitForGpu();
    ImGui_ImplDX12_InvalidateDeviceObjects();
}

bool D3D12Renderer::CreateImGuiDeviceObjects()
{
    if (!m_imguiBackendInitialized)
        return false;
    return ImGui_ImplDX12_CreateDeviceObjects();
}

void D3D12Renderer::BeginFrame(float deltaSeconds)
{
    ImGui_ImplDX12_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = { static_cast<float>(m_width), static_cast<float>(m_height) };
    io.DeltaTime = std::max(deltaSeconds, 1.0f / 1000.0f);
    ImGui::NewFrame();
}

HRESULT D3D12Renderer::EndFrame()
{
    ImGui::Render();

    const std::uint32_t frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    FrameResources& frame = m_frames[frameIndex];

    const auto tWait0 = std::chrono::steady_clock::now();
    WaitForFence(frame.fenceValue);
    const auto tRec0 = std::chrono::steady_clock::now();
    m_lastRenderTimings.waitFenceMs = std::chrono::duration<double, std::milli>(tRec0 - tWait0).count();

    CheckHr(frame.allocator->Reset(), "Reset frame command allocator");
    CheckHr(m_commandList->Reset(frame.allocator.Get(), nullptr), "Reset command list");

    if (m_hasPendingSkinCopy && m_skinTexture && m_skinUpload)
    {
        if (m_skinTexState != D3D12_RESOURCE_STATE_COPY_DEST)
        {
            const auto toCopy = TransitionBarrier(m_skinTexture.Get(), m_skinTexState, D3D12_RESOURCE_STATE_COPY_DEST);
            m_commandList->ResourceBarrier(1, &toCopy);
            m_skinTexState = D3D12_RESOURCE_STATE_COPY_DEST;
        }
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = m_skinUpload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = m_skinFootprint;

        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = m_skinTexture.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;

        m_commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

        const auto toSrv = TransitionBarrier(
            m_skinTexture.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_commandList->ResourceBarrier(1, &toSrv);
        m_skinTexState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_hasPendingSkinCopy = false;
    }

    for (Picture& picture : m_pictures)
    {
        if (!picture.pendingCopy)
            continue;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = picture.upload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = picture.footprint;
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = picture.texture.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        m_commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        const auto toSrv = TransitionBarrier(
            picture.texture.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_commandList->ResourceBarrier(1, &toSrv);
        picture.pendingCopy = false;
    }

    if (frame.hasPendingVideoCopy && m_videoTexture && frame.videoUpload)
    {
        if (m_videoTexState != D3D12_RESOURCE_STATE_COPY_DEST)
        {
            const auto toCopy = TransitionBarrier(m_videoTexture.Get(), m_videoTexState, D3D12_RESOURCE_STATE_COPY_DEST);
            m_commandList->ResourceBarrier(1, &toCopy);
            m_videoTexState = D3D12_RESOURCE_STATE_COPY_DEST;
        }
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = frame.videoUpload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = frame.videoFootprint;

        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = m_videoTexture.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;

        m_commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

        const auto toSrv = TransitionBarrier(
            m_videoTexture.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_commandList->ResourceBarrier(1, &toSrv);
        m_videoTexState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        frame.hasPendingVideoCopy = false;
    }

    const auto toRenderTarget = TransitionBarrier(
        frame.target.Get(),
        D3D12_RESOURCE_STATE_PRESENT,
        D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_commandList->ResourceBarrier(1, &toRenderTarget);

    m_commandList->ClearRenderTargetView(frame.rtv, m_clearColor.data(), 0, nullptr);
    m_commandList->OMSetRenderTargets(1, &frame.rtv, FALSE, nullptr);
    ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
    m_commandList->SetDescriptorHeaps(1, heaps);

    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), m_commandList.Get());

    const auto toPresent = TransitionBarrier(
        frame.target.Get(),
        D3D12_RESOURCE_STATE_RENDER_TARGET,
        D3D12_RESOURCE_STATE_PRESENT);
    m_commandList->ResourceBarrier(1, &toPresent);
    CheckHr(m_commandList->Close(), "Close command list");

    ID3D12CommandList* commandLists[] = { m_commandList.Get() };
    m_queue->ExecuteCommandLists(1, commandLists);

    const auto tPres0 = std::chrono::steady_clock::now();
    m_lastRenderTimings.recordExecMs = std::chrono::duration<double, std::milli>(tPres0 - tRec0).count();

    const UINT syncInterval = Core::PerfMetrics::Global().Mode().vsyncEnabled.load(std::memory_order_relaxed) ? 1u : 0u;
    const HRESULT presentHr = m_swapChain->Present(syncInterval, 0);
    const auto tPres1 = std::chrono::steady_clock::now();
    m_lastRenderTimings.presentMs = std::chrono::duration<double, std::milli>(tPres1 - tPres0).count();
    if (FAILED(presentHr))
        return presentHr;

    frame.fenceValue = m_nextFenceValue++;
    CheckHr(m_queue->Signal(m_fence.Get(), frame.fenceValue), "Signal frame fence");
    return S_OK;
}

void D3D12Renderer::WaitForFence(std::uint64_t value)
{
    if (value == 0 || m_fence->GetCompletedValue() >= value)
        return;

    CheckHr(m_fence->SetEventOnCompletion(value, m_fenceEvent), "SetEventOnCompletion");
    if (WaitForSingleObjectEx(m_fenceEvent, INFINITE, FALSE) != WAIT_OBJECT_0)
        throw std::runtime_error("WaitForSingleObjectEx on D3D12 fence failed");
}

void D3D12Renderer::WaitForGpu()
{
    if (!m_queue || !m_fence)
        return;

    const std::uint64_t value = m_nextFenceValue++;
    CheckHr(m_queue->Signal(m_fence.Get(), value), "Signal GPU fence");
    WaitForFence(value);
}

bool D3D12Renderer::BeginBackgroundTrim()
{
    m_backgroundTrimFence = 0;
    if (!m_queue || !m_fence)
        return false;
    const auto value = m_nextFenceValue++;
    if (FAILED(m_queue->Signal(m_fence.Get(), value)))
        return false;
    m_backgroundTrimFence = value;
    return true;
}

bool D3D12Renderer::TryBackgroundTrim()
{
    if (!m_backgroundTrimFence || !m_fence)
        return false;
    const auto completed = m_fence->GetCompletedValue();
    // UINT64_MAX denotes device removal, not successful completion.
    if (completed == UINT64_MAX || completed < m_backgroundTrimFence)
        return false;
    m_backgroundTrimFence = 0;
    ReleaseVideoResources();
    ReleaseSkinResources();
    m_pictures = {};
    Logger::Info("d3d12", "background trim released video and skin GPU resources");
    return true;
}
}
