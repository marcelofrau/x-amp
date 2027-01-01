#include "VisualHost.h"
#include "Logger.h"
#include "Visuals/Pulsr/PulsrStage.h"

#include <d3d11.h>

#include <algorithm>
#include <cstdio>
#include <exception>

namespace XAmp::Platform
{
namespace
{
std::string Hex(HRESULT hr)
{
    char text[16]{};
    std::snprintf(text, sizeof(text), "0x%08X", static_cast<unsigned>(hr));
    return text;
}
}

bool VisualHost::Open(ID3D12Device* device, ID3D12CommandQueue* queue, D3D12_CPU_DESCRIPTOR_HANDLE srv, D3D12_GPU_DESCRIPTOR_HANDLE srvGpu)
{
    Close();
    IUnknown* queues[] = { queue };
    HRESULT hr = D3D11On12CreateDevice(device, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, queues, 1, 0, &m_d3d11, &m_context, nullptr);
    if (SUCCEEDED(hr))
        hr = m_d3d11.As(&m_wrapper);
    std::string error = "D3D11On12CreateDevice failed (" + Hex(hr) + ")";
    if (FAILED(hr) || !Visuals::OpenCanvas(m_d3d11.Get(), error))
    {
        Logger::Warn("visuals", "GPU visualizers are off: " + error);
        Close();
        return false;
    }
    Visuals::Pulsr::SetLog([](const std::string& line) { Logger::Info("visuals", line); });
    m_device = device;
    m_srv = srv;
    m_srvGpu = srvGpu;
    Logger::Info("visuals", "Direct3D 11 and Direct2D ready");
    return true;
}

void VisualHost::Close()
{
    m_visual.reset();
    m_id.clear();
    m_failed.clear();
    m_frame = {};
    m_view.Reset();
    m_wrapped.Reset();
    Visuals::CloseCanvas();
    if (m_context)
    {
        m_context->ClearState();
        m_context->Flush();
    }
    m_texture.Reset();
    m_wrapper.Reset();
    m_context.Reset();
    m_d3d11.Reset();
    m_device.Reset();
}

bool VisualHost::MakeTexture(int width, int height)
{
    m_frame = {};
    m_view.Reset();
    m_wrapped.Reset();
    m_context->ClearState();
    m_context->Flush();
    m_texture.Reset();

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = static_cast<UINT64>(width);
    desc.Height = static_cast<UINT>(height);
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    const D3D12_CLEAR_VALUE clear{ DXGI_FORMAT_B8G8R8A8_UNORM, { { 0.0f, 0.0f, 0.0f, 1.0f } } };
    HRESULT hr = m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&m_texture));
    const D3D11_RESOURCE_FLAGS flags{ D3D11_BIND_RENDER_TARGET, 0, 0, 0 };
    if (SUCCEEDED(hr))
    {
        hr = m_wrapper->CreateWrappedResource(m_texture.Get(), &flags, D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, IID_PPV_ARGS(&m_wrapped));
    }
    if (SUCCEEDED(hr))
        hr = m_d3d11->CreateRenderTargetView(m_wrapped.Get(), nullptr, &m_view);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (SUCCEEDED(hr))
        hr = m_wrapped.As(&texture);
    if (FAILED(hr))
    {
        Logger::Warn("visuals", "could not make the picture's texture (" + Hex(hr) + ")");
        return false;
    }

    // The visuals were drawn for a TV at 200 %, where the screen is 540 units tall.
    m_frame.target = Visuals::CanvasRenderTarget::Wrap(texture.Get(), 96.0f * static_cast<float>(height) / 540.0f);
    if (m_frame.target == nullptr)
    {
        Logger::Warn("visuals", "Direct2D does not take the picture's texture");
        return false;
    }
    m_frame.view = m_view.Get();
    m_frame.width = width;
    m_frame.height = height;

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 1, 2, D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1);
    srv.Texture2D.MipLevels = 1;
    m_device->CreateShaderResourceView(m_texture.Get(), &srv, m_srv);
    return true;
}

std::uintptr_t VisualHost::Draw(std::string_view id, const Core::Dsp::Analyzer& sound, float deltaSeconds)
{
    if (id != m_id)
    {
        m_visual.reset();
        m_id = id;
        try
        {
            m_visual = Visuals::MakeVisual(id);
        }
        catch (const std::exception& e)
        {
            m_failed = id;
            Logger::Warn("visuals", m_id + " could not start: " + e.what());
            return 0;
        }
    }
    if (!m_visual)
        return 0;

    std::size_t count = sound.ReadSince(m_heard, m_left, m_right);
    m_quiet = count > 0 ? 0.0f : m_quiet + deltaSeconds;
    if (m_quiet > 0.2f)
    {
        // Nothing playing: the visual hears silence, so it settles instead of holding its last pose.
        count = std::min(m_left.size(), static_cast<std::size_t>(deltaSeconds * Core::Dsp::kOutputSampleRate));
        std::fill_n(m_left.begin(), count, 0.0f);
        std::fill_n(m_right.begin(), count, 0.0f);
    }
    m_visual->Push(m_left.data(), m_right.data(), count);

    m_frame.deltaSeconds = deltaSeconds;
    ID3D11Resource* wrapped[] = { m_wrapped.Get() };
    m_wrapper->AcquireWrappedResources(wrapped, 1);
    std::uintptr_t shown = static_cast<std::uintptr_t>(m_srvGpu.ptr);
    try
    {
        m_visual->Render(m_frame);
    }
    catch (const std::exception& e)
    {
        m_failed = id;
        shown = 0;
        Logger::Warn("visuals", m_id + " stopped: " + e.what());
    }
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_wrapper->ReleaseWrappedResources(wrapped, 1);
    m_context->Flush();
    return shown;
}
}
