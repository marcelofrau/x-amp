#include "PlayerUi.h"
#include "Core/Version.h"
#include "UI/EmblemScene.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace XAmp::UI
{
using namespace Emblem;

namespace
{
enum class CreditKind { Heading, Name, Note, Project, Gap };
struct Credit
{
    CreditKind kind;
    const char* text = "";
    const char* note = "";
};
constexpr Credit kCredits[] = {
    { CreditKind::Heading, "CREATED BY" },
    { CreditKind::Name, "Marcelo Frau" },
    { CreditKind::Gap },
    { CreditKind::Heading, "SPECIAL THANKS" },
    { CreditKind::Name, "MewLew" },
    { CreditKind::Name, "alouisious" },
    { CreditKind::Name, "Revivee" },
    { CreditKind::Name, "CaioYoutube1809" },
    { CreditKind::Name, "DanP142" },
    { CreditKind::Name, "Caorthann" },
    { CreditKind::Note, "and everyone from the" },
    { CreditKind::Name, "emulationrevival community" },
    { CreditKind::Gap },
    { CreditKind::Heading, "INSPIRED BY" },
    { CreditKind::Project, "Winamp", "The one that started it all, by Nullsoft" },
    { CreditKind::Project, "AIMP", "Another great player for the desktop" },
    { CreditKind::Project, "AdTracker II", "The look of the tracker days" },
    { CreditKind::Project, "tui-amp", "X-Amp's sibling for the terminal" },
    { CreditKind::Gap },
    { CreditKind::Heading, "POWERED BY" },
    { CreditKind::Project, "FFmpeg", "Audio and video decoding" },
    { CreditKind::Project, "FFmpegInteropX", "FFmpeg builds for UWP" },
    { CreditKind::Project, "Dear ImGui", "Interface, by Omar Cornut" },
    { CreditKind::Project, "Direct3D 12 and XAudio2", "Picture and sound" },
    { CreditKind::Gap },
    { CreditKind::Heading, "VISUALS AND ART" },
    { CreditKind::Project, "pulsrweb", "Pulsr visualizers, by 1337raspberry" },
    { CreditKind::Project, "three.js", "3D engine of the Pulsr visualizers" },
    { CreditKind::Project, "X-Files", "Visualizers from X-Amp's sibling app" },
    { CreditKind::Project, "Winamp skin artists", "For every .wsz included here" },
    { CreditKind::Project, "Chakra Petch and Lato", "Typefaces, SIL Open Font License" },
    { CreditKind::Gap },
    { CreditKind::Heading, "FREE SOFTWARE" },
    { CreditKind::Project, "GNU GPL-3.0", "github.com/marcelofrau/x-amp" },
    { CreditKind::Note, "Winamp is a trademark of its owner." },
    { CreditKind::Note, "X-Amp is not affiliated with it." },
    { CreditKind::Gap },
    { CreditKind::Gap },
};

void DrawTextLine(ImDrawList* draw, ImFont* font, float size, ImVec2 pos, Rgb colour, float alpha, const char* text)
{
    draw->AddText(font, size, { pos.x + size * 0.05f, pos.y + size * 0.07f }, IM_COL32(0, 0, 0, static_cast<int>(alpha * 190.0f)), text);
    draw->AddText(font, size, pos, colour.ToImU32(alpha), text);
}
}

void PlayerUi::OpenAbout()
{
    m_modal = ModalKind::About;
    m_about.time = 0.0f;
    m_about.scroll = 0.0f;
    m_about.scrollTarget = 0.0f;
    m_about.autoScrollWait = 5.0f;
}

void PlayerUi::HandleAboutInput(const Core::GamepadFrameState& pad, const KeyActions& keys)
{
    using Core::GamepadButton;
    using Core::HasButton;
    using Core::HasRepeat;
    using Core::RepeatAction;

    if (HasButton(pad.pressed, GamepadButton::Menu) || keys.openPrefs)
    {
        m_modal = ModalKind::None;
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::B) || keys.back)
    {
        m_modal = ModalKind::MainMenu;
        return;
    }
    if (HasButton(pad.pressed, GamepadButton::A) || keys.accept || keys.playPause)
        m_engine.TogglePlayPause();

    float move = -ImGui::GetIO().MouseWheel;
    if (HasRepeat(pad.repeatTriggers, RepeatAction::Down) || keys.down) move += 1.0f;
    if (HasRepeat(pad.repeatTriggers, RepeatAction::Up) || keys.up) move -= 1.0f;
    if (move != 0.0f)
    {
        m_about.scrollTarget += move * 2.0f;
        m_about.autoScrollWait = 4.0f;
    }
}

