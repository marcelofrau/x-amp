#include "PlayerUi.h"

#include "Core/Formats.h"
#include "Core/Dsp/Equalizer.h"
#include "WinampWidgets.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace XAmp::UI
{
namespace
{
bool DrawSkinRect(
    ImDrawList* draw,
    const Core::WinampSkin& skin,
    std::uintptr_t texId,
    Core::SkinSheet sheet,
    int sx,
    int sy,
    int sw,
    int sh,
    ImVec2 dstMin,
    ImVec2 dstMax,
    ImU32 tint = IM_COL32_WHITE) noexcept
{
    if (texId == 0 || !skin.HasSheet(sheet))
        return false;
    const Core::SkinSprite* sprite = skin.FindSprite(sheet, sx, sy, sw, sh);
    if (!sprite)
        return false;
    const ImVec2 visibleMax{
        dstMin.x + (dstMax.x - dstMin.x) * static_cast<float>(sprite->visibleW) / static_cast<float>(sw),
        dstMin.y + (dstMax.y - dstMin.y) * static_cast<float>(sprite->visibleH) / static_cast<float>(sh) };
    draw->AddImage(
        reinterpret_cast<ImTextureID>(texId), dstMin, visibleMax,
        { sprite->u0, sprite->v0 }, { sprite->u1, sprite->v1 }, tint);
    return true;
}
} // namespace

void PlayerUi::RenderWinampEqualizerOverlay(std::uint32_t width, std::uint32_t height, float scale)
{
    const Core::WinampSkin& skin = *m_activeSkin;
    const std::uintptr_t tex = m_activeSkinTextureId;
    const Theme& theme = ActiveTheme();
    const float s = std::min({ static_cast<float>(width) * 0.88f / 275.0f,
        static_cast<float>(height) * 0.68f / 116.0f, 3.2f * scale });
    const ImVec2 size{ 275.0f * s, 116.0f * s };
    const ImVec2 origin{ (static_cast<float>(width) - size.x) * 0.5f,
        (static_cast<float>(height) - size.y) * 0.48f };

    ImGui::SetNextWindowPos(origin, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##WinampEqOverlay", nullptr, flags))
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        auto point = [&](float x, float y) { return ImVec2{ origin.x + x * s, origin.y + y * s }; };
        auto blit = [&](int sx, int sy, int sw, int sh, float x, float y) {
            DrawSkinRect(draw, skin, tex, Core::SkinSheet::EqMain, sx, sy, sw, sh,
                point(x, y), point(x + static_cast<float>(sw), y + static_cast<float>(sh)));
        };
        auto button = [&](const char* id, float x, float y, float w, float h) {
            ImGui::SetCursorScreenPos(point(x, y));
            return ImGui::InvisibleButton(id, { w * s, h * s });
        };

        blit(0, 0, 275, 116, 0, 0);
        blit(0, 134, 275, 14, 0, 0);
        blit(0, 116, 9, 9, 264, 3);
        if (button("##SkinEqClose", 264, 3, 9, 9))
        {
            SaveConfig(false);
            m_modal = ModalKind::None;
        }

        blit(m_settings.eqEnabled ? 69 : 10, 119, 26, 12, 14, 18);
        if (button("##SkinEqOn", 14, 18, 26, 12))
        {
            m_settings.eqEnabled = !m_settings.eqEnabled;
            PushSettingsToEngine();
            m_configDirty = true;
        }
        blit(224, 164, 44, 12, 217, 18);
        if (button("##SkinEqPreset", 217, 18, 44, 12))
        {
            const auto presets = Core::Dsp::EqPresets();
            m_settings.eqPreset = (m_settings.eqPreset + 1) % presets.size();
            m_settings.eqPreamp = presets[m_settings.eqPreset].preamp;
            m_settings.eqBands = presets[m_settings.eqPreset].gains;
            PushSettingsToEngine();
            m_configDirty = true;
            ShowToast(std::string("EQ Preset: ") + presets[m_settings.eqPreset].name);
        }

        blit(0, 294, 113, 19, 86, 17);
        const auto curve = m_engine.EqCurvePreview();
        ImVec2 previous{};
        for (int i = 0; i <= 56; ++i)
        {
            const float t = static_cast<float>(i) / 56.0f;
            const float frequency = std::exp(std::log(40.0f) + (std::log(18000.0f) - std::log(40.0f)) * t);
            const float db = curve.EvaluateCurveDb(frequency);
            const ImVec2 next = point(87.0f + t * 110.0f, std::clamp(26.0f - db * 0.58f, 18.0f, 34.0f));
            if (i > 0)
                draw->AddLine(previous, next, m_settings.eqEnabled ? theme.lcdAccent.ToImU32() : theme.textMuted.ToImU32(), std::max(1.0f, s * 0.5f));
            previous = next;
        }

        for (int i = 0; i < 11; ++i)
        {
            const float x = i == 0 ? 21.0f : 78.0f + static_cast<float>(i - 1) * 18.0f;
            float& gain = i == 0 ? m_settings.eqPreamp : m_settings.eqBands[static_cast<std::size_t>(i - 1)];
            const float value = std::clamp((gain + 12.0f) / 24.0f, 0.0f, 1.0f);
            const int frame = std::clamp(static_cast<int>(std::lround(value * 27.0f)), 0, 27);
            blit(13 + (frame % 14) * 15, 164 + (frame / 14) * 65, 14, 63, x, 38);
            char id[32]{};
            std::snprintf(id, sizeof(id), "##SkinEqBand%d", i);
            button(id, x, 38, 14, 63);
            const bool active = ImGui::IsItemActive();
            if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                m_eqCursor = i;
                const float y = (ImGui::GetIO().MousePos.y - origin.y) / s;
                const float newGain = (1.0f - std::clamp((y - 43.5f) / 51.0f, 0.0f, 1.0f)) * 24.0f - 12.0f;
                if (std::abs(newGain - gain) > 0.01f)
                {
                    gain = newGain;
                    PushSettingsToEngine();
                    m_configDirty = true;
                }
            }
            const float thumbY = 38.0f + (1.0f - std::clamp((gain + 12.0f) / 24.0f, 0.0f, 1.0f)) * 51.0f;
            blit(0, active ? 176 : 164, 11, 11, x + 1.0f, thumbY);
            if (m_eqCursor == i)
                draw->AddRect(point(x - 1.0f, 37), point(x + 15.0f, 102),
                    theme.lcdAccent.ToImU32(0.9f), 0.0f, 0, std::max(1.0f, s * 0.5f));
        }
    }
    ImGui::End();
}

