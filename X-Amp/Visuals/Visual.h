#pragma once

#include "Canvas.h"

#include <string_view>

struct ID3D11RenderTargetView;

namespace XAmp::Visuals
{
// The picture a visual is asked to fill, opaque all over, in BGRA.
struct VisualFrame
{
    ID3D11RenderTargetView* view = nullptr;
    CanvasRenderTarget target;
    int width = 0;
    int height = 0;
    float deltaSeconds = 0.0f;
};

// One visualizer that draws on the GPU by itself: sound in, pictures out.
class Visual
{
public:
    virtual ~Visual() = default;
    virtual void Push(const float* left, const float* right, std::size_t count) = 0;
    virtual void Render(const VisualFrame& frame) = 0;
};

// The visual behind a visualizer's id in the player, or null if it has none.
[[nodiscard]] std::unique_ptr<Visual> MakeVisual(std::string_view id);
}
