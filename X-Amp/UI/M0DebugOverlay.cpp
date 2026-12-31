#include "M0DebugOverlay.h"
#include "Core/Version.h"
#include "Platform/Logger.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>

namespace XAmp::UI
{
namespace
{
constexpr std::array<PlaceholderPalette, 3> kPalettes = {{
    {
        "Gunmetal Lime",
        { 0.063f, 0.094f, 0.125f, 1.0f }, // #101820
        { 0.090f, 0.129f, 0.173f, 0.96f },
        { 0.773f, 1.000f, 0.325f, 1.0f }, // #C5FF53
        { 0.961f, 0.980f, 1.000f, 1.0f },
        { 0.596f, 0.678f, 0.753f, 1.0f },
        { 0.200f, 0.282f, 0.361f, 1.0f },
    },
    {
        "Winamp Classic",
        { 0.098f, 0.114f, 0.141f, 1.0f },
        { 0.133f, 0.157f, 0.196f, 0.96f },
        { 0.141f, 0.945f, 0.420f, 1.0f },
        { 0.933f, 0.961f, 0.984f, 1.0f },
        { 0.580f, 0.647f, 0.718f, 1.0f },
        { 0.255f, 0.306f, 0.388f, 1.0f },
    },
    {
        "Amber CRT",
        { 0.086f, 0.063f, 0.035f, 1.0f },
        { 0.129f, 0.094f, 0.055f, 0.96f },
        { 1.000f, 0.690f, 0.000f, 1.0f },
        { 1.000f, 0.937f, 0.808f, 1.0f },
        { 0.761f, 0.616f, 0.388f, 1.0f },
        { 0.412f, 0.294f, 0.129f, 1.0f },
    },
}};

struct ButtonDescriptor
{
    Core::GamepadButton button;
    const char* label;
};

constexpr std::array<ButtonDescriptor, 16> kButtons = {{
    { Core::GamepadButton::A,               "A" },
    { Core::GamepadButton::B,               "B" },
    { Core::GamepadButton::X,               "X" },
    { Core::GamepadButton::Y,               "Y" },
    { Core::GamepadButton::LeftShoulder,    "LB" },
    { Core::GamepadButton::RightShoulder,   "RB" },
    { Core::GamepadButton::LeftTrigger,     "LT" },
    { Core::GamepadButton::RightTrigger,    "RT" },
    { Core::GamepadButton::View,            "View" },
    { Core::GamepadButton::Menu,            "Menu" },
    { Core::GamepadButton::LeftThumbstick,  "L3" },
    { Core::GamepadButton::RightThumbstick, "R3" },
    { Core::GamepadButton::DPadUp,          "D-Up" },
    { Core::GamepadButton::DPadDown,        "D-Down" },
    { Core::GamepadButton::DPadLeft,        "D-Left" },
    { Core::GamepadButton::DPadRight,       "D-Right" },
}};

ImVec4 ToImVec4(const std::array<float, 4>& color) noexcept
{
    return { color[0], color[1], color[2], color[3] };
}

ImU32 ToImU32(const std::array<float, 4>& color, float alphaOverride = -1.0f) noexcept
{
    const float a = alphaOverride >= 0.0f ? alphaOverride : color[3];
    return ImGui::ColorConvertFloat4ToU32({ color[0], color[1], color[2], a });
}

void DrawStickWidget(
    const char* label,
    float rawX,
    float rawY,
    float filteredX,
    float filteredY,
    float deadzone,
    float radius,
    const PlaceholderPalette& palette)
{
    ImGui::BeginGroup();
    ImGui::TextColored(ToImVec4(palette.mutedText), "%s", label);

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float size = radius * 2.0f;
    ImGui::Dummy({ size, size });

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 center{ origin.x + radius, origin.y + radius };

    draw->AddCircleFilled(center, radius, ToImU32(palette.clearColor, 1.0f), 32);
    draw->AddCircle(center, radius, ToImU32(palette.border, 1.0f), 32, 1.5f);
    draw->AddCircle(center, radius * deadzone, ToImU32(palette.mutedText, 0.5f), 24, 1.0f);
    draw->AddLine({ center.x - radius, center.y }, { center.x + radius, center.y }, ToImU32(palette.border, 0.5f));
    draw->AddLine({ center.x, center.y - radius }, { center.x, center.y + radius }, ToImU32(palette.border, 0.5f));

    // Raw stick position (muted dot)
    const ImVec2 rawPos{ center.x + rawX * (radius - 4.0f), center.y - rawY * (radius - 4.0f) };
    draw->AddCircleFilled(rawPos, 3.5f, ToImU32(palette.mutedText, 0.85f));

    // Filtered stick position (accent line + dot)
    const ImVec2 filtPos{ center.x + filteredX * (radius - 4.0f), center.y - filteredY * (radius - 4.0f) };
    if (filteredX != 0.0f || filteredY != 0.0f)
    {
        draw->AddLine(center, filtPos, ToImU32(palette.accent, 0.8f), 2.0f);
        draw->AddCircleFilled(filtPos, 5.5f, ToImU32(palette.accent, 1.0f));
    }

    char readout[64]{};
    std::snprintf(readout, sizeof(readout), "raw %+.2f,%+.2f", rawX, rawY);
    ImGui::TextUnformatted(readout);
    std::snprintf(readout, sizeof(readout), "flt %+.2f,%+.2f", filteredX, filteredY);
    ImGui::TextColored(ToImVec4(palette.mutedText), "%s", readout);
    ImGui::EndGroup();
}
}

M0DebugOverlay::M0DebugOverlay()
{
    m_cachedLogs = Platform::Logger::RecentLines(8);
}

const PlaceholderPalette& M0DebugOverlay::ActivePalette() const noexcept
{
    return kPalettes[m_paletteIndex % kPalettes.size()];
}

void M0DebugOverlay::CyclePalette()
{
    m_paletteIndex = (m_paletteIndex + 1) % kPalettes.size();
    Platform::Logger::Info("ui", std::string("switched placeholder palette to ") + ActivePalette().name);
}

void M0DebugOverlay::ResetCounters()
{
    m_pressCounts.fill(0);
    m_repeatCount = 0;
    Platform::Logger::Info("ui", "reset M0 input counters");
}

void M0DebugOverlay::ApplyImGuiStyle(float uiScale) const
{
    const PlaceholderPalette& p = ActivePalette();
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    ImGui::StyleColorsDark(&style);

    style.WindowRounding = 6.0f * uiScale;
    style.FrameRounding = 4.0f * uiScale;
    style.ChildRounding = 6.0f * uiScale;
    style.WindowBorderSize = 1.5f;
    style.FrameBorderSize = 1.0f;
    style.WindowPadding = { 16.0f * uiScale, 14.0f * uiScale };
    style.ItemSpacing = { 10.0f * uiScale, 8.0f * uiScale };
    style.FramePadding = { 10.0f * uiScale, 6.0f * uiScale };

    style.Colors[ImGuiCol_WindowBg] = ToImVec4(p.panelBg);
    style.Colors[ImGuiCol_ChildBg] = ToImVec4(p.clearColor);
    style.Colors[ImGuiCol_Border] = ToImVec4(p.border);
    style.Colors[ImGuiCol_Text] = ToImVec4(p.text);
    style.Colors[ImGuiCol_TextDisabled] = ToImVec4(p.mutedText);
    style.Colors[ImGuiCol_Button] = { p.border[0], p.border[1], p.border[2], 0.85f };
    style.Colors[ImGuiCol_ButtonHovered] = { p.accent[0], p.accent[1], p.accent[2], 0.35f };
    style.Colors[ImGuiCol_ButtonActive] = { p.accent[0], p.accent[1], p.accent[2], 0.65f };
    style.Colors[ImGuiCol_PlotHistogram] = ToImVec4(p.accent);
    style.Colors[ImGuiCol_FrameBg] = ToImVec4(p.clearColor);
    style.Colors[ImGuiCol_NavHighlight] = ToImVec4(p.accent);
}

void M0DebugOverlay::Render(
    const M0OverlayContext& ctx,
    const Core::GamepadFrameState& pad,
    float deltaSeconds)
{
    for (std::size_t i = 0; i < kButtonCount; ++i)
    {
        if (Core::HasButton(pad.pressed, kButtons[i].button))
            ++m_pressCounts[i];
    }
    if (pad.repeatTriggers != 0)
        ++m_repeatCount;

    m_logRefreshTimer += deltaSeconds;
    if (m_logRefreshTimer >= 0.25f)
    {
        m_logRefreshTimer = 0.0f;
        m_cachedLogs = Platform::Logger::RecentLines(8);
    }

    const PlaceholderPalette& palette = ActivePalette();
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float s = std::max(0.5f, ctx.uiScale);

    // 5% TV overscan safe-area inset guide
    const float safeX = w * 0.045f;
    const float safeY = h * 0.045f;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    bg->AddRect(
        { safeX, safeY },
        { w - safeX, h - safeY },
        ToImU32(palette.border, 0.55f),
        8.0f * s,
        0,
        1.5f);

    const ImGuiWindowFlags rootFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::SetNextWindowPos({ safeX + 12.0f * s, safeY + 12.0f * s }, ImGuiCond_Always);
    ImGui::SetNextWindowSize(
        { std::max(320.0f, w - (safeX + 12.0f * s) * 2.0f),
          std::max(240.0f, h - (safeY + 12.0f * s) * 2.0f) },
        ImGuiCond_Always);

    if (ImGui::Begin("##XAmpM0Root", nullptr, rootFlags))
    {
        // Header strip
        ImGui::TextColored(ToImVec4(palette.accent), "%s  v%s", Core::kAppName, Core::kAppVersionString);
        ImGui::SameLine(0.0f, 18.0f * s);
#if defined(_DEBUG)
        constexpr const char* kBuildConfig = "DEBUG";
#else
        constexpr const char* kBuildConfig = "RELEASE";
#endif
        ImGui::TextColored(
            ToImVec4(palette.mutedText),
            "M0 Native UWP Boot  |  %s  |  %s  |  Palette: %s",
            kBuildConfig,
            ctx.deviceFamily.c_str(),
            palette.name);

        char perfBuf[160]{};
        std::snprintf(
            perfBuf,
            sizeof(perfBuf),
            "D3D12 FL %s (%s)  |  %ux%u  DPI %.0f  Scale %.2f  |  %.1f FPS (%.2f ms)  |  Focus: %s",
            ctx.featureLevel.c_str(),
            ctx.adapterName.c_str(),
            ctx.width,
            ctx.height,
            ctx.dpi,
            ctx.uiScale,
            ctx.fps,
            ctx.frameMs,
            ctx.windowFocused ? "Active" : "Inactive");
        ImGui::TextUnformatted(perfBuf);
        ImGui::Separator();

        // Two-column layout: Left = Gamepad live diagnostics, Right = Lifecycle + Log tail
        const float availW = ImGui::GetContentRegionAvail().x;
        const float toastReserve = ctx.hotplugToast.empty() ? (34.0f * s) : (74.0f * s);
        const float bodyH = std::max(160.0f, ImGui::GetContentRegionAvail().y - toastReserve);
        const float leftW = availW * 0.60f;

        if (ImGui::BeginChild("##GamepadPanel", { leftW, bodyH }, true))
        {
            ImGui::TextColored(ToImVec4(palette.accent), "CONTROLLER DIAGNOSTICS (WGI)");
            ImGui::SameLine(0.0f, 16.0f * s);
            if (pad.connected)
            {
                ImGui::TextColored(
                    ToImVec4(palette.accent),
                    "CONNECTED  (Pad #%u of %u)",
                    pad.activeIndex + 1,
                    pad.connectedCount);
            }
            else
            {
                ImGui::TextColored(
                    { 1.0f, 0.45f, 0.35f, 1.0f },
                    "DISCONNECTED — Press any button on a connected controller");
            }
            ImGui::Separator();

            // 4x4 grid of all 16 digital buttons/triggers
            const float chipW = std::max(84.0f * s, (ImGui::GetContentRegionAvail().x - 30.0f * s) / 4.0f);
            const float chipH = 34.0f * s;
            for (std::size_t i = 0; i < kButtonCount; ++i)
            {
                if (i % 4 != 0)
                    ImGui::SameLine();

                const bool isHeld = pad.connected && Core::HasButton(pad.held, kButtons[i].button);
                char chipText[48]{};
                std::snprintf(chipText, sizeof(chipText), "%s [%u]", kButtons[i].label, m_pressCounts[i]);

                const ImVec2 pos = ImGui::GetCursorScreenPos();
                ImGui::Dummy({ chipW, chipH });
                ImDrawList* draw = ImGui::GetWindowDrawList();

                const ImU32 fill = isHeld
                    ? ToImU32(palette.accent, 0.92f)
                    : ToImU32(palette.panelBg, 1.0f);
                const ImU32 border = isHeld
                    ? ToImU32(palette.text, 1.0f)
                    : ToImU32(palette.border, 1.0f);
                const ImU32 textCol = isHeld
                    ? ToImU32(palette.clearColor, 1.0f)
                    : ToImU32(palette.text, 1.0f);

                draw->AddRectFilled(pos, { pos.x + chipW, pos.y + chipH }, fill, 4.0f * s);
                draw->AddRect(pos, { pos.x + chipW, pos.y + chipH }, border, 4.0f * s, 0, isHeld ? 2.0f : 1.0f);

                const ImVec2 textSize = ImGui::CalcTextSize(chipText);
                draw->AddText(
                    { pos.x + (chipW - textSize.x) * 0.5f, pos.y + (chipH - textSize.y) * 0.5f },
                    textCol,
                    chipText);
            }

            ImGui::Spacing();

            // Triggers bars
            const float barW = std::max(120.0f * s, (ImGui::GetContentRegionAvail().x - 24.0f * s) * 0.5f);
            char trigBuf[48]{};
            std::snprintf(trigBuf, sizeof(trigBuf), "LT %.2f", pad.leftTrigger);
            ImGui::ProgressBar(pad.leftTrigger, { barW, 20.0f * s }, trigBuf);
            ImGui::SameLine();
            std::snprintf(trigBuf, sizeof(trigBuf), "RT %.2f", pad.rightTrigger);
            ImGui::ProgressBar(pad.rightTrigger, { barW, 20.0f * s }, trigBuf);

            ImGui::Spacing();

            // Analog sticks + repeat info
            const float stickRadius = std::clamp(44.0f * s, 28.0f, 64.0f);
            DrawStickWidget(
                "Left Stick (DZ 0.35)",
                pad.leftStickX, pad.leftStickY,
                pad.leftStickFilteredX, pad.leftStickFilteredY,
                0.35f, stickRadius, palette);
            ImGui::SameLine(0.0f, 24.0f * s);
            DrawStickWidget(
                "Right Stick (DZ 0.15)",
                pad.rightStickX, pad.rightStickY,
                pad.rightStickFilteredX, pad.rightStickFilteredY,
                0.15f, stickRadius, palette);
            ImGui::SameLine(0.0f, 24.0f * s);

            ImGui::BeginGroup();
            ImGui::TextColored(ToImVec4(palette.mutedText), "Navigation Repeat");
            ImGui::Text("Ticks: %u", m_repeatCount);
            ImGui::Text("Hotplug events: %u", ctx.hotplugCount);
            ImGui::Text("Suspend/Resume: %u / %u", ctx.suspendCount, ctx.resumeCount);
            ImGui::Spacing();
            if (ImGui::Button("Cycle Palette [R3 / T]"))
                CyclePalette();
            if (ImGui::Button("Reset Counters [Y / R]"))
                ResetCounters();
            ImGui::EndGroup();
        }
        ImGui::EndChild();

        ImGui::SameLine();

        if (ImGui::BeginChild("##DiagnosticsPanel", { 0.0f, bodyH }, true))
        {
            ImGui::TextColored(ToImVec4(palette.accent), "DESKTOP FALLBACK & LIFECYCLE");
            ImGui::Separator();

            ImGui::TextColored(ToImVec4(palette.mutedText), "Keyboard:");
            ImGui::SameLine();
            ImGui::TextWrapped("%s", ctx.keyboardSummary.empty() ? "(none held)" : ctx.keyboardSummary.c_str());

            if (ctx.pointerActive)
            {
                ImGui::Text("Pointer: %.0f, %.0f (%s)", ctx.pointerX, ctx.pointerY, ctx.pointerDown ? "Down" : "Hover");
            }
            else
            {
                ImGui::TextColored(ToImVec4(palette.mutedText), "Pointer: inactive");
            }

            ImGui::Spacing();
            ImGui::TextColored(ToImVec4(palette.mutedText), "LocalState log:");
            ImGui::TextWrapped("%s", ctx.logPath.empty() ? "(unavailable)" : ctx.logPath.c_str());

            ImGui::Spacing();
            ImGui::TextColored(ToImVec4(palette.accent), "RECENT LOGS");
            ImGui::Separator();
            for (const std::string& line : m_cachedLogs)
                ImGui::TextWrapped("%s", line.c_str());
        }
        ImGui::EndChild();

        // Optional toast banner
        if (!ctx.hotplugToast.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(ToImVec4(palette.accent), "[EVENT] %s", ctx.hotplugToast.c_str());
        }

        // Bottom hints strip
        ImGui::Separator();
        ImGui::TextColored(
            ToImVec4(palette.mutedText),
            "Hints: Press every Xbox button (A/B/X/Y/LB/RB/LT/RT/View/Menu/L3/R3/D-pad/Sticks) to verify delivery  |  [R3 / T] Cycle Palette  |  [Y / R] Reset Counters");
    }
    ImGui::End();
}
}
