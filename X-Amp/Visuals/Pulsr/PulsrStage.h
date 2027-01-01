#pragma once

#include "PulsrScript.h"
#include "Visuals/Visual.h"

namespace XAmp::Visuals::Pulsr
{
// Where the files scripts/port-pulsr-visualizers.ps1 made are, if not beside the program.
void SetAssets(std::wstring folder);
[[nodiscard]] std::wstring AssetPath(const std::string& name);
// Where lines from the scripts go; nowhere, to begin with.
void SetLog(void (*say)(const std::string&));
void Say(const std::string& line);
// Has every picture wait for its script, so that a run can be repeated. For tools, not for the player.
void SetInStep(bool inStep);

// A look of pulsrweb's, drawn by its own code: what that asks of WebGPU is done in Direct3D 11.
class Stage final : public Visual
{
public:
    explicit Stage(std::string look);
    ~Stage() override;
    void Push(const float* left, const float* right, std::size_t count) override;
    void Render(const VisualFrame& frame) override;

private:
    struct Card;
    std::string m_look;
    std::unique_ptr<Script> m_script;
    std::unique_ptr<Card> m_card;
};
}