void PlayerUi::RenderWinampClassicDeck(
    ImDrawList* draw,
    ImVec2 origin,
    float s,
    const Audio::PlaybackSnapshot& snap)
{
    if (!m_activeSkin.has_value() || m_activeSkinTextureId == 0)
        return;

    const Core::WinampSkin& skin = *m_activeSkin;
    const std::uintptr_t tex = m_activeSkinTextureId;
    const Theme& theme = ActiveTheme();
    const bool activeChrome = PlayerStaysActive();

    auto pt = [&](float wx, float wy) noexcept -> ImVec2 {
        return { std::round(origin.x + wx * s), std::round(origin.y + wy * s) };
    };
    auto blit = [&](Core::SkinSheet sheet, int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh) {
        // Unrounded: every sprite must sample on the same pixel grid as the chassis, or 1.5x looks uneven.
        DrawSkinRect(
            draw, skin, tex, sheet, sx, sy, sw, sh,
            { origin.x + dx * s, origin.y + dy * s },
            { origin.x + (dx + dw) * s, origin.y + (dy + dh) * s });
    };

    // 1. Base 275x116 Winamp Classic chassis (main.bmp) — 1:1 uniform scale, zero distortion.
    blit(Core::SkinSheet::Main, 0, 0, 275, 116, 0, 0, 275, 116);

    // 2. Titlebar (titlebar.bmp: active 27,0,275,14 | inactive 27,15,275,14).
    if (skin.HasSheet(Core::SkinSheet::Titlebar))
    {
        blit(Core::SkinSheet::Titlebar, 27, activeChrome ? 0 : 15, 275, 14, 0, 0, 275, 14);
    }

    // 3. Play / Pause / Stop status glyph (playpaus.bmp at 24,28,9,9).
    if (skin.HasSheet(Core::SkinSheet::PlayPaus))
    {
        int ppx = 18; // Stop
        if (snap.state == Audio::PlaybackState::Playing) ppx = 0;
        else if (snap.state == Audio::PlaybackState::Paused) ppx = 9;
        blit(Core::SkinSheet::PlayPaus, ppx, 0, 9, 9, 24, 28, 9, 9);
    }

    // 4. Time display digits (nums_ex.bmp / numbers.bmp at exact Winamp coordinates).
    const double effectivePos = (m_pendingSeekTimer > 0.0f) ? m_pendingSeekPos : snap.positionSec;
    const double displaySec = (m_settings.showRemaining && snap.durationSec > 0.0)
        ? std::max(0.0, snap.durationSec - effectivePos)
        : effectivePos;
    const bool negative = m_settings.showRemaining && snap.durationSec > 0.0;
    const int totalSec = std::max(0, static_cast<int>(std::floor(displaySec)));
    const int mins = std::min(99, totalSec / 60);
    const int secs = totalSec % 60;

    if (skin.HasSheet(Core::SkinSheet::Numbers))
    {
        auto drawDigit = [&](int cellIdx, float dx, float dy) {
            blit(Core::SkinSheet::Numbers, cellIdx * 9, 0, 9, 13, dx, dy, 9, 13);
        };
        if (negative)
        {
            if (skin.numbersExtended)
                drawDigit(11, 39, 26);
            else
                draw->AddRectFilled(pt(40, 31), pt(46, 33), theme.lcdFg.ToImU32(1.0f));
        }
        drawDigit(mins / 10, 48, 26);
        drawDigit(mins % 10, 60, 26);
        drawDigit(secs / 10, 78, 26);
        drawDigit(secs % 10, 90, 26);
    }

    // 5. Mini-Spectrum Analyzer inside the exact 76x16 Winamp vis window (24,43,76,16) using viscolor.txt!
    {
        const ImVec2 vMin = pt(24, 43);
        const ImVec2 vMax = pt(100, 59);
        const Core::SkinRgb bgRgb = skin.palette.hasVisColor ? skin.palette.visColors[0] : skin.palette.lcdBg;
        draw->AddRectFilled(vMin, vMax, IM_COL32(bgRgb.r, bgRgb.g, bgRgb.b, 255));

        constexpr int kBars = 19; // 19 bars * 4px (3px bar + 1px gap) = 76px exact!
        constexpr int kRows = 16;
        const auto& analyzer = m_engine.Analyzer();
        const auto& bars = analyzer.bars;
        const auto& peaks = analyzer.barPeaks;
        const std::size_t srcCount = bars.size();
        for (int b = 0; b < kBars && srcCount > 0; ++b)
        {
            const std::size_t srcIdx = std::min(
                srcCount - 1,
                static_cast<std::size_t>((static_cast<double>(b) * static_cast<double>(srcCount)) / static_cast<double>(kBars)));
            const float lvl = std::clamp(bars[srcIdx], 0.0f, 1.0f);
            const float pk = std::clamp(peaks[srcIdx], 0.0f, 1.0f);
            const int litRows = static_cast<int>(std::round(lvl * static_cast<float>(kRows)));
            const int peakRow = static_cast<int>(std::round(pk * static_cast<float>(kRows - 1)));

            const float bx = 24.0f + static_cast<float>(b * 4);
            for (int r = 0; r < litRows; ++r)
            {
                const ImU32 col = theme.VuColor(static_cast<float>(r) / 15.0f).ToImU32(1.0f);
                const float ry = 58.0f - static_cast<float>(r);
                draw->AddRectFilled(pt(bx, ry), pt(bx + 3.0f, ry + 1.0f), col);
            }
            if (m_settings.vuPeakHold && pk > 0.03f)
            {
                const float py = 58.0f - static_cast<float>(std::clamp(peakRow, 0, 15));
                draw->AddRectFilled(pt(bx, py), pt(bx + 3.0f, py + 1.0f), theme.vuPeak.ToImU32(1.0f));
            }
        }
    }

    // 6. Track Marquee inside the exact 154x12 Winamp title display (111,27,154,12).
    {
        const ImVec2 mMin = pt(111, 27);
        const ImVec2 mMax = pt(265, 39);
        const std::string title = snap.title.empty() ? "X-Amp — Ready" : snap.title;
        std::string scrollStr = title + "  ***  ";
        if (!snap.codec.empty())
            scrollStr = title + " [" + snap.codec + "]  ***  ";

        const float fontScale = std::clamp((10.5f * s) / std::max(10.0f, ImGui::GetFontSize()), 0.55f, 1.0f);
        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize() * fontScale;
        const ImVec2 ts = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, scrollStr.c_str());
        const float boxW = mMax.x - mMin.x;
        const float ty = std::round(mMin.y + ((mMax.y - mMin.y) - ts.y) * 0.5f);

        draw->PushClipRect(mMin, mMax, true);
        const ImU32 textCol = theme.lcdFg.ToImU32(1.0f);
        if (ts.x <= boxW)
        {
            draw->AddText(font, fontSize, { mMin.x + 2.0f, ty }, textCol, title.c_str());
        }
        else
        {
            const float scrollPx = std::fmod(m_marqueeOffset * 30.0f * (s * 0.5f), ts.x);
            const float xStart = mMin.x - scrollPx;
            draw->AddText(font, fontSize, { xStart, ty }, textCol, scrollStr.c_str());
            draw->AddText(font, fontSize, { xStart + ts.x, ty }, textCol, scrollStr.c_str());
        }
        draw->PopClipRect();
    }

    // 7. Bitrate (kbps) & Sample Rate (kHz) in exact Winamp LCD boxes:
    // kbps = (111, 43, 15, 6) [3 digits of 5x6] | kHz = (156, 43, 10, 6) [2 digits of 5x6].
    {
        std::uint32_t kbps = snap.bitrateKbps;
        if (kbps == 0 && (snap.state == Audio::PlaybackState::Playing || snap.state == Audio::PlaybackState::Paused || snap.isDemo))
        {
            if (snap.isDemo)
                kbps = 320u;
            else if (snap.sampleRate > 0)
                kbps = std::min(999u, (snap.sampleRate * std::max(1u, snap.channels) * 16u) / 1000u);
        }
        const std::uint32_t khz = (snap.sampleRate > 0) ? std::min(99u, snap.sampleRate / 1000u) : 48u;

        char kbpsBuf[8]{};
        char khzBuf[8]{};
        if (kbps > 0)
            std::snprintf(kbpsBuf, sizeof(kbpsBuf), "%3u", std::min(999u, kbps));
        else
            std::snprintf(kbpsBuf, sizeof(kbpsBuf), "   ");
        std::snprintf(khzBuf, sizeof(khzBuf), "%2u", khz);

        if (skin.HasSheet(Core::SkinSheet::Text))
        {
            // Winamp text.bmp row 1 (y=6, h=6): digits '0'..'9' at x = digit * 5, width 5px each.
            auto drawSkinDigits = [&](const char* str, int maxSlots, float startX, float startY) {
                for (int i = 0; i < maxSlots && str[i] != '\0'; ++i)
                {
                    if (str[i] >= '0' && str[i] <= '9')
                    {
                        const int digit = str[i] - '0';
                        blit(Core::SkinSheet::Text, digit * 5, 6, 5, 6, startX + static_cast<float>(i * 5), startY, 5, 6);
                    }
                }
            };
            drawSkinDigits(kbpsBuf, 3, 111.0f, 43.0f);
            drawSkinDigits(khzBuf, 2, 156.0f, 43.0f);
        }
        else
        {
            ImFont* font = ImGui::GetFont();
            const float smallSize = std::max(9.0f, 5.8f * s);
            const ImU32 col = theme.lcdFg.ToImU32(1.0f);
            draw->AddText(font, smallSize, pt(111.0f, 42.5f), col, kbpsBuf);
            draw->AddText(font, smallSize, pt(156.0f, 42.5f), col, khzBuf);
        }
    }

    // 8. Mono / Stereo indicators (monoster.bmp: Mono at 212,41 | Stereo at 239,41).
    if (skin.HasSheet(Core::SkinSheet::MonoSter))
    {
        const bool isStereo = (snap.channels != 1);
        blit(Core::SkinSheet::MonoSter, 29, isStereo ? 12 : 0, 27, 12, 212, 41, 27, 12);
        blit(Core::SkinSheet::MonoSter, 0, isStereo ? 0 : 12, 29, 12, 239, 41, 29, 12);
    }

    // 9. Volume slider (volume.bmp: 28 frames of 68x13 spaced 15px at 107,57,68,13 + optional thumb).
    {
        const float vol01 = m_settings.muted ? 0.0f : (static_cast<float>(m_settings.volume) / 100.0f);
        const ImVec2 vMin = pt(107, 57);
        const ImVec2 vMax = pt(175, 70);
        ImGui::SetCursorScreenPos(vMin);
        ImGui::InvisibleButton("##WaVol", { vMax.x - vMin.x, vMax.y - vMin.y });
        if (ImGui::IsItemActive() && ImGui::IsMouseDown(0))
        {
            const float rel = std::clamp((ImGui::GetIO().MousePos.x - vMin.x) / std::max(1.0f, vMax.x - vMin.x), 0.0f, 1.0f);
            m_settings.volume = static_cast<std::uint32_t>(std::round(rel * 100.0f));
            m_settings.muted = false;
            m_engine.SetVolume(m_settings.volume);
            m_engine.SetMuted(false);
            m_configDirty = true;
        }
        if (skin.HasSheet(Core::SkinSheet::Volume))
        {
            const int frameIdx = std::clamp(static_cast<int>(std::lround(vol01 * 27.0f)), 0, 27);
            blit(Core::SkinSheet::Volume, 0, frameIdx * 15, 68, 13, 107, 57, 68, 13);
            if (skin.Sheet(Core::SkinSheet::Volume).height >= 433)
            {
                const float thumbX = 107.0f + vol01 * (68.0f - 14.0f);
                blit(Core::SkinSheet::Volume, 15, 422, 14, 11, thumbX, 58, 14, 11);
            }
        }
    }

    // 10. Balance slider (balance.bmp at 177,57,38,13).
    if (skin.HasSheet(Core::SkinSheet::Balance))
    {
        const float balNorm = static_cast<float>(std::abs(m_settings.balance)) / 100.0f;
        const int frameIdx = std::clamp(static_cast<int>(std::lround(balNorm * 27.0f)), 0, 27);
        blit(Core::SkinSheet::Balance, 9, frameIdx * 15, 38, 13, 177, 57, 38, 13);
        if (skin.Sheet(Core::SkinSheet::Balance).height >= 433)
        {
            const float bal01 = (static_cast<float>(m_settings.balance) + 100.0f) / 200.0f;
            const float thumbX = 177.0f + bal01 * (38.0f - 14.0f);
            blit(Core::SkinSheet::Balance, 15, 422, 14, 11, thumbX, 58, 14, 11);
        }
    }

    // 11. EQ & PL toggles (shufrep.bmp: EQ at 219,58,23,12 | PL at 242,58,23,12).
    if (skin.HasSheet(Core::SkinSheet::ShufRep))
    {
        const ImVec2 eqMin = pt(219, 58);
        const ImVec2 eqMax = pt(242, 70);
        ImGui::SetCursorScreenPos(eqMin);
        if (ImGui::InvisibleButton("##WaEq", { eqMax.x - eqMin.x, eqMax.y - eqMin.y }))
            m_modal = ModalKind::Equalizer;
        blit(Core::SkinSheet::ShufRep, 0, m_settings.eqEnabled ? 73 : 61, 23, 12, 219, 58, 23, 12);
        blit(Core::SkinSheet::ShufRep, 23, 73, 23, 12, 242, 58, 23, 12); // PL always ON
    }

    // 12. Seekbar / Position bar (posbar.bmp: track 0,0,248,10 at 16,72 | thumb 248,0,29,10).
    {
        const float seek01 = (snap.durationSec > 0.01)
            ? std::clamp(static_cast<float>(effectivePos / snap.durationSec), 0.0f, 1.0f)
            : 0.0f;
        const ImVec2 pMin = pt(16, 72);
        const ImVec2 pMax = pt(264, 82);
        ImGui::SetCursorScreenPos(pMin);
        ImGui::InvisibleButton("##WaPos", { pMax.x - pMin.x, pMax.y - pMin.y });
        if (ImGui::IsItemActive() && ImGui::IsMouseDown(0) && snap.durationSec > 0.01)
        {
            const float rel = std::clamp((ImGui::GetIO().MousePos.x - pMin.x) / std::max(1.0f, pMax.x - pMin.x), 0.0f, 1.0f);
            m_engine.SeekSeconds(static_cast<double>(rel) * snap.durationSec);
        }
        if (skin.HasSheet(Core::SkinSheet::PosBar))
        {
            blit(Core::SkinSheet::PosBar, 0, 0, 248, 10, 16, 72, 248, 10);
            const float thumbX = 16.0f + seek01 * (248.0f - 29.0f);
            blit(Core::SkinSheet::PosBar, 248, 0, 29, 10, thumbX, 72, 29, 10);
        }
    }

    // 13. Transport buttons (cbuttons.bmp at exact Winamp coordinates, responding to gamepad pressDepth!).
    if (skin.HasSheet(Core::SkinSheet::CButtons))
    {
        auto cbtn = [&](const char* id, int sx, int sw, int sh, float dx, float dy, bool active, float pressDepth) -> bool {
            const ImVec2 bMin = pt(dx, dy);
            const ImVec2 bMax = pt(dx + static_cast<float>(sw), dy + static_cast<float>(sh));
            ImGui::SetCursorScreenPos(bMin);
            const bool clicked = ImGui::InvisibleButton(id, { bMax.x - bMin.x, bMax.y - bMin.y });
            const bool pressed = ImGui::IsItemActive() || active || pressDepth > 0.15f;
            const int sy = pressed ? sh : 0;
            blit(Core::SkinSheet::CButtons, sx, sy, sw, sh, dx, dy, static_cast<float>(sw), static_cast<float>(sh));
            return clicked;
        };

        if (cbtn("##WaPrev", 0, 23, 18, 16, 88, false, DeckPressDepth(DeckButton::Prev)))
        {
            TriggerDeckPress(DeckButton::Prev);
            PlayPrev();
        }
        if (cbtn("##WaPlay", 23, 23, 18, 39, 88, snap.state == Audio::PlaybackState::Playing, DeckPressDepth(DeckButton::Play)))
        {
            TriggerDeckPress(DeckButton::Play);
            if (snap.state == Audio::PlaybackState::Playing) m_engine.SeekSeconds(0.0);
            else if (snap.state == Audio::PlaybackState::Paused) m_engine.Play();
            else if (!m_playlist.Tracks().empty()) PlayTrackAt(m_playlist.selectedIdx, true, 0.0);
        }
        if (cbtn("##WaPause", 46, 23, 18, 62, 88, snap.state == Audio::PlaybackState::Paused, DeckPressDepth(DeckButton::Pause)))
        {
            TriggerDeckPress(DeckButton::Pause);
            m_engine.TogglePlayPause();
        }
        if (cbtn("##WaStop", 69, 23, 18, 85, 88, snap.state == Audio::PlaybackState::Stopped, DeckPressDepth(DeckButton::Stop)))
        {
            TriggerDeckPress(DeckButton::Stop);
            m_engine.Stop();
        }
        if (cbtn("##WaNext", 92, 22, 18, 108, 88, false, DeckPressDepth(DeckButton::Next)))
        {
            TriggerDeckPress(DeckButton::Next);
            PlayNext(false);
        }
        if (cbtn("##WaEject", 114, 22, 16, 136, 89, false, 0.0f))
        {
            OpenBrowserModal();
        }
    }

    // 14. Shuffle & Repeat toggles (shufrep.bmp: SHUF at 164,89,47,15 | REP at 210,89,28,15).
    if (skin.HasSheet(Core::SkinSheet::ShufRep))
    {
        const ImVec2 shMin = pt(164, 89);
        const ImVec2 shMax = pt(211, 104);
        ImGui::SetCursorScreenPos(shMin);
        if (ImGui::InvisibleButton("##WaShuf", { shMax.x - shMin.x, shMax.y - shMin.y }))
        {
            m_playlist.shuffle = !m_playlist.shuffle;
            m_configDirty = true;
        }
        blit(Core::SkinSheet::ShufRep, 28, m_playlist.shuffle ? 30 : 0, 47, 15, 164, 89, 47, 15);

        const ImVec2 rpMin = pt(210, 89);
        const ImVec2 rpMax = pt(238, 104);
        ImGui::SetCursorScreenPos(rpMin);
        if (ImGui::InvisibleButton("##WaRep", { rpMax.x - rpMin.x, rpMax.y - rpMin.y }))
        {
            m_playlist.repeat = Core::NextRepeatMode(m_playlist.repeat);
            m_configDirty = true;
        }
        const bool repOn = (m_playlist.repeat != Core::RepeatMode::Off);
        blit(Core::SkinSheet::ShufRep, 0, repOn ? 30 : 0, 28, 15, 210, 89, 28, 15);
    }
}

