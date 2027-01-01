#include "PulsrStage.h"

#include <Windows.h>
#include <d3d11_1.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace XAmp::Visuals::Pulsr
{
using Microsoft::WRL::ComPtr;

namespace
{
std::wstring g_assets;
void (*g_say)(const std::string&) = nullptr;
bool g_inStep = false;

// The most groups WebGPU has bound at once.
constexpr unsigned kGroups = 4;
// Digits kept after a number's point when a shader is looked up: engines write the last ones differently.
constexpr int kDigits = 12;

std::uint64_t KeyOf(std::string_view wgsl, std::string_view entry)
{
    std::uint64_t key = 14695981039346656037ull;
    const auto add = [&](char c) { key = (key ^ static_cast<std::uint8_t>(c)) * 1099511628211ull; };
    int digits = -1;
    for (const char c : wgsl)
    {
        if (c == '\r')
            continue;
        if (c == '.')
            digits = 0;
        else if (digits >= 0 && c >= '0' && c <= '9')
        {
            if (++digits > kDigits)
                continue;
        }
        else
            digits = -1;
        add(c);
    }
    add('\0');
    for (const char c : entry)
        add(c);
    return key;
}

void Must(HRESULT hr, const char* what)
{
    if (SUCCEEDED(hr))
        return;
    char text[128]{};
    std::snprintf(text, sizeof(text), "could not %s (0x%08X)", what, static_cast<unsigned>(hr));
    throw std::runtime_error(text);
}
}

void SetAssets(std::wstring folder) { g_assets = std::move(folder); }

std::wstring AssetPath(const std::string& name)
{
    if (g_assets.empty())
    {
        wchar_t path[1024]{};
        GetModuleFileNameW(nullptr, path, 1024);
        g_assets = path;
        g_assets.resize(g_assets.find_last_of(L'\\') + 1);
        g_assets += L"Assets\\pulsr";
    }
    return g_assets + L"\\" + std::wstring(name.begin(), name.end());
}

void SetLog(void (*say)(const std::string&)) { g_say = say; }
void Say(const std::string& line)
{
    if (g_say)
        g_say(line);
}
void SetInStep(bool inStep) { g_inStep = inStep; }

// The graphics card as the script knows it: things by number, and lists of commands.
struct Stage::Card
{
    struct Buffer
    {
        ComPtr<ID3D11Buffer> made;
        // Constants can only be handed over whole, so what they hold is kept here.
        std::vector<std::uint8_t> held;
        unsigned size = 0;
        bool constants = false;
    };
    struct Texture
    {
        ComPtr<ID3D11Resource> made;
        unsigned width = 0;
        unsigned height = 0;
        unsigned mips = 1;
        unsigned samples = 1;
        DXGI_FORMAT format{};
        bool picture = false;
        bool deep = false;
    };
    struct View
    {
        std::uint32_t texture = 0;
        unsigned dimension = 0;
        DXGI_FORMAT format{};
        unsigned mip = 0;
        unsigned mips = 1;
        unsigned layer = 0;
        unsigned layers = 1;
        ComPtr<ID3D11ShaderResourceView> read;
        ComPtr<ID3D11RenderTargetView> drawn;
        ComPtr<ID3D11DepthStencilView> depth;
    };
    struct Entry
    {
        unsigned binding = 0;
        bool buffer = false;
        std::uint32_t id = 0;
        unsigned offset = 0;
        unsigned size = 0;
    };
    // Where a shader has what it reads: a place in a WebGPU group, and one of Direct3D 11's slots.
    struct Place
    {
        std::uint8_t kind = 0; // constants, a texture, a sampler
        std::uint8_t group = 0;
        std::uint8_t binding = 0;
        std::uint8_t slot = 0;
    };
    struct Compiled
    {
        std::vector<Place> places;
        std::string code;
    };
    struct Pipeline
    {
        std::vector<Place> vertexPlaces;
        std::vector<Place> pixelPlaces;
        ComPtr<ID3D11VertexShader> vertex;
        ComPtr<ID3D11PixelShader> pixel;
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11RasterizerState> raster;
        ComPtr<ID3D11DepthStencilState> depth;
        ComPtr<ID3D11BlendState> blend;
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        std::vector<unsigned> strides;
    };

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext1> context;
    std::unordered_map<std::uint64_t, Compiled> compiled;
    std::unordered_map<std::uint32_t, Buffer> buffers;
    std::unordered_map<std::uint32_t, Texture> textures;
    std::unordered_map<std::uint32_t, View> views;
    std::unordered_map<std::uint32_t, ComPtr<ID3D11SamplerState>> samplers;
    std::unordered_map<std::uint32_t, std::string> shaders;
    std::unordered_map<std::uint32_t, std::vector<Entry>> groups;
    std::unordered_map<std::uint32_t, Pipeline> pipelines;

    // The pass being drawn.
    std::array<std::pair<std::uint32_t, unsigned>, 8> streams{};
    std::array<float, 4> blend{ 1, 1, 1, 1 };
    std::array<std::uint32_t, kGroups> bound{};
    const Pipeline* pipeline = nullptr;
    // Whether what is bound is still to be handed to the pipeline's shaders.
    bool rebind = false;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> resolves;
    bool skips = false;

    Card() : device(CanvasD3D())
    {
        Must(CanvasD3DContext()->QueryInterface(IID_PPV_ARGS(&context)), "reach Direct3D 11.1");
        std::ifstream file(AssetPath("shaders.bin"), std::ios::binary);
        std::uint32_t count = 0;
        file.read(reinterpret_cast<char*>(&count), 4);
        for (std::uint32_t i = 0; i < count && file; ++i)
        {
            std::uint64_t key = 0;
            std::uint32_t places = 0;
            std::uint32_t size = 0;
            file.read(reinterpret_cast<char*>(&key), 8);
            file.read(reinterpret_cast<char*>(&places), 4);
            file.read(reinterpret_cast<char*>(&size), 4);
            Compiled& one = compiled[key];
            one.places.resize(places);
            file.read(reinterpret_cast<char*>(one.places.data()), static_cast<std::streamsize>(places * sizeof(Place)));
            one.code.resize(size);
            file.read(one.code.data(), size);
        }
        if (compiled.empty())
            throw std::runtime_error("the shaders are missing");
    }

    const Compiled& Find(std::uint32_t module, const std::string& entry)
    {
        const auto found = compiled.find(KeyOf(shaders[module], entry));
        if (found == compiled.end())
            throw std::runtime_error("no compiled form of a shader (" + entry + ", " + std::to_string(shaders[module].size()) + " characters)");
        return found->second;
    }

    void Make(const Order& order)
    {
        std::istringstream in(order.text);
        if (order.what == "shader")
            shaders[order.id] = order.text;
        else if (order.what == "buffer")
            MakeBuffer(order.id, in);
        else if (order.what == "texture" || order.what == "picture")
            MakeTexture(order.id, in, order.what == "picture");
        else if (order.what == "view")
        {
            View v;
            int format = 0;
            in >> v.texture >> v.dimension >> format >> v.mip >> v.mips >> v.layer >> v.layers;
            v.format = static_cast<DXGI_FORMAT>(format);
            views[order.id] = v;
        }
        else if (order.what == "sampler")
            MakeSampler(order.id, in);
        else if (order.what == "group")
        {
            auto& group = groups[order.id];
            Entry e;
            while (in >> e.binding >> e.buffer >> e.id >> e.offset >> e.size)
                group.push_back(e);
        }
        else if (order.what == "pipeline")
            MakePipeline(order.id, in);
    }

    void MakeBuffer(std::uint32_t id, std::istringstream& in)
    {
        constexpr unsigned kIndex = 16, kVertex = 32, kUniform = 64;
        unsigned usage = 0;
        Buffer b;
        in >> b.size >> usage;
        b.constants = (usage & kUniform) != 0;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = (std::max(b.size, 16u) + 15u) & ~15u;
        desc.BindFlags = b.constants ? D3D11_BIND_CONSTANT_BUFFER
            : ((usage & kIndex) ? D3D11_BIND_INDEX_BUFFER : 0u) | ((usage & kVertex) ? D3D11_BIND_VERTEX_BUFFER : 0u);
        if (b.constants)
            b.held.resize(desc.ByteWidth);
        Must(device->CreateBuffer(&desc, nullptr, &b.made), "make a buffer");
        buffers[id] = std::move(b);
    }

    void MakeTexture(std::uint32_t id, std::istringstream& in, bool picture)
    {
        constexpr unsigned kTextureBinding = 4, kAttachment = 16;
        unsigned depth = 1, usage = 0;
        int format = 0;
        bool solid = false;
        Texture t;
        in >> t.width >> t.height >> depth >> format >> usage >> t.mips >> t.samples >> solid;
        t.format = static_cast<DXGI_FORMAT>(format);
        t.picture = picture;
        t.deep = t.format == DXGI_FORMAT_D32_FLOAT;
        if (!picture && solid)
        {
            const D3D11_TEXTURE3D_DESC desc{ t.width, t.height, depth, t.mips, t.format, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
            ComPtr<ID3D11Texture3D> made;
            Must(device->CreateTexture3D(&desc, nullptr, &made), "make a solid texture");
            t.made = made;
        }
        else if (!picture)
        {
            D3D11_TEXTURE2D_DESC desc{ t.width, t.height, t.mips, depth, t.format, { t.samples, 0 }, D3D11_USAGE_DEFAULT, 0, 0, 0 };
            if (t.deep)
                desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            else
                desc.BindFlags = ((usage & kTextureBinding) ? D3D11_BIND_SHADER_RESOURCE : 0u) | ((usage & kAttachment) ? D3D11_BIND_RENDER_TARGET : 0u);
            if (depth == 6 && t.width == t.height && t.samples == 1)
                desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
            ComPtr<ID3D11Texture2D> made;
            Must(device->CreateTexture2D(&desc, nullptr, &made), "make a texture");
            t.made = made;
        }
        textures[id] = std::move(t);
    }

    void MakeSampler(std::uint32_t id, std::istringstream& in)
    {
        int u = 3, v = 3, w = 3;
        unsigned min = 0, mag = 0, mip = 0, aniso = 1;
        int compare = 0;
        D3D11_SAMPLER_DESC desc{};
        in >> u >> v >> w >> min >> mag >> mip >> aniso >> desc.MinLOD >> desc.MaxLOD >> compare;
        desc.AddressU = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(u);
        desc.AddressV = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(v);
        desc.AddressW = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(w);
        desc.Filter = static_cast<D3D11_FILTER>(aniso > 1 ? D3D11_FILTER_ANISOTROPIC : (min << 4) | (mag << 2) | mip);
        desc.Filter = static_cast<D3D11_FILTER>(desc.Filter | (compare ? 0x80 : 0));
        desc.MaxAnisotropy = std::max(aniso, 1u);
        desc.ComparisonFunc = static_cast<D3D11_COMPARISON_FUNC>(compare ? compare : D3D11_COMPARISON_NEVER);
        Must(device->CreateSamplerState(&desc, &samplers[id]), "make a sampler");
    }

    void MakePipeline(std::uint32_t id, std::istringstream& in)
    {
        Pipeline p;
        std::uint32_t vertex = 0, fragment = 0;
        std::string vertexEntry, fragmentEntry;
        int topology = 0, cull = 0, compare = 0, bias = 0;
        bool ccw = true, depth = false, writes = false, coverage = false;
        float slope = 0.0f;
        std::size_t count = 0;
        in >> vertex >> vertexEntry >> fragment >> fragmentEntry >> topology >> cull >> ccw >> depth >> writes >> compare >> bias >> slope >> coverage >> count;
        p.topology = static_cast<D3D11_PRIMITIVE_TOPOLOGY>(topology);

        std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
        for (unsigned slot = 0; slot < count; ++slot)
        {
            unsigned stride = 0, many = 0;
            bool instance = false;
            in >> stride >> instance >> many;
            p.strides.push_back(stride);
            for (unsigned i = 0; i < many; ++i)
            {
                unsigned place = 0, offset = 0;
                int format = 0;
                in >> place >> offset >> format;
                elements.push_back({ "LOC", place, static_cast<DXGI_FORMAT>(format), slot, offset,
                    instance ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, instance ? 1u : 0u });
            }
        }
        const Compiled& corners = Find(vertex, vertexEntry);
        const std::string& code = corners.code;
        p.vertexPlaces = corners.places;
        Must(device->CreateVertexShader(code.data(), code.size(), nullptr, &p.vertex), "make a vertex shader");
        if (!elements.empty())
            Must(device->CreateInputLayout(elements.data(), static_cast<UINT>(elements.size()), code.data(), code.size(), &p.layout), "lay out the corners");
        if (fragment)
        {
            const Compiled& points = Find(fragment, fragmentEntry);
            const std::string& pixel = points.code;
            p.pixelPlaces = points.places;
            Must(device->CreatePixelShader(pixel.data(), pixel.size(), nullptr, &p.pixel), "make a pixel shader");
        }

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = static_cast<D3D11_CULL_MODE>(cull);
        raster.FrontCounterClockwise = ccw;
        raster.DepthBias = bias;
        raster.SlopeScaledDepthBias = slope;
        raster.DepthClipEnable = TRUE;
        raster.ScissorEnable = TRUE;
        raster.MultisampleEnable = TRUE;
        Must(device->CreateRasterizerState(&raster, &p.raster), "set the raster up");

        D3D11_DEPTH_STENCIL_DESC deep{};
        deep.DepthEnable = depth && (writes || compare != D3D11_COMPARISON_ALWAYS);
        deep.DepthWriteMask = writes ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        deep.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(compare);
        Must(device->CreateDepthStencilState(&deep, &p.depth), "set the depth up");

        D3D11_BLEND_DESC blends{};
        blends.AlphaToCoverageEnable = coverage;
        blends.IndependentBlendEnable = TRUE;
        for (auto& target : blends.RenderTarget)
            target = { FALSE, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, 15 };
        std::size_t targets = 0;
        in >> targets;
        for (std::size_t i = 0; i < std::min<std::size_t>(targets, 8); ++i)
        {
            auto& target = blends.RenderTarget[i];
            int mask = 15;
            bool on = false;
            in >> mask >> on;
            target.RenderTargetWriteMask = static_cast<UINT8>(mask);
            if (!on)
                continue;
            int n[6]{};
            for (int& each : n)
                in >> each;
            // The factors of alpha cannot be named after colour in Direct3D.
            const auto ofAlpha = [](int factor) { return static_cast<D3D11_BLEND>(factor == 3 ? 5 : factor == 4 ? 6 : factor == 9 ? 7 : factor == 10 ? 8 : factor); };
            target = { TRUE, static_cast<D3D11_BLEND>(n[0]), static_cast<D3D11_BLEND>(n[1]), static_cast<D3D11_BLEND_OP>(n[2]),
                ofAlpha(n[3]), ofAlpha(n[4]), static_cast<D3D11_BLEND_OP>(n[5]), target.RenderTargetWriteMask };
        }
        Must(device->CreateBlendState(&blends, &p.blend), "set the blending up");
        if (!in)
            throw std::runtime_error("a pipeline was not described in full");
        pipelines[id] = std::move(p);
    }

    void Data(const Order& order)
    {
        if (order.what == "buffer")
        {
            Buffer& b = buffers.at(order.id);
            const auto size = static_cast<unsigned>(order.bytes.size());
            if (size == 0 || order.at + size > ((std::max(b.size, 16u) + 15u) & ~15u))
                return;
            if (b.constants)
            {
                std::memcpy(b.held.data() + order.at, order.bytes.data(), size);
                context->UpdateSubresource(b.made.Get(), 0, nullptr, b.held.data(), 0, 0);
                return;
            }
            const D3D11_BOX box{ order.at, 0, 0, order.at + size, 1, 1 };
            context->UpdateSubresource(b.made.Get(), 0, &box, order.bytes.data(), 0, 0);
            return;
        }
        const Texture& t = textures.at(order.id);
        unsigned mip = 0, x = 0, y = 0, z = 0, w = 0, h = 0, d = 0;
        if (std::sscanf(order.text.c_str(), "%u,%u,%u,%u,%u,%u,%u", &mip, &x, &y, &z, &w, &h, &d) != 7 || !t.made)
            return;
        D3D11_RESOURCE_DIMENSION dimension{};
        t.made->GetType(&dimension);
        const std::size_t slice = std::size_t{ order.pitch } * h;
        if (order.pitch == 0 || slice * d > order.bytes.size() + order.pitch)
            return;
        if (dimension == D3D11_RESOURCE_DIMENSION_TEXTURE3D)
        {
            const D3D11_BOX box{ x, y, z, x + w, y + h, z + d };
            context->UpdateSubresource(t.made.Get(), mip, &box, order.bytes.data(), order.pitch, static_cast<UINT>(slice));
            return;
        }
        const D3D11_BOX box{ x, y, 0, x + w, y + h, 1 };
        for (unsigned i = 0; i < d; ++i)
            context->UpdateSubresource(t.made.Get(), D3D11CalcSubresource(mip, z + i, t.mips), &box, order.bytes.data() + slice * i, order.pitch, 0);
    }

    ID3D11ShaderResourceView* Read(std::uint32_t id)
    {
        View& v = views.at(id);
        const auto found = textures.find(v.texture);
        if (v.read || found == textures.end() || !found->second.made)
            return v.read.Get();
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.Format = v.format;
        if (found->second.samples > 1)
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        else if (v.dimension == 1)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            desc.Texture2DArray = { v.mip, v.mips, v.layer, v.layers };
        }
        else if (v.dimension == 2)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
            desc.Texture3D = { v.mip, v.mips };
        }
        else if (v.dimension == 3)
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
            desc.TextureCube = { v.mip, v.mips };
        }
        else
        {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D = { v.mip, v.mips };
        }
        Must(device->CreateShaderResourceView(found->second.made.Get(), &desc, &v.read), "read a texture");
        return v.read.Get();
    }

    ID3D11RenderTargetView* Drawn(std::uint32_t id, const VisualFrame& frame)
    {
        View& v = views.at(id);
        const Texture& t = textures.at(v.texture);
        if (t.picture)
            return frame.view;
        if (!v.drawn)
        {
            D3D11_RENDER_TARGET_VIEW_DESC desc{};
            desc.Format = v.format;
            if (t.samples > 1)
                desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
            else
            {
                desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                desc.Texture2DArray = { v.mip, v.layer, 1 };
            }
            Must(device->CreateRenderTargetView(t.made.Get(), &desc, &v.drawn), "draw into a texture");
        }
        return v.drawn.Get();
    }

    ID3D11DepthStencilView* Depth(std::uint32_t id)
    {
        View& v = views.at(id);
        if (!v.depth)
        {
            const Texture& t = textures.at(v.texture);
            D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
            desc.Format = t.format;
            desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
            desc.Texture2DArray = { v.mip, v.layer, 1 };
            Must(device->CreateDepthStencilView(t.made.Get(), t.samples > 1 ? nullptr : &desc, &v.depth), "keep depth");
        }
        return v.depth.Get();
    }

    // Hands a stage what its shader reads from the groups that are bound.
    template <class Constants, class Textures, class Samplers>
    void Bind(const std::vector<Place>& places, Constants constants, Textures textures_, Samplers samplers_)
    {
        for (const Place& place : places)
        {
            const auto group = groups.find(bound[place.group % kGroups]);
            if (group == groups.end())
                continue;
            const auto e = std::find_if(group->second.begin(), group->second.end(), [&](const Entry& each) { return each.binding == place.binding; });
            if (e == group->second.end())
                continue;
            if (place.kind == 0)
            {
                ID3D11Buffer* buffer[] = { buffers.at(e->id).made.Get() };
                const UINT first[] = { e->offset / 16 };
                const UINT count[] = { ((e->size + 255) / 256) * 16 };
                (context.Get()->*constants)(place.slot, 1, buffer, first, count);
            }
            else if (place.kind == 1)
            {
                ID3D11ShaderResourceView* view[] = { Read(e->id) };
                (context.Get()->*textures_)(place.slot, 1, view);
            }
            else
            {
                (context.Get()->*samplers_)(place.slot, 1, samplers.at(e->id).GetAddressOf());
            }
        }
    }

    void Streams()
    {
        if (rebind)
        {
            Bind(pipeline->vertexPlaces, &ID3D11DeviceContext1::VSSetConstantBuffers1, &ID3D11DeviceContext1::VSSetShaderResources, &ID3D11DeviceContext1::VSSetSamplers);
            Bind(pipeline->pixelPlaces, &ID3D11DeviceContext1::PSSetConstantBuffers1, &ID3D11DeviceContext1::PSSetShaderResources, &ID3D11DeviceContext1::PSSetSamplers);
            rebind = false;
        }
        for (unsigned slot = 0; slot < pipeline->strides.size(); ++slot)
        {
            const auto& [id, offset] = streams[slot];
            const auto found = buffers.find(id);
            ID3D11Buffer* buffer[] = { found == buffers.end() ? nullptr : found->second.made.Get() };
            context->IASetVertexBuffers(slot, 1, buffer, &pipeline->strides[slot], &offset);
        }
    }

    void Do(const std::vector<double>& list, const VisualFrame& frame)
    {
        std::size_t at = 0;
        const auto next = [&] { return at < list.size() ? list[at++] : 0.0; };
        const auto whole = [&] { return static_cast<unsigned>(next()); };
        while (at < list.size())
        {
            switch (whole())
            {
            case 1: BeginPass(whole, next, frame); break;
            case 2:
                context->OMSetRenderTargets(0, nullptr, nullptr);
                for (const auto& [from, to] : resolves)
                {
                    const View& a = views.at(from);
                    const View& b = views.at(to);
                    context->ResolveSubresource(textures.at(b.texture).made.Get(), D3D11CalcSubresource(b.mip, b.layer, textures.at(b.texture).mips),
                        textures.at(a.texture).made.Get(), 0, a.format);
                }
                resolves.clear();
                skips = false;
                break;
            case 3:
                pipeline = &pipelines.at(whole());
                rebind = true;
                context->VSSetShader(pipeline->vertex.Get(), nullptr, 0);
                context->PSSetShader(pipeline->pixel.Get(), nullptr, 0);
                context->IASetInputLayout(pipeline->layout.Get());
                context->IASetPrimitiveTopology(pipeline->topology);
                context->RSSetState(pipeline->raster.Get());
                context->OMSetDepthStencilState(pipeline->depth.Get(), 0);
                context->OMSetBlendState(pipeline->blend.Get(), blend.data(), 0xFFFFFFFFu);
                break;
            case 4: { const unsigned group = whole() % kGroups; bound[group] = whole(); rebind = true; break; }
            case 5: { const unsigned slot = whole() & 7; streams[slot].first = whole(); streams[slot].second = whole(); break; }
            case 6:
            {
                const auto found = buffers.find(whole());
                const DXGI_FORMAT format = whole() == 4 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;
                context->IASetIndexBuffer(found == buffers.end() ? nullptr : found->second.made.Get(), format, whole());
                break;
            }
            case 7:
            {
                const unsigned count = whole(), instances = whole(), first = whole(), firstInstance = whole();
                if (skips || !pipeline) break;
                Streams();
                context->DrawInstanced(count, instances, first, firstInstance);
                break;
            }
            case 8:
            {
                const unsigned count = whole(), instances = whole(), first = whole();
                const int base = static_cast<int>(next());
                const unsigned firstInstance = whole();
                if (skips || !pipeline) break;
                Streams();
                context->DrawIndexedInstanced(count, instances, first, base, firstInstance);
                break;
            }
            case 9:
            {
                D3D11_VIEWPORT v{};
                for (float* each : { &v.TopLeftX, &v.TopLeftY, &v.Width, &v.Height, &v.MinDepth, &v.MaxDepth })
                    *each = static_cast<float>(next());
                context->RSSetViewports(1, &v);
                break;
            }
            case 10:
            {
                const long x = static_cast<long>(next()), y = static_cast<long>(next()), w = static_cast<long>(next()), h = static_cast<long>(next());
                const D3D11_RECT r{ x, y, x + w, y + h };
                context->RSSetScissorRects(1, &r);
                break;
            }
            case 11: for (float& each : blend) each = static_cast<float>(next()); break;
            case 12: next(); break;
            case 13:
            {
                unsigned n[13]{};
                for (unsigned& each : n) each = whole();
                const Texture& from = textures.at(n[0]);
                const Texture& to = textures.at(n[5]);
                if (!from.made || !to.made) break;
                const D3D11_BOX box{ n[2], n[3], 0, n[2] + n[10], n[3] + n[11], 1 };
                for (unsigned i = 0; i < n[12]; ++i)
                    context->CopySubresourceRegion(to.made.Get(), D3D11CalcSubresource(n[6], n[9] + i, to.mips), n[7], n[8], 0,
                        from.made.Get(), D3D11CalcSubresource(n[1], n[4] + i, from.mips), from.deep ? nullptr : &box);
                break;
            }
            case 14:
            {
                const Buffer& from = buffers.at(whole());
                const unsigned a = whole();
                const Buffer& to = buffers.at(whole());
                const unsigned b = whole(), size = whole();
                const D3D11_BOX box{ a, 0, 0, a + size, 1, 1 };
                context->CopySubresourceRegion(to.made.Get(), 0, b, 0, 0, from.made.Get(), 0, &box);
                break;
            }
            case 15:
            {
                const unsigned id = whole();
                buffers.erase(id);
                textures.erase(id);
                std::erase_if(views, [id](const auto& v) { return v.second.texture == id; });
                break;
            }
            default: throw std::runtime_error("a command the host does not know");
            }
        }
    }

    template <class Whole, class Next>
    void BeginPass(Whole whole, Next next, const VisualFrame& frame)
    {
        // Nothing may be read and drawn into at once: what the last pass read is let go of.
        constexpr UINT all = D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;
        ID3D11ShaderResourceView* none[all]{};
        context->PSSetShaderResources(0, all, none);
        context->VSSetShaderResources(0, all, none);

        std::array<ID3D11RenderTargetView*, 8> targets{};
        const unsigned count = std::min(whole(), 8u);
        unsigned width = 0;
        unsigned height = 0;
        skips = false;
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned id = whole();
            const unsigned resolved = whole();
            const bool clears = whole() != 0;
            float colour[4]{};
            for (float& each : colour)
                each = static_cast<float>(next());
            const View& v = views.at(id);
            const Texture& t = textures.at(v.texture);
            width = std::max(t.width >> v.mip, 1u);
            height = std::max(t.height >> v.mip, 1u);
            // A picture asked for just before the screen changed size.
            if (t.picture && (static_cast<int>(width) != frame.width || static_cast<int>(height) != frame.height))
                skips = true;
            targets[i] = Drawn(id, frame);
            if (clears && !skips)
                context->ClearRenderTargetView(targets[i], colour);
            if (resolved)
                resolves.emplace_back(id, resolved);
        }
        const unsigned deep = whole();
        const bool clears = whole() != 0;
        const float depth = static_cast<float>(next());
        next();
        next();
        ID3D11DepthStencilView* kept = deep && !skips ? Depth(deep) : nullptr;
        if (kept && clears)
            context->ClearDepthStencilView(kept, D3D11_CLEAR_DEPTH, depth, 0);
        if (!skips)
            context->OMSetRenderTargets(count, targets.data(), kept);
        const D3D11_VIEWPORT full{ 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f };
        const D3D11_RECT edges{ 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
        context->RSSetViewports(1, &full);
        context->RSSetScissorRects(1, &edges);
        pipeline = nullptr;
    }
};

