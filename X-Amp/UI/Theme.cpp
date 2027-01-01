#include "Theme.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace XAmp::UI
{
namespace
{
constexpr auto kThemes = std::to_array<Theme>({
    // 0: TUI-AMP Gunmetal (Exact social-preview.png & winamp-skin/preview.png palette)
    {
        "TUI-AMP Gunmetal (Preview)",
        "GUNMTL",
        Rgb::Hex(0x0D131A), Rgb::Hex(0x2D3740), Rgb::Hex(0x222B33), Rgb::Hex(0x627584), Rgb::Hex(0x10151B),
        Rgb::Hex(0x242F38), Rgb::Hex(0xECFAFF), Rgb::Hex(0x1E5A6E), Rgb::Hex(0x1B6D80), Rgb::Hex(0xECFAFF),
        Rgb::Hex(0x384652), Rgb::Hex(0xA5F8FF),
        Rgb::Hex(0x081014), Rgb::Hex(0x122630), Rgb::Hex(0x2EFF7A), Rgb::Hex(0x123826), Rgb::Hex(0x38E8FF),
        Rgb::Hex(0x37434E), Rgb::Hex(0xDCEAF2), Rgb::Hex(0x24C866), Rgb::Hex(0x05140B),
        Rgb::Hex(0xD8E8F0), Rgb::Hex(0x8094A2), Rgb::Hex(0xECFAFF),
        Rgb::Hex(0x1AE066), Rgb::Hex(0x38E8FF), Rgb::Hex(0xFFBA24), Rgb::Hex(0xFF3044), Rgb::Hex(0x14242C),
        Rgb::Hex(0x2EFF7A), Rgb::Hex(0x38E8FF), Rgb::Hex(0x91FFB9), Rgb::Hex(0x38E8FF), Rgb::Hex(0xFFBA24), Rgb::Hex(0x142A36),
        Rgb::Hex(0x183E52), Rgb::Hex(0xECFAFF), Rgb::Hex(0x94F5FF),
    },
    // 1: Winamp Classic 2.9x Metallic Slate + Phosphor Green LCD
    {
        "Winamp Classic 2.9x",
        "WINAMP",
        Rgb::Hex(0x10131C), Rgb::Hex(0x232837), Rgb::Hex(0x1B1F2C), Rgb::Hex(0x4E5A78), Rgb::Hex(0x0D1018),
        Rgb::Hex(0x1C2540), Rgb::Hex(0xE8F0FF), Rgb::Hex(0x3B5387), Rgb::Hex(0x2D6CDF), Rgb::Hex(0xFFFFFF),
        Rgb::Hex(0x36415C), Rgb::Hex(0xD8E2F8),
        Rgb::Hex(0x070B0E), Rgb::Hex(0x142224), Rgb::Hex(0x00F060), Rgb::Hex(0x194D2F), Rgb::Hex(0x52C4FF),
        Rgb::Hex(0x31394F), Rgb::Hex(0xDCE6FF), Rgb::Hex(0x00A848), Rgb::Hex(0x04120A),
        Rgb::Hex(0xD8E0F0), Rgb::Hex(0x7C88A8), Rgb::Hex(0xFFE066),
        Rgb::Hex(0x00D856), Rgb::Hex(0xB8F020), Rgb::Hex(0xFF9E1B), Rgb::Hex(0xFF2E4D), Rgb::Hex(0x19232E),
        Rgb::Hex(0x00FF77), Rgb::Hex(0x38C6FF), Rgb::Hex(0x5CFF9D), Rgb::Hex(0xFFD166), Rgb::Hex(0x52C4FF), Rgb::Hex(0x162538),
        Rgb::Hex(0x1D488F), Rgb::Hex(0xFFFFFF), Rgb::Hex(0x3BFF7A),
    },
    // 2: AdTracker II / DOS VGA Cobalt Tracker
    {
        "AdTracker II (DOS OPL2)",
        "ADTRK2",
        Rgb::Hex(0x030818), Rgb::Hex(0x0A1845), Rgb::Hex(0x071236), Rgb::Hex(0x3874D4), Rgb::Hex(0x030718),
        Rgb::Hex(0x123278), Rgb::Hex(0xFFFFFF), Rgb::Hex(0x2864B8), Rgb::Hex(0x00B8D4), Rgb::Hex(0x031018),
        Rgb::Hex(0x18346E), Rgb::Hex(0xA6E8FF),
        Rgb::Hex(0x030A1E), Rgb::Hex(0x0D224E), Rgb::Hex(0x40F8FF), Rgb::Hex(0x144564), Rgb::Hex(0xFFE64D),
        Rgb::Hex(0x152B62), Rgb::Hex(0xC2E6FF), Rgb::Hex(0x00D4E8), Rgb::Hex(0x031020),
        Rgb::Hex(0xC8E4FF), Rgb::Hex(0x5E82BA), Rgb::Hex(0xFFF055),
        Rgb::Hex(0x00E5FF), Rgb::Hex(0x55FF66), Rgb::Hex(0xFFE640), Rgb::Hex(0xFF4265), Rgb::Hex(0x0B1E44),
        Rgb::Hex(0x40F8FF), Rgb::Hex(0xFFE64D), Rgb::Hex(0xFFFFFF), Rgb::Hex(0x40F8FF), Rgb::Hex(0x55FF88), Rgb::Hex(0x14336E),
        Rgb::Hex(0x007A9E), Rgb::Hex(0xFFFFFF), Rgb::Hex(0xFFF055),
    },
    // 3: RAD Player Amber CRT Hardware Monitor
    {
        "RAD Player Amber CRT",
        "RAD-CRT",
        Rgb::Hex(0x0B0704), Rgb::Hex(0x1B140C), Rgb::Hex(0x140E08), Rgb::Hex(0x6E4C24), Rgb::Hex(0x080502),
        Rgb::Hex(0x2D1E0E), Rgb::Hex(0xFFE0A3), Rgb::Hex(0x784E1A), Rgb::Hex(0xE88A14), Rgb::Hex(0x120A02),
        Rgb::Hex(0x3D2A14), Rgb::Hex(0xFFD280),
        Rgb::Hex(0x090602), Rgb::Hex(0x241708), Rgb::Hex(0xFFB31A), Rgb::Hex(0x52350A), Rgb::Hex(0xFFE49E),
        Rgb::Hex(0x2F2112), Rgb::Hex(0xFFCF78), Rgb::Hex(0xFF9F1C), Rgb::Hex(0x140A02),
        Rgb::Hex(0xF5D59C), Rgb::Hex(0x947244), Rgb::Hex(0xFFF0C2),
        Rgb::Hex(0xC97A10), Rgb::Hex(0xFFB81C), Rgb::Hex(0xFFE066), Rgb::Hex(0xFF3D2E), Rgb::Hex(0x22160A),
        Rgb::Hex(0xFFBA26), Rgb::Hex(0xFF6B2B), Rgb::Hex(0xFFE49E), Rgb::Hex(0xFFA822), Rgb::Hex(0xE67E22), Rgb::Hex(0x2A1C0B),
        Rgb::Hex(0x7A480D), Rgb::Hex(0xFFF5D6), Rgb::Hex(0xFFD15C),
    },
    // 4: Neon Synthwave / Outrun Hardware Rack
    {
        "Neon Synthwave Rack",
        "SYNTH",
        Rgb::Hex(0x090512), Rgb::Hex(0x170E2B), Rgb::Hex(0x110A22), Rgb::Hex(0x5B3699), Rgb::Hex(0x07030F),
        Rgb::Hex(0x27134A), Rgb::Hex(0xFFE6FA), Rgb::Hex(0x7C2EA8), Rgb::Hex(0xFF2A85), Rgb::Hex(0xFFFFFF),
        Rgb::Hex(0x2D1B54), Rgb::Hex(0x80F4FF),
        Rgb::Hex(0x070410), Rgb::Hex(0x1E1138), Rgb::Hex(0x00F5FF), Rgb::Hex(0x18485C), Rgb::Hex(0xFF3DA6),
        Rgb::Hex(0x251742), Rgb::Hex(0xE8D8FF), Rgb::Hex(0xFF2A85), Rgb::Hex(0xFFFFFF),
        Rgb::Hex(0xE8DCFF), Rgb::Hex(0x886FB3), Rgb::Hex(0x00F5FF),
        Rgb::Hex(0x00F0FF), Rgb::Hex(0x9D4EDD), Rgb::Hex(0xFF2A85), Rgb::Hex(0xFFE600), Rgb::Hex(0x1C1133),
        Rgb::Hex(0x00F5FF), Rgb::Hex(0xFF2A85), Rgb::Hex(0x00F5FF), Rgb::Hex(0xFF52B8), Rgb::Hex(0xA6FF4D), Rgb::Hex(0x241345),
        Rgb::Hex(0x6D1B6E), Rgb::Hex(0xFFFFFF), Rgb::Hex(0x00F5FF),
    },
    // 5: P31 Green Phosphor Oscilloscope
    {
        "P31 Phosphor Scope",
        "P31-CRT",
        Rgb::Hex(0x030905), Rgb::Hex(0x0A1A0E), Rgb::Hex(0x07130A), Rgb::Hex(0x266335), Rgb::Hex(0x020703),
        Rgb::Hex(0x102E18), Rgb::Hex(0xC8FFD6), Rgb::Hex(0x1F5E30), Rgb::Hex(0x1ED760), Rgb::Hex(0x031207),
        Rgb::Hex(0x153B20), Rgb::Hex(0x98F5B5),
        Rgb::Hex(0x020A04), Rgb::Hex(0x0B2612), Rgb::Hex(0x38FF7A), Rgb::Hex(0x124A24), Rgb::Hex(0xB8FFD0),
        Rgb::Hex(0x112B18), Rgb::Hex(0x9EFFBC), Rgb::Hex(0x38FF7A), Rgb::Hex(0x021207),
        Rgb::Hex(0xAEFFC7), Rgb::Hex(0x46855A), Rgb::Hex(0xE0FFEA),
        Rgb::Hex(0x168A3E), Rgb::Hex(0x30E068), Rgb::Hex(0x88FFAA), Rgb::Hex(0xE6FFEE), Rgb::Hex(0x0B1E10),
        Rgb::Hex(0x38FF7A), Rgb::Hex(0xA8FFC4), Rgb::Hex(0xC8FFDA), Rgb::Hex(0x4DFF88), Rgb::Hex(0x28BD5A), Rgb::Hex(0x12301B),
        Rgb::Hex(0x1B5E30), Rgb::Hex(0xE8FFF0), Rgb::Hex(0x52FF8C),
    },
});
}

Rgb Rgb::Lerp(Rgb a, Rgb b, float t) noexcept
{
    const float k = std::clamp(t, 0.0f, 1.0f);
    return {
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(a.r) + (static_cast<float>(b.r) - static_cast<float>(a.r)) * k, 0.0f, 255.0f)),
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(a.g) + (static_cast<float>(b.g) - static_cast<float>(a.g)) * k, 0.0f, 255.0f)),
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(a.b) + (static_cast<float>(b.b) - static_cast<float>(a.b)) * k, 0.0f, 255.0f)),
    };
}

