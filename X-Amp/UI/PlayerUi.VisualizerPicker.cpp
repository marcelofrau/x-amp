#include "UI/PlayerUi.h"
#include "UI/GamepadGlyphs.h"
#include "UI/Visualizers.h"
#include "UI/WinampWidgets.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace XAmp::UI
{
namespace
{
std::vector<const VisualizerMeta*> FilterVisualizers(
    VisualizerCategory category,
    std::uint64_t favoritesMask)
{
    std::vector<const VisualizerMeta*> list;
    const auto all = AllVisualizers();
    list.reserve(all.size());
    for (const auto& meta : all)
    {
        if (category == VisualizerCategory::All)
        {
            list.push_back(&meta);
        }
        else if (category == VisualizerCategory::Favorites)
        {
            if (IsVisualizerFavorite(favoritesMask, meta.mode))
                list.push_back(&meta);
        }
        else if (meta.category == category)
        {
            list.push_back(&meta);
        }
    }
    return list;
}

ImU32 SourceBadgeColor(const char* source) noexcept
{
    if (source[0] == 'P') // Pulsr
        return IM_COL32(255, 82, 196, 230);
    if (source[0] == 'X' && source[1] == '-')
    {
        if (source[2] == 'F') // X-Files
            return IM_COL32(64, 214, 255, 230);
        return IM_COL32(110, 245, 130, 230); // X-Amp
    }
    return IM_COL32(190, 200, 215, 220);
}
}

void PlayerUi::OpenVisualizerPicker()
{
    m_visPickerInitialMode = static_cast<std::uint8_t>(m_settings.visMode % Core::kVisualizerCount);
    m_visPickerInitialPreferVideo = m_preferVideoView;
    m_preferVideoView = false;
    m_visPickerCategory = 0; // All
    m_visPickerCursor = static_cast<int>(m_visPickerInitialMode);
    m_visPickerScrollNeeded = true;
    m_modal = ModalKind::VisualizerPicker;
}

void PlayerUi::CycleVisAutoCycleInterval()
{
    constexpr std::array<std::uint32_t, 5> kIntervals = { 0u, 15u, 30u, 60u, 120u };
    std::size_t idx = 0;
    for (std::size_t i = 0; i < kIntervals.size(); ++i)
    {
        if (m_settings.visAutoCycleSec == kIntervals[i])
        {
            idx = (i + 1) % kIntervals.size();
            break;
        }
    }
    m_settings.visAutoCycleSec = kIntervals[idx];
    m_visAutoCycleTimer = 0.0f;
    m_configDirty = true;
    if (m_settings.visAutoCycleSec == 0)
        ShowToast("Visualizer Auto-Cycle: OFF", false, 2.2f);
    else
        ShowToast("Visualizer Auto-Cycle: Every " + std::to_string(m_settings.visAutoCycleSec) + "s", false, 2.2f);
}

void PlayerUi::PickRandomVisualizer(int categoryIdx)
{
    const auto cat = (categoryIdx >= 0 && categoryIdx < static_cast<int>(kVisualizerCategoryCount))
        ? static_cast<VisualizerCategory>(categoryIdx)
        : VisualizerCategory::All;
    auto list = FilterVisualizers(cat, m_settings.visFavoritesMask);
    if (list.empty())
        list = FilterVisualizers(VisualizerCategory::All, m_settings.visFavoritesMask);
    if (list.empty())
        return;

    m_visRng = m_visRng * 1664525u + 1013904223u;
    std::size_t pick = static_cast<std::size_t>((m_visRng >> 8) % list.size());
    if (list.size() > 1 && static_cast<std::uint8_t>(list[pick]->mode) == m_settings.visMode)
        pick = (pick + 1) % list.size();

    m_preferVideoView = false;
    m_settings.visMode = static_cast<std::uint8_t>(list[pick]->mode);
    m_configDirty = true;
    m_stageFlash = 0.9f;
    m_visAutoCycleTimer = 0.0f;
    TriggerVisualizerOsd(list[pick]->name);

    if (m_modal == ModalKind::VisualizerPicker)
    {
        m_visPickerCursor = static_cast<int>(pick);
        m_visPickerScrollNeeded = true;
    }
}

void PlayerUi::HandleVisualizerPickerInput(const Core::GamepadFrameState& pad, const KeyActions& keys)
{
    using Core::GamepadButton;
    using Core::HasButton;
    using Core::HasRepeat;
    using Core::RepeatAction;

    const bool up = HasRepeat(pad.repeatTriggers, RepeatAction::Up) || keys.up;
    const bool down = HasRepeat(pad.repeatTriggers, RepeatAction::Down) || keys.down;
    const bool prevCat = HasButton(pad.pressed, GamepadButton::LeftShoulder) || HasRepeat(pad.repeatTriggers, RepeatAction::Left) || keys.left;
    const bool nextCat = HasButton(pad.pressed, GamepadButton::RightShoulder) || HasRepeat(pad.repeatTriggers, RepeatAction::Right) || keys.right;
    const bool pressA = HasButton(pad.pressed, GamepadButton::A) || keys.accept;
    const bool pressB = HasButton(pad.pressed, GamepadButton::B) || keys.back;
    const bool pressX = HasButton(pad.pressed, GamepadButton::X);
    const bool pressY = HasButton(pad.pressed, GamepadButton::Y);
    const bool pressView = HasButton(pad.pressed, GamepadButton::View);
    const bool pressMenu = HasButton(pad.pressed, GamepadButton::Menu);

    if (pressB || pressMenu)
    {
        // Cancel: revert to initial visualizer before opening picker
        m_settings.visMode = m_visPickerInitialMode;
        m_preferVideoView = m_visPickerInitialPreferVideo;
        m_modal = ModalKind::None;
        return;
    }

    if (pressView)
    {
        CycleVisAutoCycleInterval();
        return;
    }

    if (prevCat || nextCat)
    {
        const int nCat = static_cast<int>(kVisualizerCategoryCount);
        m_visPickerCategory = (m_visPickerCategory + nCat + (nextCat ? 1 : -1)) % nCat;
        auto list = FilterVisualizers(static_cast<VisualizerCategory>(m_visPickerCategory), m_settings.visFavoritesMask);
        m_visPickerCursor = 0;
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            if (static_cast<std::uint8_t>(list[i]->mode) == m_settings.visMode)
            {
                m_visPickerCursor = static_cast<int>(i);
                break;
            }
        }
        m_visPickerScrollNeeded = true;
        if (!list.empty())
        {
            m_settings.visMode = static_cast<std::uint8_t>(list[static_cast<std::size_t>(m_visPickerCursor)]->mode);
            m_stageFlash = 0.65f;
        }
        return;
    }

    auto list = FilterVisualizers(static_cast<VisualizerCategory>(m_visPickerCategory), m_settings.visFavoritesMask);
    const int count = static_cast<int>(list.size());

    if (pressY)
    {
        PickRandomVisualizer(m_visPickerCategory);
        return;
    }

    if (count == 0)
        return;

    m_visPickerCursor = std::clamp(m_visPickerCursor, 0, count - 1);

    if (up || down)
    {
        m_visPickerCursor = (m_visPickerCursor + count + (down ? 1 : -1)) % count;
        m_visPickerScrollNeeded = true;
        // Live preview immediately on stage!
        m_preferVideoView = false;
        m_settings.visMode = static_cast<std::uint8_t>(list[static_cast<std::size_t>(m_visPickerCursor)]->mode);
        m_stageFlash = 0.55f;
        return;
    }

    if (pressX)
    {
        const auto targetMode = list[static_cast<std::size_t>(m_visPickerCursor)]->mode;
        m_settings.visFavoritesMask = ToggleVisualizerFavorite(m_settings.visFavoritesMask, targetMode);
        m_configDirty = true;
        const bool nowFav = IsVisualizerFavorite(m_settings.visFavoritesMask, targetMode);
        ShowToast(std::string(nowFav ? "Favorited: " : "Unfavorited: ") + VisualizerModeName(targetMode), false, 1.8f);
        return;
    }

    if (pressA)
    {
        const auto chosen = list[static_cast<std::size_t>(m_visPickerCursor)];
        m_preferVideoView = false;
        m_settings.visMode = static_cast<std::uint8_t>(chosen->mode);
        m_configDirty = true;
        m_visAutoCycleTimer = 0.0f;
        SaveConfig(false);
        m_modal = ModalKind::None;
        TriggerVisualizerOsd(chosen->name);
    }
}

