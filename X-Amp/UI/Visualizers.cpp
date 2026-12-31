#include "Visualizers.h"
#include "WinampWidgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace XAmp::UI
{
namespace
{
void RenderFftSpectrum(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    bool peakHold,
    float scale)
{
    const float pad = 8.0f * scale;
    const ImVec2 rMin{ min.x + pad, min.y + pad };
    const ImVec2 rMax{ max.x - pad, max.y - pad };
    const float w = std::max(1.0f, rMax.x - rMin.x);
    const float h = std::max(1.0f, rMax.y - rMin.y);

    constexpr int kBars = static_cast<int>(Core::Dsp::kNumSpectrumBars);
    const float gapX = std::max(2.0f, 3.0f * scale);
    const float barW = (w - gapX * static_cast<float>(kBars - 1)) / static_cast<float>(kBars);

    const int rows = std::clamp(static_cast<int>(h / (7.5f * scale)), 10, 28);
    const float gapY = std::max(1.5f, 2.0f * scale);
    const float segH = (h - gapY * static_cast<float>(rows - 1)) / static_cast<float>(rows);

    for (int b = 0; b < kBars; ++b)
    {
        const float x0 = rMin.x + static_cast<float>(b) * (barW + gapX);
        const float x1 = x0 + barW;
        const float val = std::clamp(analyzer.bars[static_cast<std::size_t>(b)], 0.0f, 1.0f);
        const float peak = std::clamp(analyzer.barPeaks[static_cast<std::size_t>(b)], 0.0f, 1.0f);

        const int litRows = static_cast<int>(std::round(val * static_cast<float>(rows)));
        const int peakRow = std::clamp(static_cast<int>(std::round(peak * static_cast<float>(rows - 1))), 0, rows - 1);

        for (int r = 0; r < rows; ++r)
        {
            const float y1 = rMax.y - static_cast<float>(r) * (segH + gapY);
            const float y0 = y1 - segH;
            const float norm = static_cast<float>(r) / static_cast<float>(rows - 1);

            if (r < litRows)
            {
                draw->AddRectFilled({ x0, y0 }, { x1, y1 }, theme.VuColor(norm).ToImU32(1.0f), 1.0f);
            }
            else
            {
                draw->AddRectFilled({ x0, y0 }, { x1, y1 }, theme.vuOff.ToImU32(0.45f), 1.0f);
            }
        }

        if (peakHold && peak > 0.02f)
        {
            const float py1 = rMax.y - static_cast<float>(peakRow) * (segH + gapY);
            const float py0 = py1 - std::max(2.5f, segH * 0.75f);
            draw->AddRectFilled({ x0, py0 }, { x1, py1 }, theme.textHighlight.ToImU32(1.0f), 1.0f);
        }
    }
}

void RenderAdTracker(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    float scale)
{
    const float pad = 8.0f * scale;
    const ImVec2 rMin{ min.x + pad, min.y + pad };
    const ImVec2 rMax{ max.x - pad, max.y - pad };
    const float w = std::max(1.0f, rMax.x - rMin.x);
    const float h = std::max(1.0f, rMax.y - rMin.y);

    // Top status strip: PAT / BPM
    char hdr[64]{};
    std::snprintf(hdr, sizeof(hdr), "ADTRACKER II   PAT %02X   BPM %u", analyzer.trackerPattern, analyzer.detectedBpm);
    draw->AddText(rMin, theme.lcdAccent.ToImU32(1.0f), hdr);

    const float headerH = 22.0f * scale;
    const float meterH = h * 0.34f;
    const float meterY0 = rMin.y + headerH;
    const float meterY1 = meterY0 + meterH;

    constexpr int kCh = static_cast<int>(Core::Dsp::kNumTrackerChannels);
    const float colW = w / static_cast<float>(kCh);

    for (int c = 0; c < kCh; ++c)
    {
        const auto& ch = analyzer.trackerCh[static_cast<std::size_t>(c)];
        const float cx0 = rMin.x + static_cast<float>(c) * colW + 3.0f * scale;
        const float cx1 = rMin.x + static_cast<float>(c + 1) * colW - 3.0f * scale;

        // Channel meter bar
        const float barY0 = meterY0 + 18.0f * scale;
        const float barY1 = meterY1 - 2.0f * scale;
        draw->AddRectFilled({ cx0, barY0 }, { cx1, barY1 }, theme.vuOff.ToImU32(0.55f), 1.0f);
        const float fillH = std::clamp(ch.level, 0.0f, 1.0f) * std::max(1.0f, barY1 - barY0);
        if (fillH > 1.0f)
        {
            draw->AddRectFilled(
                { cx0, barY1 - fillH },
                { cx1, barY1 },
                theme.VuColor(ch.level).ToImU32(0.95f),
                1.0f);
        }

        // Channel label + note
        char lbl[32]{};
        std::snprintf(lbl, sizeof(lbl), "%s %s", ch.name, ch.noteStr.data());
        draw->AddText({ cx0, meterY0 }, ch.active ? theme.trackerNote.ToImU32(1.0f) : theme.textMuted.ToImU32(0.85f), lbl);
    }

    // Bottom scrolling pattern history table (matching social-preview.png tracker view!)
    const float patY0 = meterY1 + 6.0f * scale;
    const float rowH = std::max(15.0f, 18.0f * scale);
    const int visibleRows = std::clamp(static_cast<int>((rMax.y - patY0) / rowH), 3, 8);
    draw->AddLine({ rMin.x, patY0 - 3.0f }, { rMax.x, patY0 - 3.0f }, theme.lcdGrid.ToImU32(1.0f), 1.0f);

    for (int i = 0; i < visibleRows; ++i)
    {
        const std::size_t idx = (analyzer.patternHead + Core::Dsp::kPatternHistoryRows - static_cast<std::size_t>(visibleRows - 1 - i)) %
                                Core::Dsp::kPatternHistoryRows;
        const auto& row = analyzer.patternHist[idx];
        const float y = patY0 + static_cast<float>(i) * rowH;
        const bool isLatest = (i == visibleRows - 1);

        if (isLatest)
        {
            draw->AddRectFilled(
                { rMin.x, y - 1.0f },
                { rMax.x, y + rowH - 1.0f },
                theme.trackerRowHi.ToImU32(0.95f));
        }

        char rNum[12]{};
        std::snprintf(rNum, sizeof(rNum), "%02X|", row.rowNum);
        draw->AddText({ rMin.x + 2.0f, y }, theme.textMuted.ToImU32(1.0f), rNum);

        const float startX = rMin.x + 34.0f * scale;
        const float cellW = (rMax.x - startX) / static_cast<float>(kCh);
        for (int c = 0; c < kCh; ++c)
        {
            const char* note = row.notes[static_cast<std::size_t>(c)].data();
            const bool activeNote = note[0] != '-';
            const float x = startX + static_cast<float>(c) * cellW;
            draw->AddText(
                { x, y },
                activeNote
                    ? (isLatest ? theme.textHighlight.ToImU32(1.0f) : theme.trackerNote.ToImU32(0.9f))
                    : theme.lcdFgDim.ToImU32(0.85f),
                note);
            if (cellW > 64.0f * scale && row.vols[static_cast<std::size_t>(c)] > 0)
            {
                char vBuf[8]{};
                std::snprintf(vBuf, sizeof(vBuf), "%02X", row.vols[static_cast<std::size_t>(c)]);
                draw->AddText({ x + 36.0f * scale, y }, theme.trackerVol.ToImU32(0.85f), vBuf);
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
    const float pad = 8.0f * scale;
    const ImVec2 rMin{ min.x + pad, min.y + pad };
    const ImVec2 rMax{ max.x - pad, max.y - pad };
    const float w = std::max(1.0f, rMax.x - rMin.x);

    const float waveW = w * 0.68f;
    const ImVec2 wMin = rMin;
    const ImVec2 wMax{ rMin.x + waveW - 6.0f * scale, rMax.y };
    const float wMidY = (wMin.y + wMax.y) * 0.5f;
    const float amp = (wMax.y - wMin.y) * 0.42f;

    // Graticule center lines
    draw->AddLine({ wMin.x, wMidY }, { wMax.x, wMidY }, theme.lcdGrid.ToImU32(1.0f), 1.0f);
    draw->AddLine({ (wMin.x + wMax.x) * 0.5f, wMin.y }, { (wMin.x + wMax.x) * 0.5f, wMax.y }, theme.lcdGrid.ToImU32(1.0f), 1.0f);

    // Draw Right (cyan) then Left (emerald) phosphor traces
    const int points = 128;
    const std::size_t stride = Core::Dsp::kScopeSamples / static_cast<std::size_t>(points);
    const ImU32 colL = theme.scopeL.ToImU32(1.0f);
    const ImU32 colR = theme.scopeR.ToImU32(0.85f);

    for (int i = 1; i < points; ++i)
    {
        const float x0 = wMin.x + (static_cast<float>(i - 1) / static_cast<float>(points - 1)) * (wMax.x - wMin.x);
        const float x1 = wMin.x + (static_cast<float>(i) / static_cast<float>(points - 1)) * (wMax.x - wMin.x);
        const std::size_t s0 = static_cast<std::size_t>(i - 1) * stride;
        const std::size_t s1 = static_cast<std::size_t>(i) * stride;

        const float yr0 = std::clamp(wMidY - analyzer.scopeR[s0] * amp, wMin.y, wMax.y);
        const float yr1 = std::clamp(wMidY - analyzer.scopeR[s1] * amp, wMin.y, wMax.y);
        draw->AddLine({ x0, yr0 }, { x1, yr1 }, colR, std::max(1.5f, 1.8f * scale));

        const float yl0 = std::clamp(wMidY - analyzer.scopeL[s0] * amp, wMin.y, wMax.y);
        const float yl1 = std::clamp(wMidY - analyzer.scopeL[s1] * amp, wMin.y, wMax.y);
        draw->AddLine({ x0, yl0 }, { x1, yl1 }, colL, std::max(1.8f, 2.2f * scale));
    }

    // Right panel: XY Lissajous stereo vectorscope + phase correlation bar
    const ImVec2 xyMin{ rMin.x + waveW + 4.0f * scale, rMin.y };
    const ImVec2 xyMax{ rMax.x, rMax.y - 24.0f * scale };
    const ImVec2 xyCenter{ (xyMin.x + xyMax.x) * 0.5f, (xyMin.y + xyMax.y) * 0.5f };
    const float xyR = std::min(xyMax.x - xyMin.x, xyMax.y - xyMin.y) * 0.44f;

    draw->AddRect(xyMin, xyMax, theme.lcdGrid.ToImU32(1.0f));
    draw->AddCircle(xyCenter, xyR, theme.lcdGrid.ToImU32(0.8f), 24, 1.0f);
    for (std::size_t i = 0; i < Core::Dsp::kScopeSamples; i += 4)
    {
        const float l = analyzer.scopeL[i];
        const float r = analyzer.scopeR[i];
        const float side = (l - r) * 0.707f;
        const float mid = (l + r) * 0.707f;
        const ImVec2 pt{
            std::clamp(xyCenter.x + side * xyR, xyMin.x + 2.0f, xyMax.x - 2.0f),
            std::clamp(xyCenter.y - mid * xyR, xyMin.y + 2.0f, xyMax.y - 2.0f),
        };
        draw->AddRectFilled(pt, { pt.x + 2.0f * scale, pt.y + 2.0f * scale }, theme.scopeL.ToImU32(0.85f));
    }

    // Phase bar (-1 .. +1)
    const float pY0 = xyMax.y + 6.0f * scale;
    const float pY1 = rMax.y;
    const float pMidX = (xyMin.x + xyMax.x) * 0.5f;
    draw->AddRectFilled({ xyMin.x, pY0 }, { xyMax.x, pY1 }, theme.vuOff.ToImU32(0.9f));
    const float corrX = pMidX + std::clamp(analyzer.phaseCorr, -1.0f, 1.0f) * ((xyMax.x - xyMin.x) * 0.48f);
    draw->AddRectFilled(
        { std::min(pMidX, corrX), pY0 + 2.0f },
        { std::max(pMidX, corrX), pY1 - 2.0f },
        analyzer.phaseCorr >= 0.0f ? theme.lcdFg.ToImU32(1.0f) : theme.vuPeak.ToImU32(1.0f));
    char phBuf[32]{};
    std::snprintf(phBuf, sizeof(phBuf), "PHASE %+.2f", analyzer.phaseCorr);
    draw->AddText({ xyMin.x + 4.0f, pY0 }, theme.textPrimary.ToImU32(0.9f), phBuf);
}

void RenderWaterfall(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    float scale)
{
    const float pad = 6.0f * scale;
    const ImVec2 rMin{ min.x + pad, min.y + pad };
    const ImVec2 rMax{ max.x - pad, max.y - pad };
    const float cellW = (rMax.x - rMin.x) / static_cast<float>(Core::Dsp::kNumSpectrumBars);
    const float cellH = (rMax.y - rMin.y) / static_cast<float>(Core::Dsp::kWaterfallRows);

    for (std::size_t row = 0; row < Core::Dsp::kWaterfallRows; ++row)
    {
        const std::size_t ringIdx = (analyzer.waterfallHead + Core::Dsp::kWaterfallRows - row) % Core::Dsp::kWaterfallRows;
        const float y0 = rMin.y + static_cast<float>(row) * cellH;
        const float y1 = y0 + std::max(1.0f, cellH - 1.0f);
        for (std::size_t b = 0; b < Core::Dsp::kNumSpectrumBars; ++b)
        {
            const float v = std::clamp(analyzer.waterfall[ringIdx][b], 0.0f, 1.0f);
            const float x0 = rMin.x + static_cast<float>(b) * cellW;
            const float x1 = x0 + std::max(1.0f, cellW - 1.0f);
            const ImU32 col = v > 0.03f
                ? theme.VuColor(v).ToImU32(0.25f + v * 0.75f)
                : theme.vuOff.ToImU32(0.35f);
            draw->AddRectFilled({ x0, y0 }, { x1, y1 }, col);
        }
    }
}
}

const char* VisualizerModeShortName(VisualizerMode mode) noexcept
{
    switch (mode)
    {
    case VisualizerMode::WinampFft: return "FFT";
    case VisualizerMode::AdTracker: return "TRK";
    case VisualizerMode::CrtScope:  return "CRT";
    case VisualizerMode::Waterfall: return "WFL";
    }
    return "FFT";
}

const char* VisualizerModeName(VisualizerMode mode) noexcept
{
    switch (mode)
    {
    case VisualizerMode::WinampFft: return "Winamp FFT";
    case VisualizerMode::AdTracker: return "AdTracker II";
    case VisualizerMode::CrtScope:  return "CRT Scope";
    case VisualizerMode::Waterfall: return "Waterfall";
    }
    return "Winamp FFT";
}

void RenderVisualizer(
    ImDrawList* draw,
    ImVec2 min,
    ImVec2 max,
    VisualizerMode mode,
    const Core::Dsp::Analyzer& analyzer,
    const Theme& theme,
    bool vuPeakHold,
    float scale)
{
    Widgets::DrawSunkenLcd(draw, min, max, theme, mode != VisualizerMode::Waterfall, scale);

    switch (mode)
    {
    case VisualizerMode::WinampFft:
        RenderFftSpectrum(draw, min, max, analyzer, theme, vuPeakHold, scale);
        break;
    case VisualizerMode::AdTracker:
        RenderAdTracker(draw, min, max, analyzer, theme, scale);
        break;
    case VisualizerMode::CrtScope:
        RenderCrtOscilloscope(draw, min, max, analyzer, theme, scale);
        break;
    case VisualizerMode::Waterfall:
        RenderWaterfall(draw, min, max, analyzer, theme, scale);
        break;
    }
}
}