Stage::Stage(std::string look) : m_look(std::move(look)), m_card(std::make_unique<Card>()) {}
Stage::~Stage() = default;

void Stage::Push(const float* left, const float* right, std::size_t count)
{
    if (m_script)
        m_script->Push(left, right, count);
}

void Stage::Render(const VisualFrame& frame)
{
    if (!m_script)
    {
        m_script = std::make_unique<Script>(m_look, frame.width, frame.height);
        // Black until the script has its first picture.
        constexpr float black[] = { 0.0f, 0.0f, 0.0f, 1.0f };
        m_card->context->ClearRenderTargetView(frame.view, black);
    }
    m_script->Ask(frame.width, frame.height, frame.deltaSeconds);
    const std::deque<Order> orders = m_script->Take(g_inStep);
    if (!orders.empty())
    {
        // Whoever drew last left things bound that are drawn into here.
        m_card->context->ClearState();
        for (const Order& order : orders)
        {
            if (order.kind == Order::Kind::Make)
                m_card->Make(order);
            else if (order.kind == Order::Kind::Data)
                m_card->Data(order);
            else
                m_card->Do(order.numbers, frame);
        }
        m_card->context->ClearState();
    }
    if (const std::string error = m_script->Error(); !error.empty())
        throw std::runtime_error(error);
}
}