void PlayerUi::RenderVisualizerPicker(std::uint32_t width, std::uint32_t height, float scale)
{
    const Theme& theme = ActiveTheme();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float footerH = 50.0f * scale;

    // Sleek left-docked translucent drawer (~30% width) so the LIVE visualizer stage stays ~70% visible!
    const float drawerW = std::clamp(560.0f * scale, 400.0f, w * 0.44f);
    const float drawerH = h - footerH - 28.0f * scale;
    const ImVec2 pos{ 16.0f * scale, 14.0f * scale };
    const ImVec2 size{ drawerW, drawerH };

    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 0.0f, 0.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##VisualizerPicker", nullptr, flags))
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pMax{ pos.x + size.x, pos.y + size.y };

        // Semi-transparent glass panel so the visualizer pulses subtly behind the chrome
        dl->AddRectFilled(pos, pMax, theme.chassisBg.ToImU32(0.88f), 10.0f * scale);
        dl->AddRect(pos, pMax, theme.lcdAccent.ToImU32(0.55f), 10.0f * scale, 0, 1.8f * scale);

        const float padX = 18.0f * scale;
        float y = pos.y + 14.0f * scale;

        ImGuiIO& io = ImGui::GetIO();
        ImFont* boldFont = (io.Fonts && io.Fonts->Fonts.Size > 1 && io.Fonts->Fonts[1]) ? io.Fonts->Fonts[1] : ImGui::GetFont();
        const float headSize = std::max(19.0f, ImGui::GetFontSize() * 1.22f);

        auto list = FilterVisualizers(static_cast<VisualizerCategory>(m_visPickerCategory), m_settings.visFavoritesMask);
        const int count = static_cast<int>(list.size());
        if (count > 0)
            m_visPickerCursor = std::clamp(m_visPickerCursor, 0, count - 1);
        else
            m_visPickerCursor = 0;

        char hdrBuf[64]{};
        std::snprintf(hdrBuf, sizeof(hdrBuf), "VISUALIZERS (%d)", count);
        dl->AddText(boldFont, headSize, { pos.x + padX, y }, theme.lcdFg.ToImU32(1.0f), hdrBuf);

        // Auto-cycle status pill (top-right of drawer, clickable)
        char autoBuf[32]{};
        if (m_settings.visAutoCycleSec == 0)
            std::snprintf(autoBuf, sizeof(autoBuf), "AUTO: OFF");
        else
            std::snprintf(autoBuf, sizeof(autoBuf), "AUTO: %us", m_settings.visAutoCycleSec);
        const ImVec2 autoSz = ImGui::CalcTextSize(autoBuf);
        const float pillW = autoSz.x + 18.0f * scale;
        const float pillH = 24.0f * scale;
        const ImVec2 pillMin{ pMax.x - padX - pillW, y + 1.0f * scale };
        const ImVec2 pillMax{ pillMin.x + pillW, pillMin.y + pillH };
        dl->AddRectFilled(pillMin, pillMax,
            m_settings.visAutoCycleSec > 0 ? theme.lcdAccent.ToImU32(0.28f) : theme.vuOff.ToImU32(0.65f), 4.0f * scale);
        dl->AddRect(pillMin, pillMax,
            m_settings.visAutoCycleSec > 0 ? theme.lcdAccent.ToImU32(0.85f) : theme.bevelHi.ToImU32(0.35f), 4.0f * scale, 0, 1.0f);
        dl->AddText({ pillMin.x + 9.0f * scale, pillMin.y + (pillH - autoSz.y) * 0.5f },
            m_settings.visAutoCycleSec > 0 ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f), autoBuf);
        ImGui::SetCursorScreenPos(pillMin);
        if (ImGui::InvisibleButton("##VisAutoCycleBtn", { pillW, pillH }))
            CycleVisAutoCycleInterval();

        y += headSize + 10.0f * scale;

        // Category tab bar (2 compact rows of 4 tabs so all 8 categories are immediately visible & clickable!)
        const float tabGap = 6.0f * scale;
        const float tabW = (size.x - padX * 2.0f - tabGap * 3.0f) * 0.25f;
        const float tabH = 26.0f * scale;
        for (int c = 0; c < static_cast<int>(kVisualizerCategoryCount); ++c)
        {
            const int row = c / 4;
            const int col = c % 4;
            const ImVec2 tMin{ pos.x + padX + static_cast<float>(col) * (tabW + tabGap),
                               y + static_cast<float>(row) * (tabH + 5.0f * scale) };
            const ImVec2 tMax{ tMin.x + tabW, tMin.y + tabH };
            const bool active = (c == m_visPickerCategory);
            dl->AddRectFilled(tMin, tMax, active ? theme.selBg.ToImU32(0.95f) : theme.lcdBg.ToImU32(0.75f), 4.0f * scale);
            dl->AddRect(tMin, tMax, active ? theme.lcdAccent.ToImU32(0.95f) : theme.bevelHi.ToImU32(0.25f), 4.0f * scale, 0, 1.1f);
            const char* catLbl = VisualizerCategoryName(static_cast<VisualizerCategory>(c));
            const ImVec2 ts = ImGui::CalcTextSize(catLbl);
            dl->AddText({ tMin.x + (tabW - ts.x) * 0.5f, tMin.y + (tabH - ts.y) * 0.5f },
                active ? theme.textHighlight.ToImU32(1.0f) : theme.textMuted.ToImU32(0.95f), catLbl);
            ImGui::SetCursorScreenPos(tMin);
            char tid[24]{};
            std::snprintf(tid, sizeof(tid), "##VisCat%d", c);
            if (ImGui::InvisibleButton(tid, { tabW, tabH }))
            {
                m_visPickerCategory = c;
                m_visPickerCursor = 0;
                m_visPickerScrollNeeded = true;
                auto newList = FilterVisualizers(static_cast<VisualizerCategory>(c), m_settings.visFavoritesMask);
                if (!newList.empty())
                {
                    m_preferVideoView = false;
                    m_settings.visMode = static_cast<std::uint8_t>(newList[0]->mode);
                    m_stageFlash = 0.55f;
                }
            }
        }
        y += (tabH * 2.0f) + 14.0f * scale;
        dl->AddLine({ pos.x + padX, y }, { pMax.x - padX, y }, theme.bevelHi.ToImU32(0.30f), 1.0f);
        y += 8.0f * scale;

        // Bottom info card height reserved
        const float infoH = 82.0f * scale;
        const float listH = std::max(80.0f * scale, (pMax.y - infoH - 14.0f * scale) - y);

        ImGui::SetCursorScreenPos({ pos.x + padX, y });
        if (ImGui::BeginChild("##VisPickerList", { size.x - padX * 2.0f, listH }, false, ImGuiWindowFlags_AlwaysVerticalScrollbar))
        {
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            if (count == 0)
            {
                ImGui::Spacing();
                ImGui::TextColored(theme.textMuted.ToImVec4(0.9f), "No favorite visualizers yet.");
                ImGui::TextWrapped("Switch to another tab and press X to star your favorites!");
            }
            else
            {
                const float rowH = 34.0f * scale;
                const float rowW = ImGui::GetContentRegionAvail().x;
                for (int i = 0; i < count; ++i)
                {
                    const auto* meta = list[static_cast<std::size_t>(i)];
                    const bool sel = (i == m_visPickerCursor);
                    const bool fav = IsVisualizerFavorite(m_settings.visFavoritesMask, meta->mode);
                    const ImVec2 rMin = ImGui::GetCursorScreenPos();
                    const ImVec2 rMax{ rMin.x + rowW, rMin.y + rowH - 2.0f * scale };

                    char bid[28]{};
                    std::snprintf(bid, sizeof(bid), "##VisRow%d", i);
                    if (ImGui::InvisibleButton(bid, { rowW, rowH }))
                    {
                        m_visPickerCursor = i;
                        m_preferVideoView = false;
                        m_settings.visMode = static_cast<std::uint8_t>(meta->mode);
                        m_configDirty = true;
                        m_visAutoCycleTimer = 0.0f;
                        SaveConfig(false);
                        m_modal = ModalKind::None;
                        TriggerVisualizerOsd(meta->name);
                    }
                    if (ImGui::IsItemHovered() && m_visPickerCursor != i)
                    {
                        m_visPickerCursor = i;
                        m_preferVideoView = false;
                        m_settings.visMode = static_cast<std::uint8_t>(meta->mode);
                    }
                    if (sel && m_visPickerScrollNeeded)
                    {
                        ImGui::SetScrollHereY(0.38f);
                        m_visPickerScrollNeeded = false;
                    }

                    if (sel)
                    {
                        cdl->AddRectFilled(rMin, rMax, theme.selBg.ToImU32(0.96f), 5.0f * scale);
                        cdl->AddRect(rMin, rMax, theme.lcdAccent.ToImU32(0.85f), 5.0f * scale, 0, 1.3f);
                    }
                    else if ((i & 1) == 0)
                    {
                        cdl->AddRectFilled(rMin, rMax, theme.lcdBg.ToImU32(0.28f), 4.0f * scale);
                    }

                    const float ty = rMin.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f - 1.0f * scale;
                    // Favorite star indicator
                    cdl->AddText({ rMin.x + 8.0f * scale, ty },
                        fav ? IM_COL32(255, 212, 64, 255) : theme.textMuted.ToImU32(0.28f),
                        fav ? "*" : ".");

                    // Visualizer name
                    cdl->AddText({ rMin.x + 26.0f * scale, ty },
                        sel ? theme.textHighlight.ToImU32(1.0f) : theme.textPrimary.ToImU32(0.95f),
                        meta->name);

                    // Source pill on right (X-Amp / Pulsr / X-Files)
                    const ImVec2 srcSz = ImGui::CalcTextSize(meta->source);
                    const float bW = srcSz.x + 12.0f * scale;
                    const float bH = 20.0f * scale;
                    const ImVec2 bMin{ rMax.x - bW - 8.0f * scale, rMin.y + (rowH - bH) * 0.5f - 1.0f * scale };
                    const ImU32 bCol = SourceBadgeColor(meta->source);
                    cdl->AddRectFilled(bMin, { bMin.x + bW, bMin.y + bH }, (bCol & 0x00FFFFFFu) | (0x28u << 24), 4.0f * scale);
                    cdl->AddText({ bMin.x + 6.0f * scale, bMin.y + (bH - srcSz.y) * 0.5f }, bCol, meta->source);
                }
            }
        }
        ImGui::EndChild();

        // Bottom info card showing description of highlighted visualizer
        const ImVec2 infoMin{ pos.x + padX, pMax.y - infoH - 10.0f * scale };
        const ImVec2 infoMax{ pMax.x - padX, pMax.y - 10.0f * scale };
        dl->AddRectFilled(infoMin, infoMax, theme.lcdBg.ToImU32(0.88f), 6.0f * scale);
        dl->AddRect(infoMin, infoMax, theme.bevelHi.ToImU32(0.28f), 6.0f * scale, 0, 1.0f);
        if (count > 0)
        {
            const auto* cur = list[static_cast<std::size_t>(m_visPickerCursor)];
            ImGui::SetCursorScreenPos({ infoMin.x + 12.0f * scale, infoMin.y + 8.0f * scale });
            ImGui::BeginGroup();
            ImGui::TextColored(theme.lcdAccent.ToImVec4(1.0f), "%s  [%s · %s]",
                cur->name, cur->source, VisualizerCategoryName(cur->category));
            ImGui::PushTextWrapPos(infoMax.x - 12.0f * scale);
            ImGui::TextColored(theme.textMuted.ToImVec4(0.95f), "%s", cur->description);
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
}