Rgb Rgb::Scale(float factor) const noexcept
{
    return {
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(r) * factor, 0.0f, 255.0f)),
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(g) * factor, 0.0f, 255.0f)),
        static_cast<std::uint8_t>(std::clamp(static_cast<float>(b) * factor, 0.0f, 255.0f)),
    };
}

Rgb Theme::VuColor(float norm) const noexcept
{
    const float v = std::clamp(norm, 0.0f, 1.0f);
    if (v < 0.60f)
        return Rgb::Lerp(vuLow, vuMid, v / 0.60f);
    if (v < 0.88f)
        return Rgb::Lerp(vuMid, vuHigh, (v - 0.60f) / 0.28f);
    return Rgb::Lerp(vuHigh, vuPeak, (v - 0.88f) / 0.12f);
}

std::span<const Theme> AllThemes() noexcept
{
    return kThemes;
}

const Theme& ThemeByIndex(std::size_t idx) noexcept
{
    return kThemes[idx % kThemes.size()];
}

namespace
{
float SrgbChannelToLinear(std::uint8_t c) noexcept
{
    const float v = static_cast<float>(c) / 255.0f;
    return (v <= 0.03928f) ? (v / 12.92f) : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

float RelativeLuminance(Rgb c) noexcept
{
    return 0.2126f * SrgbChannelToLinear(c.r) +
        0.7152f * SrgbChannelToLinear(c.g) +
        0.0722f * SrgbChannelToLinear(c.b);
}

float ContrastRatio(Rgb a, Rgb b) noexcept
{
    const float la = RelativeLuminance(a);
    const float lb = RelativeLuminance(b);
    const float hi = std::max(la, lb);
    const float lo = std::min(la, lb);
    return (hi + 0.05f) / (lo + 0.05f);
}

// Preserves the skin's original color whenever it already meets minRatio; otherwise
// blends smoothly toward white or black (whichever yields higher contrast against bg).
Rgb EnsureContrast(Rgb fg, Rgb bg, float minRatio) noexcept
{
    if (ContrastRatio(fg, bg) >= minRatio)
        return fg;

    const Rgb white{ 255, 255, 255 };
    const Rgb black{ 0, 0, 0 };
    const Rgb target = (ContrastRatio(white, bg) >= ContrastRatio(black, bg)) ? white : black;

    float lo = 0.0f;
    float hi = 1.0f;
    Rgb best = target;
    for (int iter = 0; iter < 10; ++iter)
    {
        const float mid = (lo + hi) * 0.5f;
        const Rgb cand = Rgb::Lerp(fg, target, mid);
        if (ContrastRatio(cand, bg) >= minRatio)
        {
            best = cand;
            hi = mid;
        }
        else
        {
            lo = mid;
        }
    }
    return best;
}
} // namespace

Theme ThemeFromWinampSkin(const Core::WinampSkin& skin, const char* namePtr) noexcept
{
    auto toRgb = [](Core::SkinRgb c) noexcept -> Rgb { return { c.r, c.g, c.b }; };
    const Core::SkinPalette& p = skin.palette;

    Theme t = kThemes[0];
    t.name = namePtr ? namePtr : "Winamp Skin";
    t.shortTag = "WSZ";

    t.bgOuter = toRgb(p.bgOuter);
    t.chassisBg = toRgb(p.chassisBg);
    t.chassisAlt = toRgb(p.chassisAlt);
    t.bevelHi = toRgb(p.bevelHi);
    t.bevelLo = toRgb(p.bevelLo);

    t.titleBg = toRgb(p.titleBg);
    t.titleFg = toRgb(p.titleFg);
    t.titleStripe = toRgb(p.bevelHi).Scale(0.75f);

    t.btnBg = toRgb(p.btnBg);
    t.btnFg = toRgb(p.btnFg);
    t.btnActiveBg = toRgb(p.btnActiveBg);
    t.btnActiveFg = toRgb(p.btnActiveFg);

    t.textPrimary = toRgb(p.textPrimary);
    t.textMuted = toRgb(p.textMuted);
    t.textHighlight = toRgb(p.textHighlight);

    t.lcdBg = toRgb(p.lcdBg);

    if (p.hasVisColor)
    {
        t.lcdBg = toRgb(p.visColors[0]);
        t.lcdGrid = toRgb(p.visColors[1]);
        // Winamp viscolor.txt spectrum ramp is top (2) -> bottom (17).
        t.vuLow = toRgb(p.visColors[16]);
        t.vuMid = toRgb(p.visColors[10]);
        t.vuHigh = toRgb(p.visColors[5]);
        t.vuPeak = toRgb(p.visColors[23]);
        t.vuOff = Rgb::Lerp(t.lcdBg, t.lcdGrid, 0.45f);

        t.lcdFg = toRgb(p.visColors[14]);
        t.lcdFgDim = Rgb::Lerp(t.lcdBg, t.lcdFg, 0.28f);
        t.lcdAccent = toRgb(p.visColors[6]);

        t.scopeL = toRgb(p.visColors[18]);
        t.scopeR = toRgb(p.visColors[20]);
        t.trackerNote = toRgb(p.visColors[18]);
        t.trackerInst = toRgb(p.visColors[10]);
        t.trackerVol = toRgb(p.visColors[6]);
        t.trackerRowHi = Rgb::Lerp(t.lcdBg, t.chassisBg, 0.45f);
    }

    if (p.hasPledit)
    {
        t.selBg = toRgb(p.plSelectedBg);
        t.selFg = toRgb(p.plCurrent);
        t.playingFg = toRgb(p.plCurrent);
        t.pillPrimaryBg = toRgb(p.plSelectedBg);
        t.pillPrimaryFg = toRgb(p.plCurrent);
        t.pillSecondaryBg = t.btnBg;
        t.pillSecondaryFg = toRgb(p.plNormal);
        if (!p.hasVisColor)
        {
            t.lcdFg = toRgb(p.plNormal);
            t.lcdAccent = toRgb(p.plCurrent);
            t.lcdFgDim = Rgb::Lerp(t.lcdBg, t.lcdFg, 0.28f);
        }
    }
    else
    {
        t.selBg = t.btnActiveBg;
        t.selFg = t.textHighlight;
        t.playingFg = t.lcdFg;
        t.pillPrimaryBg = t.btnActiveBg;
        t.pillPrimaryFg = t.textHighlight;
        t.pillSecondaryBg = t.btnBg;
        t.pillSecondaryFg = t.textPrimary;
    }

    // Guarantee WCAG readability across all 30+ skins (light, dark, monochrome, neon)
    // for menus, modals, playlist rows, and visualizers without losing the skin's hue.
    const Rgb plBg = p.hasPledit ? toRgb(p.plNormalBg) : t.lcdBg;

    t.textPrimary = EnsureContrast(t.textPrimary, t.chassisBg, 5.5f);
    t.textMuted = EnsureContrast(t.textMuted, t.chassisBg, 3.8f);
    t.textHighlight = EnsureContrast(t.textHighlight, t.chassisBg, 7.0f);
    t.titleFg = EnsureContrast(t.titleFg, t.titleBg, 5.0f);
    t.btnFg = EnsureContrast(t.btnFg, t.btnBg, 4.5f);
    t.btnActiveFg = EnsureContrast(t.btnActiveFg, t.btnActiveBg, 4.5f);

    if (ContrastRatio(t.selBg, t.chassisBg) < 1.35f)
        t.selBg = EnsureContrast(t.selBg, t.chassisBg, 1.8f);
    t.selFg = EnsureContrast(t.selFg, t.selBg, 5.5f);
    t.playingFg = EnsureContrast(t.playingFg, plBg, 5.0f);
    t.pillPrimaryFg = EnsureContrast(t.pillPrimaryFg, t.pillPrimaryBg, 5.0f);
    t.pillSecondaryFg = EnsureContrast(t.pillSecondaryFg, t.pillSecondaryBg, 4.5f);

    // LCD text & playlist normal text must be crisp on both lcdBg and plBg.
    t.lcdFg = EnsureContrast(t.lcdFg, t.lcdBg, 5.5f);
    t.lcdFg = EnsureContrast(t.lcdFg, plBg, 5.0f);
    t.lcdFgDim = Rgb::Lerp(t.lcdBg, t.lcdFg, 0.30f);
    t.lcdAccent = EnsureContrast(t.lcdAccent, t.lcdBg, 4.8f);
    t.lcdAccent = EnsureContrast(t.lcdAccent, t.chassisBg, 4.2f);

    // Visualizers (FFT, VU, Scope, Waterfall, AdTracker) must pop clearly against lcdBg.
    t.vuLow = EnsureContrast(t.vuLow, t.lcdBg, 4.0f);
    t.vuMid = EnsureContrast(t.vuMid, t.lcdBg, 4.8f);
    t.vuHigh = EnsureContrast(t.vuHigh, t.lcdBg, 5.5f);
    t.vuPeak = EnsureContrast(t.vuPeak, t.lcdBg, 6.5f);
    t.scopeL = EnsureContrast(t.scopeL, t.lcdBg, 5.5f);
    t.scopeR = EnsureContrast(t.scopeR, t.lcdBg, 4.8f);
    t.trackerNote = EnsureContrast(t.trackerNote, t.lcdBg, 5.0f);
    t.trackerInst = EnsureContrast(t.trackerInst, t.lcdBg, 4.5f);
    t.trackerVol = EnsureContrast(t.trackerVol, t.lcdBg, 4.5f);

    return t;
}

void ApplyThemeToImGui(const Theme& theme, float uiScale)
{
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle{};
    ImGui::StyleColorsDark(&style);

    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 2.0f * uiScale;
    style.PopupRounding = 2.0f * uiScale;
    style.ScrollbarRounding = 2.0f * uiScale;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 0.0f;
    style.PopupBorderSize = 1.5f;
    style.WindowPadding = { 0.0f, 0.0f };
    style.ItemSpacing = { 8.0f * uiScale, 6.0f * uiScale };
    style.FramePadding = { 8.0f * uiScale, 5.0f * uiScale };
    style.ScrollbarSize = 14.0f * uiScale;

    style.Colors[ImGuiCol_WindowBg] = theme.bgOuter.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ChildBg] = { 0.0f, 0.0f, 0.0f, 0.0f };
    style.Colors[ImGuiCol_PopupBg] = theme.chassisBg.ToImVec4(0.98f);
    style.Colors[ImGuiCol_Border] = theme.bevelHi.ToImVec4(0.9f);
    style.Colors[ImGuiCol_Text] = theme.textPrimary.ToImVec4(1.0f);
    style.Colors[ImGuiCol_TextDisabled] = theme.textMuted.ToImVec4(1.0f);
    style.Colors[ImGuiCol_FrameBg] = theme.lcdBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_FrameBgHovered] = theme.selBg.ToImVec4(0.75f);
    style.Colors[ImGuiCol_FrameBgActive] = theme.selBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_Button] = theme.btnBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = theme.selBg.ToImVec4(0.95f);
    style.Colors[ImGuiCol_ButtonActive] = theme.btnActiveBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_Header] = theme.selBg.ToImVec4(0.95f);
    style.Colors[ImGuiCol_HeaderHovered] = theme.selBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_HeaderActive] = theme.pillPrimaryBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ScrollbarBg] = theme.lcdBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ScrollbarGrab] = theme.btnBg.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = theme.bevelHi.ToImVec4(1.0f);
    style.Colors[ImGuiCol_ScrollbarGrabActive] = theme.lcdAccent.ToImVec4(1.0f);
    style.Colors[ImGuiCol_NavHighlight] = theme.lcdAccent.ToImVec4(1.0f);
}
}
