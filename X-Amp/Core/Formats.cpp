#include "Formats.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace XAmp::Core
{
namespace
{
constexpr auto kFormats = std::to_array<FormatInfo>({
    // ===================== MODERN & HI-RES LOSSLESS =====================
    { ".flac",   "FLAC",  FormatCategory::ModernLossless, false, true },
    { ".wav",    "WAV",   FormatCategory::ModernLossless, false, true },
    { ".wave",   "WAV",   FormatCategory::ModernLossless, false, true },
    { ".w64",    "W64",   FormatCategory::ModernLossless, false, true },
    { ".aiff",   "AIFF",  FormatCategory::ModernLossless, false, true },
    { ".aif",    "AIFF",  FormatCategory::ModernLossless, false, true },
    { ".aifc",   "AIFC",  FormatCategory::ModernLossless, false, true },
    { ".alac",   "ALAC",  FormatCategory::ModernLossless, false, true },
    { ".wv",     "WV",    FormatCategory::ModernLossless, false, true },
    { ".ape",    "APE",   FormatCategory::ModernLossless, false, true },
    { ".tta",    "TTA",   FormatCategory::ModernLossless, false, true },
    { ".tak",    "TAK",   FormatCategory::ModernLossless, false, true },
    { ".shn",    "SHN",   FormatCategory::ModernLossless, false, true },
    { ".dsf",    "DSD",   FormatCategory::ModernLossless, false, true },
    { ".dff",    "DSD",   FormatCategory::ModernLossless, false, true },
    { ".caf",    "CAF",   FormatCategory::ModernLossless, false, true },
    { ".rka",    "RKA",   FormatCategory::ModernLossless, false, false },
    { ".qoa",    "QOA",   FormatCategory::ModernLossless, false, true },
    { ".ofr",    "OFR",   FormatCategory::ModernLossless, false, false },
    { ".ofs",    "OFS",   FormatCategory::ModernLossless, false, false },
    { ".wavarc", "WVARC", FormatCategory::ModernLossless, false, false },

    // ===================== MODERN & CLASSIC LOSSY =====================
    { ".mp3",  "MP3",   FormatCategory::ModernLossy, false, true },
    { ".mp2",  "MP2",   FormatCategory::ModernLossy, false, true },
    { ".mp1",  "MP1",   FormatCategory::ModernLossy, false, true },
    { ".ogg",  "OGG",   FormatCategory::ModernLossy, false, true },
    { ".oga",  "OGG",   FormatCategory::ModernLossy, false, true },
    { ".opus", "OPUS",  FormatCategory::ModernLossy, false, true },
    { ".m4a",  "M4A",   FormatCategory::ModernLossy, false, true },
    { ".m4b",  "M4B",   FormatCategory::ModernLossy, false, true },
    { ".m4p",  "M4P",   FormatCategory::ModernLossy, false, true },
    { ".aac",  "AAC",   FormatCategory::ModernLossy, false, true },
    { ".adts", "AAC",   FormatCategory::ModernLossy, false, true },
    { ".wma",  "WMA",   FormatCategory::ModernLossy, false, true },
    { ".mpc",  "MPC",   FormatCategory::ModernLossy, false, true },
    { ".mp+",  "MPC",   FormatCategory::ModernLossy, false, true },
    { ".mpp",  "MPC",   FormatCategory::ModernLossy, false, true },
    { ".ac3",  "AC3",   FormatCategory::ModernLossy, false, true },
    { ".eac3", "EAC3",  FormatCategory::ModernLossy, false, true },
    { ".dts",  "DTS",   FormatCategory::ModernLossy, false, true },
    { ".thd",  "THD",   FormatCategory::ModernLossy, false, true },
    { ".mlp",  "MLP",   FormatCategory::ModernLossy, false, true },
    { ".amr",  "AMR",   FormatCategory::ModernLossy, false, true },
    { ".awb",  "AWB",   FormatCategory::ModernLossy, false, true },
    { ".spx",  "SPX",   FormatCategory::ModernLossy, false, true },
    { ".lc3",  "LC3",   FormatCategory::ModernLossy, false, false },
    { ".ra",   "RA",    FormatCategory::ModernLossy, false, true },
    { ".rm",   "RM",    FormatCategory::ModernLossy, false, true },
    { ".oma",  "ATRAC", FormatCategory::ModernLossy, false, true },
    { ".aa",   "AA",    FormatCategory::ModernLossy, false, true },
    { ".gsm",  "GSM",   FormatCategory::ModernLossy, false, true },
    { ".mka",  "MKA",   FormatCategory::ModernLossy, false, true },

    // ===================== VIDEO CONTAINERS (FFmpeg Audio + Video) =====================
    { ".mp4",  "MP4",   FormatCategory::Video, false, true },
    { ".mkv",  "MKV",   FormatCategory::Video, false, true },
    { ".webm", "WEBM",  FormatCategory::Video, false, true },
    { ".avi",  "AVI",   FormatCategory::Video, false, true },
    { ".mov",  "MOV",   FormatCategory::Video, false, true },
    { ".wmv",  "WMV",   FormatCategory::Video, false, true },
    { ".m4v",  "M4V",   FormatCategory::Video, false, true },
    { ".flv",  "FLV",   FormatCategory::Video, false, true },
    { ".ts",   "TS",    FormatCategory::Video, false, true },
    { ".m2ts", "M2TS",  FormatCategory::Video, false, true },
    { ".mpg",  "MPG",   FormatCategory::Video, false, true },
    { ".mpeg", "MPEG",  FormatCategory::Video, false, true },
    { ".ogv",  "OGV",   FormatCategory::Video, false, true },
    { ".asf",  "ASF",   FormatCategory::Video, false, true },
    { ".3gp",  "3GP",   FormatCategory::Video, false, true },

    // ===================== VINTAGE / LEGACY AUDIO =====================
    { ".au",   "AU",   FormatCategory::VintageAudio, false, true },
    { ".snd",  "SND",  FormatCategory::VintageAudio, false, true },
    { ".voc",  "VOC",  FormatCategory::VintageAudio, false, true },
    { ".8svx", "8SVX", FormatCategory::VintageAudio, false, true },
    { ".svx",  "8SVX", FormatCategory::VintageAudio, false, true },
    { ".iff",  "IFF",  FormatCategory::VintageAudio, false, true },
    { ".avr",  "AVR",  FormatCategory::VintageAudio, false, true },
    { ".paf",  "PAF",  FormatCategory::VintageAudio, false, true },
    { ".sds",  "SDS",  FormatCategory::VintageAudio, false, false },
    { ".sbg",  "SBG",  FormatCategory::VintageAudio, false, false },

    // ===================== CLASSIC TRACKERS (M3 native libs) =====================
    { ".mod",  "MOD",  FormatCategory::Tracker, true,  false },
    { ".xm",   "XM",   FormatCategory::Tracker, true,  false },
    { ".s3m",  "S3M",  FormatCategory::Tracker, true,  false },
    { ".it",   "IT",   FormatCategory::Tracker, true,  false },
    { ".mptm", "MPTM", FormatCategory::Tracker, true,  false },
    { ".stm",  "STM",  FormatCategory::Tracker, true,  false },
    { ".mtm",  "MTM",  FormatCategory::Tracker, true,  false },
    { ".669",  "669",  FormatCategory::Tracker, false, false },
    { ".med",  "MED",  FormatCategory::Tracker, true,  false },
    { ".mmd0", "MED",  FormatCategory::Tracker, true,  false },
    { ".mmd1", "MED",  FormatCategory::Tracker, true,  false },
    { ".mmd2", "MED",  FormatCategory::Tracker, true,  false },
    { ".mmd3", "MED",  FormatCategory::Tracker, true,  false },
    { ".okt",  "OKT",  FormatCategory::Tracker, false, false },
    { ".far",  "FAR",  FormatCategory::Tracker, false, false },
    { ".ult",  "ULT",  FormatCategory::Tracker, false, false },
    { ".amf",  "AMF",  FormatCategory::Tracker, false, false },
    { ".ams",  "AMS",  FormatCategory::Tracker, false, false },
    { ".dsm",  "DSM",  FormatCategory::Tracker, false, false },
    { ".gdm",  "GDM",  FormatCategory::Tracker, false, false },
    { ".umx",  "UMX",  FormatCategory::Tracker, true,  false },
    { ".ptm",  "PTM",  FormatCategory::Tracker, false, false },
    { ".psm",  "PSM",  FormatCategory::Tracker, true,  false },
    { ".j2b",  "J2B",  FormatCategory::Tracker, true,  false },
    { ".dbm",  "DBM",  FormatCategory::Tracker, false, false },
    { ".digi", "DIGI", FormatCategory::Tracker, false, false },
    { ".dtm",  "DTM",  FormatCategory::Tracker, false, false },
    { ".dmf",  "DMF",  FormatCategory::Tracker, false, false },
    { ".mdl",  "MDL",  FormatCategory::Tracker, false, false },
    { ".mo3",  "MO3",  FormatCategory::Tracker, true,  false },
    { ".mt2",  "MT2",  FormatCategory::Tracker, false, false },
    { ".plm",  "PLM",  FormatCategory::Tracker, false, false },
    { ".ppm",  "PPM",  FormatCategory::Tracker, false, false },
    { ".pt36", "PT36", FormatCategory::Tracker, false, false },
    { ".sfx",  "SFX",  FormatCategory::Tracker, false, false },
    { ".sfx2", "SFX2", FormatCategory::Tracker, false, false },
    { ".st26", "ST26", FormatCategory::Tracker, false, false },
    { ".stk",  "STK",  FormatCategory::Tracker, false, false },
    { ".stp",  "STP",  FormatCategory::Tracker, false, false },
    { ".wow",  "WOW",  FormatCategory::Tracker, false, false },
    { ".ice",  "ICE",  FormatCategory::Tracker, false, false },
    { ".nst",  "NST",  FormatCategory::Tracker, false, false },
    { ".m15",  "M15",  FormatCategory::Tracker, false, false },
    { ".imf",  "IMF",  FormatCategory::Tracker, false, false },
    { ".s3z",  "S3Z",  FormatCategory::Tracker, false, false },
    { ".xmz",  "XMZ",  FormatCategory::Tracker, false, false },
    { ".itz",  "ITZ",  FormatCategory::Tracker, false, false },
    { ".mdz",  "MDZ",  FormatCategory::Tracker, false, false },

    // ===================== CONSOLE CHIPTUNES (M3) =====================
    { ".nsf",  "NES",   FormatCategory::ConsoleGme, true,  false },
    { ".nsfe", "NES",   FormatCategory::ConsoleGme, true,  false },
    { ".spc",  "SNES",  FormatCategory::ConsoleGme, false, false },
    { ".gbs",  "GB",    FormatCategory::ConsoleGme, true,  false },
    { ".vgm",  "VGM",   FormatCategory::ConsoleGme, false, false },
    { ".vgz",  "VGZ",   FormatCategory::ConsoleGme, false, false },
    { ".gym",  "MD",    FormatCategory::ConsoleGme, false, false },
    { ".hes",  "PCE",   FormatCategory::ConsoleGme, true,  false },
    { ".kss",  "MSX",   FormatCategory::ConsoleGme, true,  false },
    { ".ay",   "ZX",    FormatCategory::ConsoleGme, true,  false },
    { ".sap",  "ATARI", FormatCategory::ConsoleGme, true,  false },

    // ===================== CONSOLE STREAMED AUDIO =====================
    { ".xa",    "PS1",   FormatCategory::ConsoleStream, true,  true },
    { ".str",   "PS1",   FormatCategory::ConsoleStream, true,  true },
    { ".vag",   "PSX",   FormatCategory::ConsoleStream, false, true },
    { ".vb",    "PS1",   FormatCategory::ConsoleStream, false, false },
    { ".spu",   "PS1",   FormatCategory::ConsoleStream, false, false },
    { ".svag",  "PS2",   FormatCategory::ConsoleStream, false, true },
    { ".ads",   "PS2",   FormatCategory::ConsoleStream, false, true },
    { ".ss2",   "PS2",   FormatCategory::ConsoleStream, false, true },
    { ".vpk",   "PS2",   FormatCategory::ConsoleStream, false, true },
    { ".mtaf",  "PS2",   FormatCategory::ConsoleStream, false, true },
    { ".msf",   "PS3",   FormatCategory::ConsoleStream, false, true },
    { ".xvag",  "PS3",   FormatCategory::ConsoleStream, false, true },
    { ".at3",   "PSP",   FormatCategory::ConsoleStream, false, true },
    { ".at9",   "VITA",  FormatCategory::ConsoleStream, false, false },
    { ".brstm", "WII",   FormatCategory::ConsoleStream, false, true },
    { ".bfstm", "WIIU",  FormatCategory::ConsoleStream, false, true },
    { ".bcstm", "3DS",   FormatCategory::ConsoleStream, false, true },
    { ".bwstm", "NSW",   FormatCategory::ConsoleStream, false, false },
    { ".bwav",  "NSW",   FormatCategory::ConsoleStream, false, false },
    { ".dsp",   "GCN",   FormatCategory::ConsoleStream, false, false },
    { ".hps",   "GCN",   FormatCategory::ConsoleStream, false, false },
    { ".ast",   "GCN",   FormatCategory::ConsoleStream, false, true },
    { ".rsd",   "GCN",   FormatCategory::ConsoleStream, false, true },
    { ".idsp",  "GCN",   FormatCategory::ConsoleStream, false, false },
    { ".rwav",  "WII",   FormatCategory::ConsoleStream, false, false },
    { ".cwav",  "3DS",   FormatCategory::ConsoleStream, false, false },
    { ".fwav",  "WIIU",  FormatCategory::ConsoleStream, false, false },
    { ".mca",   "3DS",   FormatCategory::ConsoleStream, false, false },
    { ".adx",   "ADX",   FormatCategory::ConsoleStream, false, true },
    { ".ahx",   "AHX",   FormatCategory::ConsoleStream, false, false },
    { ".aix",   "CRI",   FormatCategory::ConsoleStream, true,  true },
    { ".dcstr", "DC",    FormatCategory::ConsoleStream, false, true },
    { ".fsb",   "FSB",   FormatCategory::ConsoleStream, true,  true },
    { ".bank",  "FMOD",  FormatCategory::ConsoleStream, true,  false },
    { ".wem",   "WWISE", FormatCategory::ConsoleStream, false, false },
    { ".acb",   "CRI",   FormatCategory::ConsoleStream, true,  false },
    { ".xwb",   "XBOX",  FormatCategory::ConsoleStream, true,  false },
    { ".xwma",  "XBOX",  FormatCategory::ConsoleStream, false, true },
    { ".binka", "BINK",  FormatCategory::ConsoleStream, false, true },
    { ".genh",  "GENH",  FormatCategory::ConsoleStream, false, true },
    { ".ace",   "GAME",  FormatCategory::ConsoleStream, false, false },

    // ===================== CONSOLE CPU-EMULATED RIPS (M3) =====================
    { ".psf",      "PS1",  FormatCategory::ConsoleEmu, false, false },
    { ".minipsf",  "PS1",  FormatCategory::ConsoleEmu, false, false },
    { ".psf1",     "PS1",  FormatCategory::ConsoleEmu, false, false },
    { ".psf2",     "PS2",  FormatCategory::ConsoleEmu, false, false },
    { ".minipsf2", "PS2",  FormatCategory::ConsoleEmu, false, false },
    { ".usf",      "N64",  FormatCategory::ConsoleEmu, false, false },
    { ".miniusf",  "N64",  FormatCategory::ConsoleEmu, false, false },
    { ".gsf",      "GBA",  FormatCategory::ConsoleEmu, false, false },
    { ".minigsf",  "GBA",  FormatCategory::ConsoleEmu, false, false },
    { ".2sf",      "NDS",  FormatCategory::ConsoleEmu, false, false },
    { ".mini2sf",  "NDS",  FormatCategory::ConsoleEmu, false, false },
    { ".ssf",      "SAT",  FormatCategory::ConsoleEmu, false, false },
    { ".minissf",  "SAT",  FormatCategory::ConsoleEmu, false, false },
    { ".minidsf",  "DC",   FormatCategory::ConsoleEmu, false, false },
    { ".qsf",      "CPS",  FormatCategory::ConsoleEmu, false, false },
    { ".miniqsf",  "CPS",  FormatCategory::ConsoleEmu, false, false },
    { ".rsn",      "SNES", FormatCategory::ConsoleEmu, true,  false },
    { ".gbr",      "GB",   FormatCategory::ConsoleEmu, true,  false },
    { ".sgc",      "SMS",  FormatCategory::ConsoleEmu, true,  false },

    // ===================== RETRO COMPUTERS (M3) =====================
    { ".sid",  "C64",   FormatCategory::RetroC64,   true,  false },
    { ".psid", "C64",   FormatCategory::RetroC64,   true,  false },
    { ".rsid", "C64",   FormatCategory::RetroC64,   true,  false },
    { ".rad",  "RAD",   FormatCategory::RetroAdlib, false, false },
    { ".a2m",  "A2M",   FormatCategory::RetroAdlib, false, false },
    { ".dro",  "OPL",   FormatCategory::RetroAdlib, false, false },
    { ".hsc",  "OPL",   FormatCategory::RetroAdlib, false, false },
    { ".d00",  "OPL",   FormatCategory::RetroAdlib, false, false },
    { ".cmf",  "CMF",   FormatCategory::RetroAdlib, false, false },
    { ".rol",  "ROL",   FormatCategory::RetroAdlib, false, false },
    { ".laa",  "OPL",   FormatCategory::RetroAdlib, false, false },
    { ".amd",  "AMD",   FormatCategory::RetroAdlib, false, false },
    { ".cff",  "CFF",   FormatCategory::RetroAdlib, false, false },
    { ".sat",  "OPL",   FormatCategory::RetroAdlib, false, false },
    { ".sa2",  "SA2",   FormatCategory::RetroAdlib, false, false },
    { ".lds",  "LDS",   FormatCategory::RetroAdlib, false, false },
    { ".rix",  "RIX",   FormatCategory::RetroAdlib, false, false },
    { ".hvl",  "AMIGA", FormatCategory::ConsoleEmu, false, false },
    { ".tfmx", "AMIGA", FormatCategory::ConsoleEmu, false, false },
    { ".ym",   "ST",    FormatCategory::ConsoleEmu, false, false },
    { ".sndh", "ST",    FormatCategory::ConsoleEmu, true,  false },
    { ".pt3",  "ZX",    FormatCategory::ConsoleEmu, false, false },
    { ".vtx",  "ZX",    FormatCategory::ConsoleEmu, false, false },
    { ".stc",  "ZX",    FormatCategory::ConsoleEmu, false, false },

    // ===================== MIDI (M3 built-in synth) =====================
    { ".mid",  "MIDI", FormatCategory::Midi, false, false },
    { ".midi", "MIDI", FormatCategory::Midi, false, false },
    { ".rmi",  "MIDI", FormatCategory::Midi, false, false },
    { ".kar",  "MIDI", FormatCategory::Midi, false, false },
});

std::string_view ExtractExtension(std::string_view pathOrName) noexcept
{
    const std::size_t slash = pathOrName.find_last_of("/\\");
    const std::string_view base = slash == std::string_view::npos
        ? pathOrName
        : pathOrName.substr(slash + 1);
    const std::size_t dot = base.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= base.size())
        return {};
    return base.substr(dot);
}

bool EqualsIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb))
            return false;
    }
    return true;
}
}

