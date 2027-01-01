#include "Visualizers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

namespace XAmp::UI
{
namespace
{
void RenderFftSpectrum(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    VisualFxState& fx,
    const Theme& theme,
    bool peakHold,
    float scale)
{
    const float padX = 28.0f * scale;
    const float topPad = 36.0f * scale;
    const float botPad = 50.0f * scale;
    const ImVec2 rMin{ min.x + padX, min.y + topPad };
    const ImVec2 rMax{ max.x - padX, max.y - botPad };
    const float w = std::max(1.0f, rMax.x - rMin.x);
    const float h = std::max(1.0f, rMax.y - rMin.y);

    // Split 82% main spectrum + 18% subtle mirror floor reflection
    const float floorY = rMin.y + h * 0.84f;
    const float mainH = std::max(40.0f, floorY - rMin.y);
    const float reflH = std::max(16.0f, rMax.y - floorY - 6.0f * scale);

    draw->AddLine({ rMin.x, floorY + 2.0f }, { rMax.x, floorY + 2.0f }, theme.lcdAccent.ToImU32(0.30f), 1.5f);

    constexpr int kBars = static_cast<int>(Core::Dsp::kNumSpectrumBars);
    const float gapX = std::max(4.0f, 5.5f * scale);
    const float barW = (w - gapX * static_cast<float>(kBars - 1)) / static_cast<float>(kBars);

    const int rows = std::clamp(static_cast<int>(mainH / (11.5f * scale)), 16, 36);
    const float gapY = std::max(2.0f, 2.8f * scale);
    const float segH = (mainH - gapY * static_cast<float>(rows - 1)) / static_cast<float>(rows);

    for (int b = 0; b < kBars; ++b)
    {
        const float x0 = rMin.x + static_cast<float>(b) * (barW + gapX);
        const float x1 = x0 + barW;
        const float val = std::clamp(analyzer.bars[static_cast<std::size_t>(b)], 0.0f, 1.0f);
        const float peak = std::clamp(analyzer.barPeaks[static_cast<std::size_t>(b)], 0.0f, 1.0f);

        const int litRows = static_cast<int>(std::round(val * static_cast<float>(rows)));
        const int peakRow = std::clamp(static_cast<int>(std::round(peak * static_cast<float>(rows - 1))), 0, rows - 1);

        // Soft ambient glow column behind active bar
        if (val > 0.04f)
        {
            const float glowTop = floorY - val * mainH;
            const Rgb glowRgb = theme.VuColor(val * 0.85f);
            draw->AddRectFilled(
                { x0 - 2.0f * scale, glowTop },
                { x1 + 2.0f * scale, floorY },
                glowRgb.ToImU32(0.14f),
                3.0f * scale);
        }

        for (int r = 0; r < rows; ++r)
        {
            const float y1 = floorY - static_cast<float>(r) * (segH + gapY);
            const float y0 = y1 - segH;
            const float norm = static_cast<float>(r) / static_cast<float>(rows - 1);

            if (r < litRows)
            {
                draw->AddRectFilled({ x0, y0 }, { x1, y1 }, theme.VuColor(norm).ToImU32(1.0f), 1.5f);
            }
            else
            {
                draw->AddRectFilled({ x0, y0 }, { x1, y1 }, theme.vuOff.ToImU32(0.28f), 1.5f);
            }
        }

        // Subtle mirror reflection beneath the floor line
        if (val > 0.04f)
        {
            const float rLen = val * reflH;
            const Rgb baseCol = theme.VuColor(val * 0.45f);
            draw->AddRectFilledMultiColor(
                { x0, floorY + 5.0f },
                { x1, floorY + 5.0f + rLen },
                baseCol.ToImU32(0.32f), baseCol.ToImU32(0.32f),
                baseCol.ToImU32(0.02f), baseCol.ToImU32(0.02f));
        }

        // Glowing floating peak cap + occasional rising spark on hot peaks
        if (peakHold && peak > 0.02f)
        {
            const float py1 = floorY - static_cast<float>(peakRow) * (segH + gapY);
            const float py0 = py1 - std::max(3.5f, segH * 0.85f);
            draw->AddRectFilled({ x0 - 1.0f, py0 - 1.0f }, { x1 + 1.0f, py1 + 1.0f }, theme.lcdAccent.ToImU32(0.38f), 2.0f);
            draw->AddRectFilled({ x0, py0 }, { x1, py1 }, theme.textHighlight.ToImU32(1.0f), 1.5f);
            if (val > 0.82f && ((b + static_cast<int>(fx.timeSec * 20.0f)) % 5 == 0))
            {
                const float nx = ((x0 + x1) * 0.5f - min.x) / std::max(1.0f, max.x - min.x);
                const float ny = (py0 - min.y) / std::max(1.0f, max.y - min.y);
                fx.SpawnPeakSpark(nx, ny, val);
            }
        }
    }

    // Frequency scale labels along bottom floor
    constexpr std::array<std::pair<int, const char*>, 8> kFreqTicks = {{
        { 0, "40Hz" }, { 4, "100Hz" }, { 9, "250Hz" }, { 14, "630Hz" },
        { 18, "1.5k" }, { 22, "4k" }, { 27, "8k" }, { 30, "16k" }
    }};
    for (const auto& [barIdx, lbl] : kFreqTicks)
    {
        const float tx = rMin.x + static_cast<float>(barIdx) * (barW + gapX);
        draw->AddText({ tx, rMax.y + 8.0f * scale }, theme.textMuted.ToImU32(0.75f), lbl);
    }
}

void RenderAdTracker(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    std::string_view trackTitle,
    std::string_view trackSubtitle,
    float scale)
{
    const float padX = 28.0f * scale;
    const float topPad = 24.0f * scale;
    const float botPad = 20.0f * scale;
    const ImVec2 rMin{ min.x + padX, min.y + topPad };
    const ImVec2 rMax{ max.x - padX, max.y - botPad };
    const float w = std::max(1.0f, rMax.x - rMin.x);
    const float h = std::max(1.0f, rMax.y - rMin.y);

    // Song & Tracker telemetry banner
    char hdr[192]{};
    std::snprintf(
        hdr,
        sizeof(hdr),
        "ADTRACKER II   |   PAT %02X   |   BPM %u   |   %.*s",
        analyzer.trackerPattern,
        analyzer.detectedBpm,
        static_cast<int>(std::min<std::size_t>(trackTitle.size(), 64)),
        trackTitle.data());
    draw->AddText(rMin, theme.lcdAccent.ToImU32(1.0f), hdr);
    if (!trackSubtitle.empty())
    {
        const ImVec2 st = ImGui::CalcTextSize(trackSubtitle.data(), trackSubtitle.data() + trackSubtitle.size());
        draw->AddText({ rMax.x - st.x, rMin.y }, theme.textMuted.ToImU32(0.9f), trackSubtitle.data(), trackSubtitle.data() + trackSubtitle.size());
    }

    const float meterY0 = rMin.y + 30.0f * scale;
    const float meterH = std::clamp(h * 0.28f, 90.0f * scale, 200.0f * scale);
    const float meterY1 = meterY0 + meterH;

    constexpr int kCh = static_cast<int>(Core::Dsp::kNumTrackerChannels);
    const float colW = w / static_cast<float>(kCh);

    // 8 lush segmented channel meter columns
    for (int c = 0; c < kCh; ++c)
    {
        const auto& ch = analyzer.trackerCh[static_cast<std::size_t>(c)];
        const float cx0 = rMin.x + static_cast<float>(c) * colW + 5.0f * scale;
        const float cx1 = rMin.x + static_cast<float>(c + 1) * colW - 5.0f * scale;

        // Channel header pill
        draw->AddRectFilled({ cx0, meterY0 }, { cx1, meterY0 + 24.0f * scale },
            ch.active ? theme.trackerRowHi.ToImU32(0.95f) : theme.lcdBg.ToImU32(0.75f), 3.0f * scale);
        char lbl[32]{};
        std::snprintf(lbl, sizeof(lbl), "CH%d %s", c + 1, ch.name);
        draw->AddText({ cx0 + 6.0f * scale, meterY0 + 3.0f * scale },
            ch.active ? theme.textHighlight.ToImU32(1.0f) : theme.textMuted.ToImU32(0.85f), lbl);

        // Current note pill right-aligned in channel header
        const ImVec2 ntSz = ImGui::CalcTextSize(ch.noteStr.data());
        draw->AddText({ cx1 - ntSz.x - 6.0f * scale, meterY0 + 3.0f * scale },
            ch.active ? theme.trackerNote.ToImU32(1.0f) : theme.lcdFgDim.ToImU32(0.85f),
            ch.noteStr.data());

        // Segmented vertical channel meter
        const float barY0 = meterY0 + 28.0f * scale;
        const float barY1 = meterY1;
        const int segs = 14;
        const float segGap = 2.0f * scale;
        const float segH = (barY1 - barY0 - segGap * static_cast<float>(segs - 1)) / static_cast<float>(segs);
        const int lit = static_cast<int>(std::round(std::clamp(ch.level, 0.0f, 1.0f) * static_cast<float>(segs)));
        const int pk = std::clamp(static_cast<int>(std::round(std::clamp(ch.peak, 0.0f, 1.0f) * static_cast<float>(segs - 1))), 0, segs - 1);

        for (int s = 0; s < segs; ++s)
        {
            const float sy1 = barY1 - static_cast<float>(s) * (segH + segGap);
            const float sy0 = sy1 - segH;
            const float norm = static_cast<float>(s) / static_cast<float>(segs - 1);
            ImU32 col = theme.vuOff.ToImU32(0.32f);
            if (ch.peak > 0.04f && s == pk)
                col = theme.textHighlight.ToImU32(1.0f);
            else if (s < lit)
                col = theme.VuColor(norm).ToImU32(0.95f);
            draw->AddRectFilled({ cx0, sy0 }, { cx1, sy1 }, col, 1.5f);
        }
    }

    // Tall full-height scrolling pattern matrix (all 16 rows visible!)
    const float patY0 = meterY1 + 16.0f * scale;
    const float patH = std::max(80.0f, rMax.y - patY0);
    const int visibleRows = static_cast<int>(Core::Dsp::kPatternHistoryRows);
    const float rowH = patH / static_cast<float>(visibleRows);

    draw->AddLine({ rMin.x, patY0 - 6.0f * scale }, { rMax.x, patY0 - 6.0f * scale }, theme.lcdAccent.ToImU32(0.35f), 1.5f);

    const float rowNumW = 46.0f * scale;
    const float cellW = (w - rowNumW) / static_cast<float>(kCh);

    for (int i = 0; i < visibleRows; ++i)
    {
        const std::size_t idx = (analyzer.patternHead + Core::Dsp::kPatternHistoryRows - static_cast<std::size_t>(visibleRows - 1 - i)) %
                                Core::Dsp::kPatternHistoryRows;
        const auto& row = analyzer.patternHist[idx];
        const float y = patY0 + static_cast<float>(i) * rowH;
        const float textY = y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        const bool isCurrent = (i == visibleRows - 1);
        const bool isBeatRow = ((row.rowNum & 3u) == 0u);

        if (isCurrent)
        {
            draw->AddRectFilled({ rMin.x, y }, { rMax.x, y + rowH - 1.0f }, theme.selBg.ToImU32(0.85f), 3.0f * scale);
            draw->AddRect({ rMin.x, y }, { rMax.x, y + rowH - 1.0f }, theme.lcdAccent.ToImU32(0.75f), 3.0f * scale, 0, 1.2f);
        }
        else if (isBeatRow)
        {
            draw->AddRectFilled({ rMin.x, y }, { rMax.x, y + rowH - 1.0f }, theme.trackerRowHi.ToImU32(0.42f));
        }

        char rNum[12]{};
        std::snprintf(rNum, sizeof(rNum), "%02X |", row.rowNum);
        draw->AddText({ rMin.x + 6.0f * scale, textY }, isCurrent ? theme.lcdAccent.ToImU32(1.0f) : theme.textMuted.ToImU32(0.9f), rNum);

        for (int c = 0; c < kCh; ++c)
        {
            const float x = rMin.x + rowNumW + static_cast<float>(c) * cellW;
            const char* note = row.notes[static_cast<std::size_t>(c)].data();
            const bool activeNote = note[0] != '-';
            const std::uint8_t vol = row.vols[static_cast<std::size_t>(c)];

            draw->AddText(
                { x + 6.0f * scale, textY },
                activeNote
                    ? (isCurrent ? theme.textHighlight.ToImU32(1.0f) : theme.trackerNote.ToImU32(0.95f))
                    : theme.lcdFgDim.ToImU32(0.75f),
                note);

            if (vol > 0)
            {
                char instBuf[8]{};
                std::snprintf(instBuf, sizeof(instBuf), "%02X", static_cast<unsigned>(c + 1));
                draw->AddText({ x + 46.0f * scale, textY }, theme.trackerInst.ToImU32(0.85f), instBuf);

                char volBuf[8]{};
                std::snprintf(volBuf, sizeof(volBuf), "%02X", static_cast<unsigned>(vol));
                draw->AddText({ x + 74.0f * scale, textY }, theme.trackerVol.ToImU32(0.92f), volBuf);
            }
        }
    }
}

void RenderCrtOscilloscope(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    float scale)
{
    const float padX = 28.0f * scale;
    const float topPad = 28.0f * scale;
    const float botPad = 26.0f * scale;
    const ImVec2 rMin{ min.x + padX, min.y + topPad };
    const ImVec2 rMax{ max.x - padX, max.y - botPad };
    const float w = std::max(1.0f, rMax.x - rMin.x);

    const float waveW = w * 0.68f;
    const ImVec2 wMin = rMin;
    const ImVec2 wMax{ rMin.x + waveW - 14.0f * scale, rMax.y };
    const float wMidY = (wMin.y + wMax.y) * 0.5f;
    const float amp = (wMax.y - wMin.y) * 0.44f;

    // CRT graticule divisions
    for (int g = 1; g < 8; ++g)
    {
        const float gx = wMin.x + (wMax.x - wMin.x) * (static_cast<float>(g) / 8.0f);
        draw->AddLine({ gx, wMin.y }, { gx, wMax.y }, theme.lcdGrid.ToImU32(0.55f), 1.0f);
    }
    for (int g = 1; g < 6; ++g)
    {
        const float gy = wMin.y + (wMax.y - wMin.y) * (static_cast<float>(g) / 6.0f);
        draw->AddLine({ wMin.x, gy }, { wMax.x, gy }, theme.lcdGrid.ToImU32(0.55f), 1.0f);
    }
    draw->AddLine({ wMin.x, wMidY }, { wMax.x, wMidY }, theme.lcdAccent.ToImU32(0.32f), 1.5f);

    // Dual-beam phosphor bloom (wide faint halo + razor bright core)
    const int points = 160;
    const std::size_t stride = Core::Dsp::kScopeSamples / static_cast<std::size_t>(points);

    for (int i = 1; i < points; ++i)
    {
        const float x0 = wMin.x + (static_cast<float>(i - 1) / static_cast<float>(points - 1)) * (wMax.x - wMin.x);
        const float x1 = wMin.x + (static_cast<float>(i) / static_cast<float>(points - 1)) * (wMax.x - wMin.x);
        const std::size_t s0 = static_cast<std::size_t>(i - 1) * stride;
        const std::size_t s1 = static_cast<std::size_t>(i) * stride;

        const float yr0 = std::clamp(wMidY - analyzer.scopeR[s0] * amp, wMin.y, wMax.y);
        const float yr1 = std::clamp(wMidY - analyzer.scopeR[s1] * amp, wMin.y, wMax.y);
        draw->AddLine({ x0, yr0 }, { x1, yr1 }, theme.scopeR.ToImU32(0.24f), 7.0f * scale);
        draw->AddLine({ x0, yr0 }, { x1, yr1 }, theme.scopeR.ToImU32(0.92f), 2.2f * scale);

        const float yl0 = std::clamp(wMidY - analyzer.scopeL[s0] * amp, wMin.y, wMax.y);
        const float yl1 = std::clamp(wMidY - analyzer.scopeL[s1] * amp, wMin.y, wMax.y);
        draw->AddLine({ x0, yl0 }, { x1, yl1 }, theme.scopeL.ToImU32(0.28f), 8.0f * scale);
        draw->AddLine({ x0, yl0 }, { x1, yl1 }, theme.scopeL.ToImU32(1.0f), 2.6f * scale);
    }

    // Right column: circular XY stereo vectorscope + phase correlation meter
    const ImVec2 xyMin{ rMin.x + waveW + 8.0f * scale, rMin.y };
    const ImVec2 xyMax{ rMax.x, rMax.y - 42.0f * scale };
    const ImVec2 xyCenter{ (xyMin.x + xyMax.x) * 0.5f, (xyMin.y + xyMax.y) * 0.5f };
    const float xyR = std::min(xyMax.x - xyMin.x, xyMax.y - xyMin.y) * 0.45f;

    draw->AddCircleFilled(xyCenter, xyR, theme.lcdBg.ToImU32(0.75f), 40);
    draw->AddCircle(xyCenter, xyR, theme.lcdAccent.ToImU32(0.45f), 40, 1.5f);
    draw->AddCircle(xyCenter, xyR * 0.5f, theme.lcdGrid.ToImU32(0.65f), 32, 1.0f);
    draw->AddLine({ xyCenter.x - xyR, xyCenter.y }, { xyCenter.x + xyR, xyCenter.y }, theme.lcdGrid.ToImU32(0.65f), 1.0f);
    draw->AddLine({ xyCenter.x, xyCenter.y - xyR }, { xyCenter.x, xyCenter.y + xyR }, theme.lcdGrid.ToImU32(0.65f), 1.0f);

    for (std::size_t i = 0; i < Core::Dsp::kScopeSamples; i += 2)
    {
        const float l = analyzer.scopeL[i];
        const float r = analyzer.scopeR[i];
        const float side = (l - r) * 0.707f;
        const float mid = (l + r) * 0.707f;
        const ImVec2 pt{
            std::clamp(xyCenter.x + side * xyR, xyCenter.x - xyR, xyCenter.x + xyR),
            std::clamp(xyCenter.y - mid * xyR, xyCenter.y - xyR, xyCenter.y + xyR),
        };
        draw->AddCircleFilled(pt, 3.8f * scale, theme.scopeL.ToImU32(0.22f), 8);
        draw->AddCircleFilled(pt, 1.8f * scale, theme.scopeL.ToImU32(0.95f), 8);
    }

    // Phase bar (-1 .. +1) with clean label above bar (zero text/bar overlap)
    const float pLabelY = xyMax.y + 4.0f * scale;
    const float pY0 = pLabelY + 18.0f * scale;
    const float pY1 = rMax.y;
    char phBuf[32]{};
    std::snprintf(phBuf, sizeof(phBuf), "STEREO PHASE  %+.2f", analyzer.phaseCorr);
    draw->AddText({ xyMin.x + 2.0f * scale, pLabelY }, theme.textMuted.ToImU32(0.95f), phBuf);

    const float pMidX = (xyMin.x + xyMax.x) * 0.5f;
    draw->AddRectFilled({ xyMin.x, pY0 }, { xyMax.x, pY1 }, theme.vuOff.ToImU32(0.85f), 3.0f * scale);
    draw->AddLine({ pMidX, pY0 }, { pMidX, pY1 }, theme.bevelHi.ToImU32(0.65f), 1.0f);
    const float corrX = pMidX + std::clamp(analyzer.phaseCorr, -1.0f, 1.0f) * ((xyMax.x - xyMin.x) * 0.48f);
    draw->AddRectFilled(
        { std::min(pMidX, corrX), pY0 + 2.0f },
        { std::max(pMidX, corrX), pY1 - 2.0f },
        analyzer.phaseCorr >= 0.0f ? theme.lcdFg.ToImU32(1.0f) : theme.vuPeak.ToImU32(1.0f),
        2.0f);
}

void RenderWaterfall(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    float scale)
{
    const float padX = 20.0f * scale;
    const float topPad = 24.0f * scale;
    const float botPad = 20.0f * scale;
    const ImVec2 rMin{ min.x + padX, min.y + topPad };
    const ImVec2 rMax{ max.x - padX, max.y - botPad };
    const float cellW = (rMax.x - rMin.x) / static_cast<float>(Core::Dsp::kNumSpectrumBars);
    const float cellH = (rMax.y - rMin.y) / static_cast<float>(Core::Dsp::kWaterfallRows);

    for (std::size_t row = 0; row < Core::Dsp::kWaterfallRows; ++row)
    {
        const std::size_t ringIdx = (analyzer.waterfallHead + Core::Dsp::kWaterfallRows - row) % Core::Dsp::kWaterfallRows;
        const float y0 = rMin.y + static_cast<float>(row) * cellH;
        const float y1 = y0 + std::max(2.0f, cellH - 2.0f * scale);
        for (std::size_t b = 0; b < Core::Dsp::kNumSpectrumBars; ++b)
        {
            const float v = std::clamp(analyzer.waterfall[ringIdx][b], 0.0f, 1.0f);
            const float x0 = rMin.x + static_cast<float>(b) * cellW;
            const float x1 = x0 + std::max(2.0f, cellW - 2.0f * scale);
            const ImU32 col = v > 0.03f
                ? theme.VuColor(v).ToImU32(0.28f + v * 0.72f)
                : theme.vuOff.ToImU32(0.24f);
            draw->AddRectFilled({ x0, y0 }, { x1, y1 }, col, 2.0f * scale);
        }
    }
}
}

namespace
{
constexpr std::array<VisualizerMeta, kTotalVisualizers> kVisualizerRegistry = {{
    // --- X-Amp Native (0..3) ---
    { VisualizerMode::WinampFft, "winamp-fft", "Winamp FFT", "FFT", "X-Amp", VisualizerCategory::XAmp,
      "Classic 32-band segmented Winamp spectrum with mirror floor & peak sparks" },
    { VisualizerMode::CrtScope, "crt-scope", "CRT Scope", "CRT", "X-Amp", VisualizerCategory::XAmp,
      "Dual-beam phosphor oscilloscope with circular XY stereo vectorscope" },
    { VisualizerMode::Waterfall, "waterfall", "Waterfall", "WFL", "X-Amp", VisualizerCategory::XAmp,
      "Scrolling 32-band time-frequency spectrogram heatmap" },
    { VisualizerMode::AdTracker, "adtracker", "AdTracker II", "TRK", "X-Amp", VisualizerCategory::XAmp,
      "8-channel retro tracker meters & live scrolling hex pattern matrix" },

    // --- pulsrweb's looks (4..14 - 11 looks) ---
    { VisualizerMode::PulsrStowage, "pulsr-stowage", "Pulsr · Stowage", "STW", "Pulsr", VisualizerCategory::Pulsr,
      "A container yard loaded by the music: pulsrweb's own look" },
    { VisualizerMode::PulsrIndigo, "pulsr-indigo", "Pulsr · Indigo", "IND", "Pulsr", VisualizerCategory::Pulsr,
      "A cube that rolls out a relief of the sound: pulsrweb's own look" },
    { VisualizerMode::PulsrIdkfa, "pulsr-idkfa", "Pulsr · Idkfa", "IDK", "Pulsr", VisualizerCategory::Pulsr,
      "A nineties shooter that plays itself to the beat: pulsrweb's own look" },
    { VisualizerMode::PulsrSpaghettify, "pulsr-spaghettify", "Pulsr · Spaghettify", "SPG", "Pulsr", VisualizerCategory::Pulsr,
      "A black hole with the sound as the disc around it: pulsrweb's own look" },
    { VisualizerMode::PulsrSpines, "pulsr-spines", "Pulsr · Spines", "SPN", "Pulsr", VisualizerCategory::Pulsr,
      "A crate of record spines pulled out by the music: pulsrweb's own look" },
    { VisualizerMode::PulsrClearwater, "pulsr-clearwater", "Pulsr · Clearwater", "CLR", "Pulsr", VisualizerCategory::Pulsr,
      "Clear shallow water moved by the sound: pulsrweb's own look" },
    { VisualizerMode::PulsrMotocross, "pulsr-motocross", "Pulsr · Motocross", "MTX", "Pulsr", VisualizerCategory::Pulsr,
      "Riders on a dirt track shaped by the sound: pulsrweb's own look" },
    { VisualizerMode::PulsrBside, "pulsr-bside", "Pulsr · B-Side", "BSD", "Pulsr", VisualizerCategory::Pulsr,
      "A record with the sound cut into its grooves: pulsrweb's own look" },
    { VisualizerMode::PulsrOg, "pulsr-og", "Pulsr · OG", "OG", "Pulsr", VisualizerCategory::Pulsr,
      "The ridgelines pulsrweb began with: pulsrweb's own look" },
    { VisualizerMode::PulsrP100, "pulsr-p100", "Pulsr · P100", "P10", "Pulsr", VisualizerCategory::Pulsr,
      "White ridgelines on black: pulsrweb's own look" },
    { VisualizerMode::PulsrVapor, "pulsr-vapor", "Pulsr · Vapor", "VPR", "Pulsr", VisualizerCategory::Pulsr,
      "A marble bust on a tiled floor of sound: pulsrweb's own look" },

    // --- X-Files Spectrum & Waves (15..24 — 10 visualizers) ---
    { VisualizerMode::XfRadialSpectrum, "radial-spectrum", "Radial Spectrum", "RAD", "X-Files", VisualizerCategory::Spectrum,
      "360-degree rainbow radial spectrum bars with floating peak stars" },
    { VisualizerMode::XfCircularRadialSpectrum, "circular-radial", "Circular Radial", "CIR", "X-Files", VisualizerCategory::Spectrum,
      "Mirrored dual-ring circular spectrum with pulsing bass core" },
    { VisualizerMode::XfSpiralSpectrum, "spiral-spectrum", "Spiral Spectrum", "SPR", "X-Files", VisualizerCategory::Spectrum,
      "Twin-arm logarithmic galaxy spiral with outward-radiating spectrum bars" },
    { VisualizerMode::XfInvertedBars, "inverted-bars", "Inverted Bars", "INV", "X-Files", VisualizerCategory::Spectrum,
      "Mirrored top-and-bottom hanging neon spectrum equalizer bars" },
    { VisualizerMode::XfIsometricEqualizer, "isometric-eq", "Isometric EQ", "ISO", "X-Files", VisualizerCategory::Spectrum,
      "3D isometric extruded glass prism equalizer pillars with shaded tops" },
    { VisualizerMode::XfWaveform, "waveform", "Waveform", "WAV", "X-Files", VisualizerCategory::Spectrum,
      "Layered neon stereo waveform ribbons with reactive glow fill" },
    { VisualizerMode::XfWaveformTunnel, "waveform-tunnel", "Waveform Tunnel", "WVT", "X-Files", VisualizerCategory::Spectrum,
      "Concentric audio waveform loops flying forward through a neon tunnel" },
    { VisualizerMode::XfThreeDWave, "threed-wave", "3D Wave", "3DW", "X-Files", VisualizerCategory::Spectrum,
      "Undulating 3D perspective sine-mesh ocean sculpted by live frequencies" },
    { VisualizerMode::XfRetroOscilloscope, "retro-oscilloscope", "Retro Oscilloscope", "OSC", "X-Files", VisualizerCategory::Spectrum,
      "Vintage green Tektronix phosphor scope with trigger lock & graticule" },
    { VisualizerMode::XfLissajous, "lissajous", "Lissajous", "LIS", "X-Files", VisualizerCategory::Spectrum,
      "Harmonic XY Lissajous phase attractor figures with phosphor trail" },

    // --- X-Files Retro, Classic & Meters (25..31 — 7 visualizers) ---
    { VisualizerMode::XfAnalogVuMeter, "analog-vu", "Analog VU Meter", "AVU", "X-Files", VisualizerCategory::RetroMeters,
      "Warm backlit dual-channel hi-fi needle VU meters with red clip zone" },
    { VisualizerMode::XfClassicVuMeter, "classic-vu", "Classic VU Meter", "CVU", "X-Files", VisualizerCategory::RetroMeters,
      "Studio rack dual-arc silverface VU meters with dB scale & peak LEDs" },
    { VisualizerMode::XfSynthwaveVuMeter, "synthwave-vu", "Synthwave VU Meter", "SVU", "X-Files", VisualizerCategory::RetroMeters,
      "80s neon magenta/cyan VU meters over a glowing laser perspective grid" },
    { VisualizerMode::XfXbox360Boot, "xbox360-boot", "Xbox 360 Boot", "360", "X-Files", VisualizerCategory::RetroMeters,
      "Iconic luminous green X-sphere with orbiting energy rings & beat pulse" },
    { VisualizerMode::XfGeiss, "geiss-fluid", "Geiss Fluid", "GSS", "X-Files", VisualizerCategory::RetroMeters,
      "Classic Winamp Geiss-inspired flowing plasma waves & symmetric arcs" },
    { VisualizerMode::XfPlasma, "plasma", "Plasma", "PLS", "X-Files", VisualizerCategory::RetroMeters,
      "Old-school demoscene trigonometric color-cycling plasma field" },
    { VisualizerMode::XfKaleidoscope, "kaleidoscope", "Kaleidoscope", "KLD", "X-Files", VisualizerCategory::RetroMeters,
      "12-fold rotational symmetry stained-glass audio kaleidoscope" },

    // --- X-Files Particles, Ambient & Scenes (32..44 — 13 visualizers) ---
    { VisualizerMode::XfNightCity, "night-city", "Night City", "CTY", "X-Files", VisualizerCategory::AmbientFx,
      "Audio-reactive neon skyscraper skyline with lit equalizer windows & rain" },
    { VisualizerMode::XfNeonHarbor, "neon-harbor", "Neon Harbor", "HRB", "X-Files", VisualizerCategory::AmbientFx,
      "Cyberpunk waterfront skyline shimmering in rippled harbor reflections" },
    { VisualizerMode::XfCrystalCave, "crystal-cave", "Crystal Cave", "CRY", "X-Files", VisualizerCategory::AmbientFx,
      "Faceted glowing quartz crystals resonating with harmonic frequencies" },
    { VisualizerMode::XfFireParticles, "fire-particles", "Fire Particles", "FIR", "X-Files", VisualizerCategory::AmbientFx,
      "Roaring volumetric ember & flame plumes surging with bass energy" },
    { VisualizerMode::XfInfernoCore, "inferno-core", "Inferno Core", "INF", "X-Files", VisualizerCategory::AmbientFx,
      "Blazing solar plasma reactor core with corona flares & orbiting sparks" },
    { VisualizerMode::XfParticleBurst, "particle-burst", "Particle Burst", "BST", "X-Files", VisualizerCategory::AmbientFx,
      "Beat-triggered firework shockwaves & rainbow particle explosions" },
    { VisualizerMode::XfRipplePulse, "ripple-pulse", "Ripple Pulse", "RPL", "X-Files", VisualizerCategory::AmbientFx,
      "Expanding concentric acoustic water-drop ripples triggered on beats" },
    { VisualizerMode::XfFeedbackTrail, "feedback-trail", "Feedback Trail", "TRL", "X-Files", VisualizerCategory::AmbientFx,
      "Zooming echo trail of geometric audio ribbons with rainbow decay" },
    { VisualizerMode::XfOrbitingCircles, "orbiting-circles", "Orbiting Circles", "ORB", "X-Files", VisualizerCategory::AmbientFx,
      "Harmonic planetary rings & glowing frequency moons in orbital motion" },
    { VisualizerMode::XfNeonGlare, "neon-glare", "Neon Glare", "GLR", "X-Files", VisualizerCategory::AmbientFx,
      "Anamorphic club laser beams & volumetric lens-flare light sweeps" },
    { VisualizerMode::XfBokehDusk, "bokeh-dusk", "Bokeh Dusk", "BKH", "X-Files", VisualizerCategory::AmbientFx,
      "Warm sunset twilight with soft floating out-of-focus bokeh circles" },
    { VisualizerMode::XfFireflyBokeh, "firefly-bokeh", "Firefly Bokeh", "FFL", "X-Files", VisualizerCategory::AmbientFx,
      "Enchanted midnight forest with glowing drifting audio-reactive fireflies" },
    { VisualizerMode::XfLightTrails, "light-trails", "Light Trails", "LTR", "X-Files", VisualizerCategory::AmbientFx,
      "Long-exposure highway light streaks curving with stereo audio flow" },

    // --- X-Files 3D, Tunnels & Terrains (45..55 — 11 visualizers) ---
    { VisualizerMode::XfThreeDOClassic, "threedo-classic", "3DO Classic Runway", "3DO", "X-Files", VisualizerCategory::ThreeDTerrain,
      "1993 3DO CD player undulating magic carpet of purple/yellow/red symbols" },
    { VisualizerMode::XfThreeDO, "threedo-visualizer", "3DO Kaleido", "3DK", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Retro 3DO psychedelic geometric ribbons & rotating neon polygons" },
    { VisualizerMode::XfComanche, "comanche", "Comanche Terrain", "CMH", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Voxel-space helicopter flyover across audio-sculpted canyon valleys" },
    { VisualizerMode::XfTerrainGenerator, "terrain-generator", "Terrain Generator", "TRN", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Procedural neon wireframe mountain range scrolling endlessly toward you" },
    { VisualizerMode::XfLowPolyMountains, "lowpoly-mountains", "Low-Poly Mountains", "LPM", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Faceted twilight alpine peaks with audio-reactive aurora & snowcaps" },
    { VisualizerMode::XfVoxelMatrix, "voxel-matrix", "Voxel Matrix", "VXM", "X-Files", VisualizerCategory::ThreeDTerrain,
      "3D perspective grid of bouncing luminous frequency-mapped voxel cubes" },
    { VisualizerMode::XfVoxelCanyon, "voxel-canyon", "Voxel Canyon", "VXC", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Stepped terraced voxel gorge racing past beneath a glowing sky" },
    { VisualizerMode::XfFloatingVoxelIsland, "floating-voxel-island", "Voxel Archipelago", "VXI", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Floating sky islands of colorful voxel blocks bobbing to the bass" },
    { VisualizerMode::XfMirrorTunnel, "mirror-tunnel", "Mirror Tunnel", "MTN", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Infinite geometric mirror-hall corridor twisting in sync with the beat" },
    { VisualizerMode::XfRealTunnel, "real-tunnel", "Real Tunnel", "RTN", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Textured cylindrical warp tunnel with curving camera path & neon ribs" },
    { VisualizerMode::XfStarfield, "starfield", "Starfield", "STR", "X-Files", VisualizerCategory::ThreeDTerrain,
      "Deep-space hyperspace star warp with pulsar spectrum aperture & comets" },
}};

VisualPainter g_painter;
}

void SetVisualPainter(VisualPainter painter)
{
    g_painter = std::move(painter);
}

std::span<const VisualizerMeta> AllVisualizers() noexcept
{
    return kVisualizerRegistry;
}

const VisualizerMeta& GetVisualizerMeta(VisualizerMode mode) noexcept
{
    const auto idx = static_cast<std::size_t>(mode);
    return kVisualizerRegistry[idx < kVisualizerRegistry.size() ? idx : 0];
}

const char* VisualizerModeShortName(VisualizerMode mode) noexcept
{
    return GetVisualizerMeta(mode).shortName;
}

const char* VisualizerModeName(VisualizerMode mode) noexcept
{
    return GetVisualizerMeta(mode).name;
}

const char* VisualizerCategoryName(VisualizerCategory cat) noexcept
{
    switch (cat)
    {
    case VisualizerCategory::All:           return "All";
    case VisualizerCategory::Favorites:     return "Favorites";
    case VisualizerCategory::XAmp:          return "X-Amp";
    case VisualizerCategory::Pulsr:         return "Pulsr";
    case VisualizerCategory::Spectrum:      return "Spectrum";
    case VisualizerCategory::RetroMeters:   return "Retro & Meters";
    case VisualizerCategory::AmbientFx:     return "Ambient & FX";
    case VisualizerCategory::ThreeDTerrain: return "3D & Terrain";
    }
    return "All";
}

std::optional<VisualizerMode> FindVisualizerById(std::string_view id) noexcept
{
    for (const auto& meta : kVisualizerRegistry)
    {
        if (id == meta.id)
            return meta.mode;
    }
    return std::nullopt;
}

void RenderVisualizerStage(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    VisualizerMode mode,
    const Core::Dsp::Analyzer& analyzer,
    VisualFxState& fx,
    const Theme& theme,
    bool vuPeakHold,
    std::string_view trackTitle,
    std::string_view trackSubtitle,
    float scale)
{
    if (g_painter)
    {
        const auto texture = g_painter(GetVisualizerMeta(mode).id, static_cast<int>(max.x - min.x), static_cast<int>(max.y - min.y),
            analyzer, ImGui::GetIO().DeltaTime);
        if (texture != 0)
        {
            draw->AddImage(reinterpret_cast<ImTextureID>(texture), min, max);
            return;
        }
    }

    fx.RenderBackdropFx(draw, min, max, theme, mode != VisualizerMode::Waterfall, scale);
    switch (mode)
    {
    default: // and for a visual the GPU could not draw
        RenderFftSpectrum(draw, min, max, analyzer, fx, theme, vuPeakHold, scale);
        break;
    case VisualizerMode::AdTracker:
        RenderAdTracker(draw, min, max, analyzer, theme, trackTitle, trackSubtitle, scale);
        break;
    case VisualizerMode::CrtScope:
        RenderCrtOscilloscope(draw, min, max, analyzer, theme, scale);
        break;
    case VisualizerMode::Waterfall:
        RenderWaterfall(draw, min, max, analyzer, theme, scale);
        break;
    }
    fx.RenderForegroundFx(draw, min, max, theme, scale);
}
}