void PlayerUi::RenderAbout(float dt, float width, float height, float scale)
{
    m_about.time += dt;
    const float t = m_about.time;

    ImGui::SetNextWindowPos({ 0.0f, 0.0f }, ImGuiCond_Always);
    ImGui::SetNextWindowSize({ width, height }, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const bool open = ImGui::Begin("##About", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    if (!open)
    {
        ImGui::End();
        return;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect({ 0.0f, 0.0f }, { width, height });
    constexpr EmblemLayout kLayout{ 0.33f, 0.60f, 1.0f, 1.4f };
    const float unit = std::min(height, width * 9.0f / 16.0f);
    const ImVec2 hub{ width * kLayout.hubX, height * kLayout.horizon };
    const float shown = Smooth(0.0f, 0.7f, t);
    RenderEmblemScene(draw, { width, height }, kLayout, m_engine.Analyzer(), m_fx, t, scale);

    ImGuiIO& io = ImGui::GetIO();
    ImFont* regular = ImGui::GetFont();
    ImFont* bold = io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : regular;
    const float body = ImGui::GetFontSize();

    // Wordmark with a glint running across it
    const float wordsIn = Smooth(0.6f, 1.3f, t);
    const float wordsW = unit * 0.60f;
    const ImVec2 words{ hub.x, height * 0.735f + (1.0f - wordsIn) * unit * 0.03f };
    if (!RenderEmblemWordmark(draw, words, wordsW, t, wordsIn))
    {
        const ImVec2 size = bold->CalcTextSizeA(body * 3.0f, FLT_MAX, 0.0f, Core::kAppName);
        DrawTextLine(draw, bold, body * 3.0f, { words.x - size.x * 0.5f, words.y - size.y * 0.5f }, kSilver, wordsIn, Core::kAppName);
    }

    const std::string version = std::string("VERSION ") + Core::kAppVersionString;
    const ImVec2 versionSize = bold->CalcTextSizeA(body, FLT_MAX, 0.0f, version.c_str());
    const ImVec2 versionAt{ hub.x - versionSize.x * 0.5f, height * 0.835f };
    const ImVec2 pad{ 18.0f * scale, 6.0f * scale };
    const ImVec2 pillMin{ versionAt.x - pad.x, versionAt.y - pad.y };
    const ImVec2 pillMax{ versionAt.x + versionSize.x + pad.x, versionAt.y + versionSize.y + pad.y };
    const float round = (pillMax.y - pillMin.y) * 0.5f;
    draw->AddRectFilled(pillMin, pillMax, IM_COL32(8, 12, 14, static_cast<int>(190.0f * wordsIn)), round);
    draw->AddRect(pillMin, pillMax, Rgb::Lerp(kGreen, kOrange, 0.5f + 0.5f * std::sin(t * 0.8f)).ToImU32(0.75f * wordsIn), round, 0, 1.5f * scale);
    DrawTextLine(draw, bold, body, versionAt, kSilver, wordsIn, version.c_str());
    constexpr const char* kAuthor = "by Marcelo Frau";
    const float authorW = bold->CalcTextSizeA(body, FLT_MAX, 0.0f, kAuthor).x;
    DrawTextLine(draw, bold, body, { hub.x - authorW * 0.5f, pillMax.y + 12.0f * scale }, kGold, wordsIn, kAuthor);

    // Credits roll on the right
    const float panelX = width * 0.645f;
    const float panelW = width * 0.965f - panelX;
    const float viewTop = height * 0.07f;
    const float viewBottom = height * 0.915f;
    const ImU32 clear = IM_COL32(4, 7, 9, 0);
    const ImU32 dark = IM_COL32(4, 7, 9, static_cast<int>(205.0f * shown));
    draw->AddRectFilledMultiColor({ width * 0.54f, 0.0f }, { panelX, height }, clear, dark, dark, clear);
    draw->AddRectFilled({ panelX, 0.0f }, { width, height }, dark);

    const auto lineHeight = [&](const Credit& credit)
    {
        switch (credit.kind)
        {
        case CreditKind::Heading: return body * 2.15f;
        case CreditKind::Name: return body * 1.62f;
        case CreditKind::Note: return body * 1.35f;
        case CreditKind::Project: return body * 2.65f;
        case CreditKind::Gap: break;
        }
        return body * 1.9f;
    };
    float total = 0.0f;
    for (const Credit& credit : kCredits)
        total += lineHeight(credit);

    // Scroll is counted in text heights, so a change of resolution keeps the place.
    m_about.autoScrollWait = std::max(0.0f, m_about.autoScrollWait - dt);
    if (m_about.autoScrollWait <= 0.0f)
        m_about.scrollTarget += dt * 1.45f;
    m_about.scroll += (m_about.scrollTarget - m_about.scroll) * std::min(1.0f, dt * 9.0f);

    const float creditsIn = Smooth(0.8f, 1.6f, t);
    float offset = std::fmod(m_about.scroll * body, total);
    if (offset < 0.0f)
        offset += total;
    draw->PushClipRect({ panelX - 20.0f * scale, viewTop }, { width, viewBottom }, true);
    for (float start = viewTop + body * 0.8f - offset - total; start < viewBottom; start += total)
    {
        float y = start;
        float n = 0.0f;
        for (const Credit& credit : kCredits)
        {
            const float tall = lineHeight(credit);
            const float top = y;
            y += tall;
            n += 1.0f;
            if (credit.kind == CreditKind::Gap || top + tall < viewTop || top > viewBottom)
                continue;
            const float fade = Smooth(viewTop, viewTop + body * 1.6f, top + tall * 0.5f) *
                (1.0f - Smooth(viewBottom - body * 3.0f, viewBottom - body * 0.5f, top + tall * 0.5f)) * creditsIn;
            const auto line = [&](ImFont* font, float size, float lineY, Rgb colour, float alpha, const char* text)
            {
                const float wide = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
                DrawTextLine(draw, font, wide > panelW ? size * panelW / wide : size, { panelX, lineY }, colour, alpha * fade, text);
            };
            const float shimmer = 0.5f + 0.5f * std::sin(t * 1.1f - n * 0.7f);
            switch (credit.kind)
            {
            case CreditKind::Heading:
            {
                line(bold, body * 0.98f, top, kOrange, 1.0f, credit.text);
                const float ruleY = top + body * 1.25f;
                draw->AddRectFilledMultiColor({ panelX, ruleY }, { panelX + panelW, ruleY + 2.0f * scale },
                    kGreen.ToImU32(0.9f * fade), kOrange.ToImU32(0.0f), kOrange.ToImU32(0.0f), kGreen.ToImU32(0.9f * fade));
                break;
            }
            case CreditKind::Name:
                line(bold, body * 1.3f, top, Rgb::Lerp(kSilver, Rgb::Lerp(kGreen, kGold, shimmer), 0.55f * shimmer), 1.0f, credit.text);
                break;
            case CreditKind::Note:
                line(regular, body * 0.92f, top, kDim, 1.0f, credit.text);
                break;
            case CreditKind::Project:
                line(bold, body * 1.12f, top, kSilver, 1.0f, credit.text);
                line(regular, body * 0.88f, top + body * 1.2f, kDim, 1.0f, credit.note);
                break;
            case CreditKind::Gap:
                break;
            }
        }
    }
    draw->PopClipRect();

    draw->PopClipRect();
    ImGui::End();
}
}
