#include "EmblemScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace XAmp::UI
{
using namespace Emblem;

namespace
{
constexpr float kPi = 3.14159265f;

// Places in Assets/about/sprites.png (scripts/make-about-art.py).
constexpr float kSheetW = 1536.0f;
constexpr float kSheetH = 1304.0f;
struct Cut
{
    float x, y, w, h;
    [[nodiscard]] ImVec2 Uv(float u, float v) const { return { (x + w * u) / kSheetW, (y + h * v) / kSheetH }; }
};
constexpr Cut kEmblem{ 0.0f, 0.0f, 768.0f, 768.0f };
constexpr Cut kBolt{ 768.0f, 0.0f, 768.0f, 768.0f };
constexpr Cut kWordmark{ 8.0f, 776.0f, 1010.0f, 255.0f };
constexpr Cut kWordmarkWhite{ 8.0f, 1040.0f, 1010.0f, 255.0f };
constexpr Cut kDot{ 1100.0f, 800.0f, 256.0f, 256.0f };

// Where the glowing line lies in the backdrop, as a fraction of its height.
constexpr float kHorizonV = 0.631f;

struct Pictures
{
    std::uintptr_t backdrop = 0;
    std::uintptr_t sprites = 0;
};
Pictures g_pictures;

float Hash(std::uint32_t n)
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}

void DrawCut(ImDrawList* draw, std::uintptr_t sheet, const Cut& cut, ImVec2 centre, float w, float h, float angle, ImU32 colour)
{
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const auto at = [&](float x, float y) { return ImVec2{ centre.x + x * c - y * s, centre.y + x * s + y * c }; };
    draw->AddImageQuad(reinterpret_cast<ImTextureID>(sheet),
        at(-w * 0.5f, -h * 0.5f), at(w * 0.5f, -h * 0.5f), at(w * 0.5f, h * 0.5f), at(-w * 0.5f, h * 0.5f),
        cut.Uv(0, 0), cut.Uv(1, 0), cut.Uv(1, 1), cut.Uv(0, 1), colour);
}

// A grid over the rectangle whose texture place and colour are asked for at every corner.
template <typename Corner>
void DrawGrid(ImDrawList* draw, std::uintptr_t texture, ImVec2 min, ImVec2 max, int columns, int rows, Corner corner)
{
    draw->PushTextureID(reinterpret_cast<ImTextureID>(texture));
    draw->PrimReserve(columns * rows * 6, (columns + 1) * (rows + 1));
    const unsigned first = draw->_VtxCurrentIdx;
    for (int y = 0; y < rows; ++y)
    {
        for (int x = 0; x < columns; ++x)
        {
            const unsigned a = first + static_cast<unsigned>(y * (columns + 1) + x);
            const unsigned below = a + static_cast<unsigned>(columns) + 1u;
            for (const unsigned i : { a, a + 1u, below + 1u, a, below + 1u, below })
                draw->PrimWriteIdx(static_cast<ImDrawIdx>(i));
        }
    }
    for (int y = 0; y <= rows; ++y)
    {
        for (int x = 0; x <= columns; ++x)
        {
            const ImVec2 pos{
                min.x + (max.x - min.x) * static_cast<float>(x) / static_cast<float>(columns),
                min.y + (max.y - min.y) * static_cast<float>(y) / static_cast<float>(rows) };
            ImVec2 uv;
            ImU32 colour = 0;
            corner(pos, uv, colour);
            draw->PrimWriteVtx(pos, uv, colour);
        }
    }
    draw->PopTextureID();
}

struct Vec3
{
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(Vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
Vec3 Unit(Vec3 a) { return a * (1.0f / std::max(1e-6f, std::sqrt(Dot(a, a)))); }

// A ball is a skin of flat cells, and every cell can push its middle out into a spike.
struct Cell
{
    std::array<Vec3, 3> corners{};
    Vec3 middle;
    Vec3 out;
};

std::vector<Cell> MakeBall()
{
    const float g = 1.618034f;
    const std::array<Vec3, 12> points{ {
        { -1, g, 0 }, { 1, g, 0 }, { -1, -g, 0 }, { 1, -g, 0 }, { 0, -1, g }, { 0, 1, g },
        { 0, -1, -g }, { 0, 1, -g }, { g, 0, -1 }, { g, 0, 1 }, { -g, 0, -1 }, { -g, 0, 1 } } };
    constexpr int kFaces[20][3] = {
        { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
        { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
        { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
    std::vector<Cell> cells;
    const auto add = [&](Vec3 a, Vec3 b, Vec3 c)
    {
        const Vec3 middle = (a + b + c) * (1.0f / 3.0f);
        cells.push_back({ { a, b, c }, middle, Unit(middle) });
    };
    for (const auto& face : kFaces)
    {
        const Vec3 a = Unit(points[static_cast<std::size_t>(face[0])]);
        const Vec3 b = Unit(points[static_cast<std::size_t>(face[1])]);
        const Vec3 c = Unit(points[static_cast<std::size_t>(face[2])]);
        const Vec3 ab = Unit(a + b);
        const Vec3 bc = Unit(b + c);
        const Vec3 ca = Unit(c + a);
        add(a, ab, ca);
        add(b, bc, ab);
        add(c, ca, bc);
        add(ab, bc, ca);
    }
    return cells;
}

ImU32 Lit(Vec3 colour, float alpha)
{
    return ImGui::ColorConvertFloat4ToU32({
        std::min(1.0f, colour.x), std::min(1.0f, colour.y), std::min(1.0f, colour.z), alpha });
}

// Brushed dark metal lit green from the left and orange from the right, like the emblem.
Vec3 Shade(Vec3 normal)
{
    const float key = std::max(0.0f, Dot(normal, Unit({ -0.25f, -0.75f, 0.6f })));
    const float green = std::max(0.0f, Dot(normal, Unit({ -0.9f, 0.1f, 0.25f })));
    const float orange = std::max(0.0f, Dot(normal, Unit({ 0.9f, 0.25f, 0.25f })));
    const float shine = std::pow(key, 12.0f) * 0.5f;
    const Vec3 metal = Vec3{ 0.05f, 0.06f, 0.065f } + Vec3{ 1, 1, 1 } * (key * 0.30f + shine);
    return metal + Vec3{ 0.16f, 0.72f, 0.32f } * (green * green) + Vec3{ 1.0f, 0.42f, 0.10f } * (orange * orange);
}

// spike(i) is how far cell i reaches out, in radii.
template <typename Spike>
void DrawBall(ImDrawList* draw, const std::vector<Cell>& cells, ImVec2 centre, float radius, Vec3 turn, Rgb glow, float light, float alpha, Spike spike)
{
    struct Face
    {
        std::array<ImVec2, 3> at;
        std::array<ImU32, 3> colour;
        ImU32 edge;
        float depth;
    };
    static std::vector<Face> faces; // Only the UI thread draws
    faces.clear();

    const float cx = std::cos(turn.x), sx = std::sin(turn.x);
    const float cy = std::cos(turn.y), sy = std::sin(turn.y);
    const float cz = std::cos(turn.z), sz = std::sin(turn.z);
    const auto rotate = [&](Vec3 p)
    {
        p = { p.x, p.y * cx - p.z * sx, p.y * sx + p.z * cx };
        p = { p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy };
        return Vec3{ p.x * cz - p.y * sz, p.x * sz + p.y * cz, p.z };
    };
    constexpr float kEye = 5.0f;
    const auto project = [&](Vec3 p)
    {
        const float k = radius * kEye / (kEye - p.z);
        return ImVec2{ centre.x + p.x * k, centre.y + p.y * k };
    };
    const ImVec4 glowColour = glow.ToImVec4();
    const Vec3 hot{ glowColour.x, glowColour.y, glowColour.z };

    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const Cell& cell = cells[i];
        const float reach = spike(i);
        const Vec3 out = rotate(cell.out);
        const Vec3 tip = rotate(cell.middle + cell.out * reach);
        for (std::size_t k = 0; k < cell.corners.size(); ++k)
        {
            const Vec3 a = rotate(cell.corners[k]);
            const Vec3 b = rotate(cell.corners[(k + 1) % cell.corners.size()]);
            Vec3 normal = Unit(Cross(b - a, tip - a));
            if (Dot(normal, out) < 0.0f)
                normal = normal * -1.0f;
            if (Dot(normal, Vec3{ 0, 0, kEye } - a) <= 0.0f)
                continue;
            const Vec3 base = Shade(normal) * light;
            const float heat = std::clamp(reach * 1.1f, 0.0f, 1.0f);
            const ImU32 root = Lit(base, alpha);
            faces.push_back({ { project(a), project(b), project(tip) },
                { root, root, Lit(base + hot * (heat * light), alpha) },
                glow.ToImU32(alpha * light * (0.16f + 0.38f * heat)),
                a.z + b.z + tip.z });
        }
    }
    std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.depth < b.depth; });

    const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
    const float line = std::max(1.0f, radius * 0.018f);
    for (const Face& face : faces)
    {
        draw->PrimReserve(3, 3);
        for (std::size_t k = 0; k < 3; ++k)
            draw->PrimVtx(face.at[k], white, face.colour[k]);
        draw->AddPolyline(face.at.data(), 3, face.edge, ImDrawFlags_Closed, line);
    }
}
}

void SetEmblemPictures(std::uintptr_t backdrop, std::uintptr_t sprites) noexcept
{
    g_pictures = { backdrop, sprites };
}

void RenderEmblemScene(
    ImDrawList* draw,
    ImVec2 size,
    const EmblemLayout& layout,
    const Core::Dsp::Analyzer& sound,
    const VisualFxState& fx,
    float t,
    float scale)
{
    const float width = size.x;
    const float height = size.y;
    draw->PushClipRect({ 0.0f, 0.0f }, size, true);
    draw->AddRectFilled({ 0.0f, 0.0f }, size, IM_COL32(6, 9, 12, 255));

    const auto band = [&](std::size_t i) { return std::clamp(sound.bars[i % Core::Dsp::kNumSpectrumBars], 0.0f, 1.0f); };
    const float beat = fx.beatPulse;
    // With no music everything still breathes.
    const float heard = Smooth(0.02f, 0.20f, *std::max_element(sound.bars.begin(), sound.bars.end()));
    const float breath = 0.5f + 0.5f * std::sin(t * 1.9f);
    const float energy = std::clamp(
        (fx.bassSmoothed * 0.65f + beat * 0.5f) * heard + breath * 0.28f * (1.0f - heard), 0.0f, 1.0f);

    const float unit = std::min(height, width * 9.0f / 16.0f) * layout.size;
    const float horizon = height * layout.horizon;
    const ImVec2 hub{ width * layout.hubX, horizon - unit * 0.23f };
    const float shown = Smooth(0.0f, 0.7f, t);

    // Backdrop: the mist sways above the horizon and ripples below it.
    if (g_pictures.backdrop != 0)
    {
        const float imageW = std::max(width, height * 16.0f / 9.0f) * layout.zoom;
        const float imageH = imageW * 9.0f / 16.0f;
        const ImVec2 origin{ hub.x - imageW * 0.5f, horizon - imageH * kHorizonV };
        for (int layer = 0; layer < 2; ++layer)
        {
            const float time = layer == 0 ? t : -t * 0.8f + 40.0f;
            DrawGrid(draw, g_pictures.backdrop, { 0.0f, 0.0f }, { width, height }, 40, 48,
                [&](ImVec2 pos, ImVec2& uv, ImU32& colour)
                {
                    const float u = (pos.x - origin.x) / imageW;
                    const float v = (pos.y - origin.y) / imageH;
                    const float above = Smooth(0.02f, 0.26f, kHorizonV - v);
                    const float below = Smooth(0.0f, 0.25f, v - kHorizonV);
                    const float du = (std::sin(v * 9.0f + time * 0.47f) + 0.6f * std::sin(u * 8.0f - time * 0.31f)) * 0.017f * above
                        + std::sin(v * 38.0f - time * 1.5f) * 0.005f * below;
                    const float dv = (std::sin(u * 9.0f + time * 0.41f) + 0.5f * std::sin(u * 17.0f - time * 0.63f)) * 0.021f * above;
                    uv = { std::clamp(u + du, 0.002f, 0.998f), std::clamp(v + dv, 0.002f, 0.998f) };
                    const float wave = 0.5f + 0.5f * std::sin(u * 7.0f + v * 3.0f + time * 0.6f);
                    const float level = (0.70f + 0.30f * std::max(energy, wave * 0.6f)) * shown;
                    const int c = static_cast<int>(255.0f * level);
                    colour = IM_COL32(c, c, c, layer == 0 ? 255 : static_cast<int>(130.0f * wave));
                });
        }
    }

    // Live spectrum along the horizon, outward from the emblem, with its reflection.
    const float barStep = (std::min(hub.x, width - hub.x) - unit * 0.055f) / 32.5f;
    for (int side = -1; side <= 1; side += 2)
    {
        const Rgb colour = side < 0 ? kGreen : kOrange;
        for (std::size_t i = 0; i < Core::Dsp::kNumSpectrumBars; ++i)
        {
            const float n = static_cast<float>(i);
            const float idle = 0.05f + 0.07f * (0.5f + 0.5f * std::sin(t * 1.6f + n * 0.55f));
            const float tall = std::max(idle, band(i)) * unit * 0.15f * shown;
            const float x = hub.x + static_cast<float>(side) * (unit * 0.055f + n * barStep);
            const float half = barStep * 0.29f;
            const float fade = 1.0f - Smooth(20.0f, 33.0f, n) * 0.75f;
            const ImU32 strong = Rgb::Lerp(colour, kGold, 0.35f).ToImU32(0.85f * fade * shown);
            const ImU32 weak = colour.ToImU32(0.18f * fade * shown);
            const ImU32 none = colour.ToImU32(0.0f);
            draw->AddRectFilledMultiColor({ x - half, horizon - tall }, { x + half, horizon }, weak, weak, strong, strong);
            draw->AddRectFilledMultiColor({ x - half, horizon }, { x + half, horizon + tall * 0.55f }, weak, weak, none, none);
        }

        // The sound's own wave weaves through the bars.
        const auto& scope = side < 0 ? sound.scopeL : sound.scopeR;
        std::array<ImVec2, 97> wave;
        const float reach = side < 0 ? hub.x : width - hub.x;
        for (std::size_t i = 0; i < wave.size(); ++i)
        {
            const float n = static_cast<float>(i) / static_cast<float>(wave.size() - 1);
            const float sample = std::clamp(scope[i * (Core::Dsp::kScopeSamples - 1) / (wave.size() - 1)], -1.0f, 1.0f);
            const float drift = std::sin(n * 19.0f - t * 1.7f) * 0.35f * std::sin(n * 5.0f + t * 0.5f);
            wave[i] = { hub.x + static_cast<float>(side) * n * reach,
                horizon + (sample + drift * 0.45f) * unit * 0.085f * std::sin(std::min(1.0f, n * 1.15f) * kPi) };
        }
        const int count = static_cast<int>(wave.size());
        draw->AddPolyline(wave.data(), count, colour.ToImU32(0.13f * shown), 0, 9.0f * scale);
        draw->AddPolyline(wave.data(), count, Rgb::Lerp(colour, kGold, 0.3f).ToImU32(0.75f * shown), 0, 1.8f * scale);
    }

    const float arrive = std::clamp((t - 0.15f) / 0.8f, 0.0f, 1.0f);
    const float back = arrive - 1.0f;
    const float pop = 1.0f + 2.70158f * back * back * back + 1.70158f * back * back;
    const float emblemSize = unit * 0.45f * pop * (1.0f + 0.018f * breath + 0.075f * energy);
    const ImVec2 emblem{ hub.x, hub.y + std::sin(t * 0.9f) * unit * 0.008f };
    const float rim = emblemSize * 0.44f;
    const float sway = std::sin(t * 0.6f) * 0.035f + beat * 0.02f * std::sin(t * 23.0f);

    // Shock waves: one on every beat, or now and then in silence.
    const auto ring = [&](float progress, float strength)
    {
        const float fade = (1.0f - progress) * (1.0f - progress) * strength * shown;
        const float r = rim * (1.0f + progress * 1.15f);
        draw->PathArcTo(emblem, r, kPi * 0.5f, kPi * 1.5f, 64);
        draw->PathStroke(kGreen.ToImU32(0.55f * fade), 0, (1.0f + 5.0f * (1.0f - progress)) * scale);
        draw->PathArcTo(emblem, r, -kPi * 0.5f, kPi * 0.5f, 64);
        draw->PathStroke(kOrange.ToImU32(0.55f * fade), 0, (1.0f + 5.0f * (1.0f - progress)) * scale);
    };
    for (const auto& r : fx.rings)
        if (r.active)
            ring(r.progress, r.intensity);
    if (heard < 1.0f)
        ring(std::fmod(t, 3.3f) / 3.3f, 0.5f * (1.0f - heard));

    // Spiked balls circling the emblem; the far half of each orbit passes behind it.
    struct Body
    {
        float orbit, tilt, lift, speed, phase, size;
    };
    constexpr std::array<Body, 7> kBodies{ {
        { 0.41f, 0.085f, 0.02f, 0.34f, 0.3f, 0.050f },
        { 0.47f, -0.070f, -0.03f, -0.27f, 1.9f, 0.050f },
        { 0.50f, 0.100f, -0.10f, 0.22f, 3.6f, 0.036f },
        { 0.38f, 0.110f, 0.05f, 0.40f, 4.3f, 0.034f },
        { 0.52f, 0.050f, 0.07f, -0.19f, 5.2f, 0.042f },
        { 0.35f, -0.120f, -0.05f, -0.45f, 2.6f, 0.028f },
        { 0.45f, 0.030f, -0.19f, 0.30f, 5.6f, 0.030f },
    } };
    static const std::vector<Cell> ball = MakeBall();
    const auto bodies = [&](bool front)
    {
        std::array<std::size_t, kBodies.size()> order;
        std::iota(order.begin(), order.end(), std::size_t{ 0 });
        const auto depth = [&](std::size_t i) { return std::sin(kBodies[i].phase + t * kBodies[i].speed); };
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return depth(a) < depth(b); });
        for (const std::size_t i : order)
        {
            const Body& body = kBodies[i];
            const float z = depth(i);
            if ((z >= 0.0f) != front)
                continue;
            const float n = static_cast<float>(i);
            const float x = std::cos(body.phase + t * body.speed);
            const float grow = Smooth(0.5f + n * 0.09f, 1.2f + n * 0.09f, t);
            const float closeness = 1.0f + z * 0.24f;
            const ImVec2 centre{ hub.x + x * body.orbit * unit * closeness,
                hub.y + (body.lift + z * body.tilt + 0.012f * std::sin(t * 0.8f + n * 2.0f)) * unit };
            const float radius = body.size * unit * closeness * grow * (1.0f + 0.16f * energy);
            if (radius < 1.0f)
                continue;
            const Rgb glow = x < 0.0f ? Rgb::Lerp(kGold, kGreen, std::min(1.0f, -x * 2.5f)) : Rgb::Lerp(kGold, kOrange, std::min(1.0f, x * 2.5f));
            if (g_pictures.sprites != 0)
                DrawCut(draw, g_pictures.sprites, kDot, centre, radius * 6.0f, radius * 6.0f, 0.0f, glow.ToImU32((0.10f + 0.30f * energy) * grow));
            DrawBall(draw, ball, centre, radius,
                { t * (0.31f + n * 0.05f) + n, t * (0.47f - n * 0.03f) + n * 2.0f, n }, glow,
                0.72f + 0.28f * (z * 0.5f + 0.5f), grow,
                [&](std::size_t cell)
                {
                    const float idle = 0.10f + 0.10f * std::sin(t * 2.1f + static_cast<float>(cell) * 1.7f + n);
                    const float level = band((cell * 7u + i * 5u) % 28u);
                    return std::max(idle, std::pow(level, 1.35f) * 1.25f + beat * 0.18f);
                });
        }
    };
    bodies(false);

    if (g_pictures.sprites != 0)
    {
        const std::uintptr_t sheet = g_pictures.sprites;
        const float halo = emblemSize * (1.75f + 0.35f * energy);
        const float glow = (0.30f + 0.55f * energy) * shown;
        DrawCut(draw, sheet, kDot, { emblem.x - rim * 0.45f, emblem.y }, halo, halo, 0.0f, kGreen.ToImU32(glow));
        DrawCut(draw, sheet, kDot, { emblem.x + rim * 0.45f, emblem.y + rim * 0.15f }, halo, halo, 0.0f, kOrange.ToImU32(glow));
        DrawCut(draw, sheet, kEmblem, emblem, emblemSize, emblemSize, sway, IM_COL32(255, 255, 255, static_cast<int>(255.0f * shown)));
        const float flicker = 0.9f + 0.1f * std::sin(t * 31.0f) * std::sin(t * 17.0f);
        const float bolt = std::clamp((0.18f + 0.22f * breath + 0.75f * energy) * flicker, 0.0f, 1.0f) * shown;
        DrawCut(draw, sheet, kBolt, emblem, emblemSize, emblemSize, sway, IM_COL32(255, 255, 255, static_cast<int>(255.0f * bolt)));
    }

    // Sparks leap off the rim on a beat, and once in a while on their own.
    const float spark = std::max(beat > 0.35f ? beat : 0.0f, std::fmod(t, 4.1f) < 0.32f && t > 1.5f ? 0.7f : 0.0f);
    if (spark > 0.0f)
    {
        const auto moment = static_cast<std::uint32_t>(t * 20.0f);
        for (std::uint32_t arc = 0; arc < 4; ++arc)
        {
            const std::uint32_t seed = (moment / 3u) * 97u + arc * 1013u;
            float angle = Hash(seed) * 2.0f * kPi;
            const float turn = (Hash(seed + 1u) - 0.5f) * 0.16f;
            std::array<ImVec2, 10> bolt;
            for (std::size_t i = 0; i < bolt.size(); ++i)
            {
                const auto k = static_cast<std::uint32_t>(i);
                const float r = rim * (1.01f + 0.045f * static_cast<float>(i)) + (Hash(moment * 31u + arc * 57u + k) - 0.5f) * rim * 0.06f;
                const float a = angle + (Hash(moment * 17u + arc * 91u + k) - 0.5f) * 0.10f;
                bolt[i] = { emblem.x + std::cos(a) * r, emblem.y + std::sin(a) * r };
                angle += turn;
            }
            const Rgb colour = bolt.back().x < emblem.x ? kGreen : kOrange;
            const int count = static_cast<int>(bolt.size());
            draw->AddPolyline(bolt.data(), count, colour.ToImU32(0.28f * spark), 0, 7.0f * scale);
            draw->AddPolyline(bolt.data(), count, Rgb::Lerp(colour, kSilver, 0.7f).ToImU32(0.95f * spark), 0, 1.7f * scale);
        }
    }

    bodies(true);

    // Embers
    if (g_pictures.sprites != 0)
    {
        for (const auto& p : fx.particles)
        {
            const float twinkle = 0.35f + 0.65f * std::abs(std::sin(t * 1.3f + p.phase));
            const float dot = p.radius * (2.6f + 1.6f * energy) * scale;
            const ImVec2 at{ p.x * width, p.y * height };
            DrawCut(draw, g_pictures.sprites, kDot, at, dot, dot, 0.0f,
                (at.x < hub.x ? kGreen : kOrange).ToImU32(0.85f * twinkle * shown));
        }
    }
    draw->PopClipRect();
}

bool RenderEmblemWordmark(ImDrawList* draw, ImVec2 centre, float width, float t, float alpha)
{
    if (g_pictures.sprites == 0)
        return false;
    const float height = width * kWordmark.h / kWordmark.w;
    DrawCut(draw, g_pictures.sprites, kWordmark, centre, width, height, 0.0f, IM_COL32(255, 255, 255, static_cast<int>(255.0f * alpha)));
    const float glint = std::fmod(t + 2.6f, 4.4f) / 1.3f * 1.5f - 0.25f;
    const ImVec2 min{ centre.x - width * 0.5f, centre.y - height * 0.5f };
    DrawGrid(draw, g_pictures.sprites, min, { min.x + width, min.y + height }, 64, 4,
        [&](ImVec2 pos, ImVec2& uv, ImU32& colour)
        {
            const float u = (pos.x - min.x) / width;
            const float v = (pos.y - min.y) / height;
            uv = kWordmarkWhite.Uv(u, v);
            const float off = (u + v * 0.07f - glint) / 0.06f;
            colour = kGold.ToImU32(std::exp(-off * off) * 0.85f * alpha);
        });
    return true;
}
}
