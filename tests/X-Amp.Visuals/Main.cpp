// Draws visualizers on this PC and saves what they show, to judge them without an Xbox.
//
//   X-Amp.Visuals <pcm.f32> <out dir> <width> <height> <seconds,...> <name> [name ...]
//
// The sound is raw 32-bit float stereo at 48 kHz (ffmpeg -i x.mp3 -f f32le -ac 2 -ar 48000 x.f32).
#include "Visuals/Pulsr/PulsrStage.h"
#include "Visuals/Visual.h"

#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

using Microsoft::WRL::ComPtr;
using namespace XAmp::Visuals;

namespace
{
void SavePng(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* texture, const std::wstring& path)
{
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.BindFlags = 0;
    desc.MiscFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    device->CreateTexture2D(&desc, nullptr, &copy);
    context->CopyResource(copy.Get(), texture);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped);

    ComPtr<IWICImagingFactory> wic;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    ComPtr<IWICStream> stream;
    wic->CreateStream(&stream);
    stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    ComPtr<IWICBitmapEncoder> encoder;
    wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    ComPtr<IWICBitmapFrameEncode> frame;
    encoder->CreateNewFrame(&frame, nullptr);
    frame->Initialize(nullptr);
    frame->SetSize(desc.Width, desc.Height);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&format);
    frame->WritePixels(desc.Height, mapped.RowPitch, mapped.RowPitch * desc.Height, static_cast<BYTE*>(mapped.pData));
    frame->Commit();
    encoder->Commit();
    context->Unmap(copy.Get(), 0);
}
}

int Run(int argc, char** argv)
{
    if (argc < 7)
    {
        std::puts("X-Amp.Visuals <pcm.f32> <out dir> <width> <height> <seconds,...> <name> [name ...]");
        return 2;
    }
    (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    std::vector<float> pcm(static_cast<std::size_t>(file.tellg()) / sizeof(float));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(pcm.data()), static_cast<std::streamsize>(pcm.size() * sizeof(float)));

    const auto width = static_cast<UINT>(std::atoi(argv[3]));
    const auto height = static_cast<UINT>(std::atoi(argv[4]));
    std::vector<int> shots;
    std::stringstream times(argv[5]);
    for (std::string each; std::getline(times, each, ',');)
        shots.push_back(static_cast<int>(std::atof(each.c_str()) * 60.0));

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context);
    std::string error;
    if (FAILED(hr) || !OpenCanvas(device.Get(), error))
    {
        std::printf("no device: 0x%08X %s\n", static_cast<unsigned>(hr), error.c_str());
        return 1;
    }

    Pulsr::SetAssets(XAMP_ASSETS L"/pulsr");
    Pulsr::SetLog([](const std::string& line) { std::puts(line.c_str()); });
    Pulsr::SetInStep(true);

    for (int a = 6; a < argc; ++a)
    {
        const std::string name = argv[a];
        D3D11_TEXTURE2D_DESC desc{ width, height, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT,
            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        ComPtr<ID3D11Texture2D> texture;
        device->CreateTexture2D(&desc, nullptr, &texture);

        auto visual = MakeVisual(name);
        if (!visual)
        {
            std::printf("%s: unknown\n", name.c_str());
            continue;
        }
        ComPtr<ID3D11RenderTargetView> view;
        device->CreateRenderTargetView(texture.Get(), nullptr, &view);
        const VisualFrame frame{ view.Get(), CanvasRenderTarget::Wrap(texture.Get(), 96.0f * static_cast<float>(height) / 540.0f),
            static_cast<int>(width), static_cast<int>(height), 1.0f / 60.0f };
        double total = 0.0;
        for (int f = 0; f <= shots.back(); ++f)
        {
            std::array<float, 800> left{};
            std::array<float, 800> right{};
            for (std::size_t i = 0; i < left.size(); ++i)
            {
                const std::size_t at = (static_cast<std::size_t>(f) * left.size() + i) * 2 % (pcm.size() - 1);
                left[i] = pcm[at];
                right[i] = pcm[at + 1];
            }
            visual->Push(left.data(), right.data(), left.size());
            const auto t0 = std::chrono::steady_clock::now();
            visual->Render(frame);
            total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (std::find(shots.begin(), shots.end(), f) != shots.end())
            {
                const std::string path = std::string(argv[2]) + "/" + name + "_" + std::to_string(f / 60) + ".png";
                SavePng(device.Get(), context.Get(), texture.Get(), std::wstring(path.begin(), path.end()));
            }
        }
        std::printf("%s: %.2f ms a frame on the CPU\n", name.c_str(), total / (shots.back() + 1));
    }
    return 0;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try
    {
        return Run(argc, argv);
    }
    catch (const std::exception& e)
    {
        std::printf("stopped: %s\n", e.what());
        return 1;
    }
}