bool PlayerUi::DrawWinampPlaylistChrome(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    float s,
    ImVec2& outListMin,
    ImVec2& outListMax) const
{
    if (!m_activeSkin.has_value() || m_activeSkinTextureId == 0 ||
        !m_activeSkin->HasSheet(Core::SkinSheet::Pledit))
        return false;

    const Core::WinampSkin& skin = *m_activeSkin;
    const std::uintptr_t tex = m_activeSkinTextureId;
    const bool activeChrome = PlayerStaysActive();
    const int topY = activeChrome ? 0 : 21;

    const float totalW = max.x - min.x;
    const float totalH = max.y - min.y;
    const float topH = 20.0f * s;
    const float botH = 38.0f * s;
    const float leftW = 12.0f * s;
    const float rightW = 20.0f * s;

    if (totalW < (leftW + rightW + 40.0f) || totalH < (topH + botH + 40.0f))
        return false;

    // Fill interior with authentic pledit.txt NormalBG color.
    const Core::SkinRgb bg = skin.palette.hasPledit ? skin.palette.plNormalBg : skin.palette.lcdBg;
    draw->AddRectFilled(min, max, IM_COL32(bg.r, bg.g, bg.b, 255));

    // Top bar: exact Winamp horizontal tiling (left 25px, repeating 25px tile, centered 100px title, right 25px).
    const float capW = 25.0f * s;
    const float titleW = 100.0f * s;
    const float titleX0 = std::round(min.x + (totalW - titleW) * 0.5f);
    const float titleX1 = titleX0 + titleW;

    DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 0, topY, 25, 20,
        { min.x, min.y }, { min.x + capW, min.y + topH });
    DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 153, topY, 25, 20,
        { max.x - capW, min.y }, { max.x, min.y + topH });

    // Tile left filler between left cap and centered title (clipping last partial tile cleanly, no stretching!).
    draw->PushClipRect({ min.x + capW, min.y }, { titleX0, min.y + topH }, true);
    for (float x = min.x + capW; x < titleX0; x += capW)
    {
        DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 127, topY, 25, 20,
            { x, min.y }, { x + capW, min.y + topH });
    }
    draw->PopClipRect();
    // Centered title graphic ("WINAMP PLAYLIST")
    DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 26, topY, 100, 20,
        { titleX0, min.y }, { titleX1, min.y + topH });
    // Tile right filler between centered title and right cap
    draw->PushClipRect({ titleX1, min.y }, { max.x - capW, min.y + topH }, true);
    for (float x = titleX1; x < max.x - capW; x += capW)
    {
        DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 127, topY, 25, 20,
            { x, min.y }, { x + capW, min.y + topH });
    }
    draw->PopClipRect();

    // Left & Right borders: exact Winamp vertical tiling in 29px steps (no stretching!).
    const float tileH = 29.0f * s;
    const float midTop = min.y + topH;
    const float midBot = max.y - botH;
    draw->PushClipRect({ min.x, midTop }, { max.x + 1.0f, midBot }, true);
    for (float y = midTop; y < midBot; y += tileH)
    {
        DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 0, 42, 12, 29,
            { min.x, y }, { min.x + leftW, y + tileH });
        DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 31, 42, 20, 29,
            { max.x - rightW, y }, { max.x, y + tileH });
    }
    draw->PopClipRect();

    // Bottom bar: left 125px + right 150px (= 275px exact, zero stretching!).
    const float botLeftW = 125.0f * s;
    const float botRightW = 150.0f * s;
    const float botY = max.y - botH;
    DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 0, 72, 125, 38,
        { min.x, botY }, { min.x + botLeftW, max.y });
    DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 126, 72, 150, 38,
        { max.x - botRightW, botY }, { max.x, max.y });
    // If width ever exceeds 275*s, fill center gap with repeating 25px bottom tile (179,0,25,38).
    if (min.x + botLeftW < max.x - botRightW - 0.5f)
    {
        draw->PushClipRect({ min.x + botLeftW, botY }, { max.x - botRightW, max.y }, true);
        for (float x = min.x + botLeftW; x < max.x - botRightW; x += capW)
        {
            DrawSkinRect(draw, skin, tex, Core::SkinSheet::Pledit, 179, 0, 25, 38,
                { x, botY }, { x + capW, max.y });
        }
        draw->PopClipRect();
    }

    outListMin = { min.x + leftW + 2.0f, midTop + 2.0f };
    outListMax = { max.x - rightW - 2.0f, midBot - 2.0f };
    return true;
}
}
