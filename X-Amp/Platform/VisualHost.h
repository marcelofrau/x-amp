#pragma once

#include "Core/Dsp/Analyzer.h"
#include "Visuals/Visual.h"

#include <d3d11on12.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <array>
#include <string>

namespace XAmp::Platform
{
// Runs the GPU visuals beside the D3D12 renderer: they draw with Direct3D 11 and Direct2D on
// the renderer's own queue, into a texture the interface then shows like any other.
class VisualHost
{
public:
    ~VisualHost() { Close(); }

    bool Open(ID3D12Device* device, ID3D12CommandQueue* queue, D3D12_CPU_DESCRIPTOR_HANDLE srv, D3D12_GPU_DESCRIPTOR_HANDLE srvGpu);
    void Close();
    [[nodiscard]] bool IsOpen() const noexcept { return m_wrapper != nullptr; }

    // Draws the next picture of the visual with this id; null if there is none or it failed.
    // `waitForGpu` is called before a texture still in use is let go.
    template <class WaitForGpu>
    [[nodiscard]] std::uintptr_t Show(std::string_view id, int width, int height, const Core::Dsp::Analyzer& sound, float deltaSeconds, WaitForGpu waitForGpu)
    {
        if (!IsOpen() || width < 16 || height < 16 || id == m_failed)
            return 0;
        if (width != m_frame.width || height != m_frame.height)
        {
            waitForGpu();
            if (!MakeTexture(width, height))
                return 0;
        }
        return Draw(id, sound, deltaSeconds);
    }

private:
    bool MakeTexture(int width, int height);
    std::uintptr_t Draw(std::string_view id, const Core::Dsp::Analyzer& sound, float deltaSeconds);

    Microsoft::WRL::ComPtr<ID3D12Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11Device> m_d3d11;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<ID3D11On12Device> m_wrapper;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_texture;
    Microsoft::WRL::ComPtr<ID3D11Resource> m_wrapped;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_view;
    D3D12_CPU_DESCRIPTOR_HANDLE m_srv{};
    D3D12_GPU_DESCRIPTOR_HANDLE m_srvGpu{};
    Visuals::VisualFrame m_frame;
    std::unique_ptr<Visuals::Visual> m_visual;
    std::string m_id;
    std::string m_failed;
    std::uint64_t m_heard = 0;
    float m_quiet = 0.0f;
    std::array<float, 4096> m_left{};
    std::array<float, 4096> m_right{};
};
}