std::span<const FormatInfo> AllFormats() noexcept
{
    return kFormats;
}

std::optional<FormatInfo> LookupFormat(std::string_view pathOrName) noexcept
{
    const std::string_view ext = ExtractExtension(pathOrName);
    if (ext.empty())
        return std::nullopt;
    for (const FormatInfo& info : kFormats)
    {
        if (EqualsIgnoreCaseAscii(ext, info.ext))
            return info;
    }
    return std::nullopt;
}

bool IsKnownFormat(std::string_view pathOrName) noexcept
{
    return LookupFormat(pathOrName).has_value();
}

bool IsDecodableFormat(std::string_view pathOrName) noexcept
{
    const auto info = LookupFormat(pathOrName);
    return info.has_value() && info->availableInM1;
}

bool IsVideoFormat(std::string_view pathOrName) noexcept
{
    const auto info = LookupFormat(pathOrName);
    return info.has_value() && info->category == FormatCategory::Video;
}

std::string BadgeForFormat(std::string_view pathOrName)
{
    if (const auto info = LookupFormat(pathOrName))
        return std::string(info->badge);

    const std::string_view ext = ExtractExtension(pathOrName);
    if (ext.size() > 1)
    {
        const std::size_t len = std::min<std::size_t>(ext.size() - 1, 5);
        std::string out(ext.substr(1, len));
        for (char& c : out)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return out;
    }
    return "AUD";
}

const char* CategoryLabel(FormatCategory category) noexcept
{
    switch (category)
    {
    case FormatCategory::ModernLossless: return "Lossless";
    case FormatCategory::ModernLossy:    return "Lossy";
    case FormatCategory::VintageAudio:   return "Vintage";
    case FormatCategory::Tracker:        return "Tracker";
    case FormatCategory::ConsoleGme:     return "Console Chip";
    case FormatCategory::ConsoleStream:  return "Console Stream";
    case FormatCategory::ConsoleEmu:     return "Console Emu";
    case FormatCategory::RetroAdlib:     return "AdLib / OPL";
    case FormatCategory::RetroC64:       return "C64 SID";
    case FormatCategory::Midi:           return "MIDI";
    case FormatCategory::Video:          return "Video";
    }
    return "Audio";
}
}
