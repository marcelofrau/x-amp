#include "DemoSynth.h"

#include <algorithm>
#include <cmath>

namespace XAmp::Core::Synth
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

constexpr auto kDemoSongs = std::to_array<DemoSong>({
    // ===================== RAD / SYNTHWAVE FM (4 TRACKS) =====================
    {
        "Neon Highway (RAD FM)",
        "X-Amp RAD Synth",
        "RAD",
        SynthStyle::RadFm,
        128,
        105.0,
        { 45, 41, 48, 43 },
        {{ { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } }},
        { 69, 0, 72, 0, 76, 0, 72, 74, 76, 0, 79, 0, 76, 74, 72, 0 },
        { 72, 0, 76, 79, 81, 0, 79, 76, 74, 0, 72, 0, 71, 0, 67, 0 },
        { 81, 0, 79, 76, 72, 0, 74, 76, 79, 0, 76, 74, 72, 71, 69, 0 },
        0, 0, 1.45f, 0.30f, 0, 3.0f,
        { "KCK", "SNR", "HAT", "BAS", "BRS", "LED", "ARP", "PAD" }
    },
    {
        "Outrun Sunset (RAD FM)",
        "X-Amp RAD Synth",
        "RAD",
        SynthStyle::RadFm,
        118,
        112.0,
        { 41, 43, 45, 48 },
        {{ { 53, 57, 64 }, { 55, 59, 62 }, { 57, 60, 64 }, { 60, 64, 67 } }},
        { 72, 0, 0, 76, 0, 79, 0, 76, 74, 0, 72, 0, 69, 0, 72, 0 },
        { 76, 0, 79, 0, 81, 0, 79, 76, 74, 0, 76, 72, 71, 0, 67, 0 },
        { 84, 0, 81, 0, 79, 0, 76, 74, 72, 0, 74, 0, 76, 0, 0, 0 },
        2, 0, 1.10f, 0.15f, 1, 2.0f,
        { "KCK", "SNR", "HAT", "SUB", "SYN", "SOL", "SHM", "PAD" }
    },
    {
        "Laser Grid 1989 (RAD FM)",
        "X-Amp RAD Synth",
        "RAD",
        SynthStyle::RadFm,
        132,
        102.0,
        { 38, 38, 46, 45 },
        {{ { 50, 53, 57 }, { 50, 57, 62 }, { 58, 62, 65 }, { 57, 61, 64 } }},
        { 62, 0, 65, 69, 74, 0, 73, 0, 74, 0, 77, 76, 74, 0, 69, 0 },
        { 77, 0, 76, 74, 70, 0, 69, 65, 67, 0, 69, 70, 73, 0, 69, 0 },
        { 74, 77, 81, 0, 79, 77, 76, 0, 74, 70, 69, 0, 73, 0, 74, 0 },
        0, 2, 2.15f, 0.40f, 0, 3.0f,
        { "KCK", "SNR", "HAT", "GRT", "STB", "LSR", "SEQ", "DRN" }
    },
    {
        "Turbo Drift (RAD FM)",
        "X-Amp RAD Synth",
        "RAD",
        SynthStyle::RadFm,
        136,
        98.0,
        { 40, 48, 43, 45 },
        {{ { 52, 55, 59 }, { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 } }},
        { 71, 0, 76, 0, 79, 76, 74, 71, 72, 0, 76, 0, 79, 0, 81, 0 },
        { 83, 0, 79, 76, 74, 0, 71, 0, 72, 74, 76, 79, 78, 0, 76, 0 },
        { 76, 79, 83, 86, 83, 0, 79, 76, 79, 81, 83, 0, 76, 0, 0, 0 },
        0, 0, 1.85f, 0.35f, 2, 2.0f,
        { "KCK", "SNR", "HAT", "TRB", "BRS", "GTL", "ARP", "STR" }
    },

    // ===================== ADLIB / OPL2 DOS TRACKER (4 TRACKS) =====================
    {
        "AdLib Midnight (OPL2)",
        "X-Amp AdTracker",
        "A2M",
        SynthStyle::AdlibOpl2,
        114,
        115.0,
        { 38, 46, 43, 45 },
        {{ { 62, 65, 69 }, { 58, 62, 65 }, { 55, 58, 62 }, { 57, 61, 64 } }},
        { 74, 0, 0, 77, 0, 76, 74, 0, 72, 0, 69, 0, 70, 0, 69, 0 },
        { 77, 0, 76, 74, 72, 0, 70, 0, 69, 0, 72, 74, 73, 0, 69, 0 },
        { 81, 0, 77, 0, 76, 74, 72, 0, 70, 0, 69, 67, 69, 0, 74, 0 },
        1, 1, 1.25f, 0.08f, 1, 2.0f,
        { "BD ", "SD ", "HH ", "FMb", "EP1", "OPL", "BEL", "PAD" }
    },
    {
        "SoundBlaster Lounge (A2M)",
        "X-Amp AdTracker",
        "A2M",
        SynthStyle::AdlibOpl2,
        104,
        118.0,
        { 48, 45, 38, 43 },
        {{ { 60, 64, 71 }, { 57, 60, 67 }, { 62, 65, 72 }, { 55, 59, 65 } }},
        { 76, 0, 74, 72, 0, 71, 67, 0, 69, 0, 72, 0, 74, 0, 72, 0 },
        { 79, 0, 76, 0, 74, 72, 71, 0, 72, 0, 74, 76, 79, 0, 74, 0 },
        { 83, 0, 79, 76, 74, 0, 72, 71, 69, 0, 71, 72, 74, 0, 76, 0 },
        1, 1, 0.90f, 0.05f, 1, 2.0f,
        { "BD ", "RIM", "SWG", "SLP", "RHD", "SAX", "VIB", "WMP" }
    },
    {
        "Dungeon of OPL2 (A2M)",
        "X-Amp AdTracker",
        "A2M",
        SynthStyle::AdlibOpl2,
        122,
        110.0,
        { 45, 44, 48, 40 },
        {{ { 57, 60, 64 }, { 56, 59, 64 }, { 60, 64, 67 }, { 52, 56, 59 } }},
        { 69, 72, 76, 72, 71, 68, 71, 76, 72, 76, 79, 76, 74, 71, 68, 0 },
        { 81, 0, 79, 76, 74, 0, 72, 71, 69, 71, 72, 74, 76, 0, 71, 0 },
        { 76, 72, 69, 72, 76, 79, 81, 79, 76, 74, 72, 71, 68, 71, 76, 0 },
        2, 1, 1.95f, 0.12f, 0, 4.0f,
        { "TMP", "SNR", "SHK", "ORG", "HRP", "FLT", "CHM", "CHR" }
    },
    {
        "CyberDOS 6.22 (A2M)",
        "X-Amp AdTracker",
        "A2M",
        SynthStyle::AdlibOpl2,
        126,
        106.0,
        { 43, 46, 48, 41 },
        {{ { 55, 58, 62 }, { 58, 62, 65 }, { 60, 63, 67 }, { 53, 57, 60 } }},
        { 67, 0, 70, 0, 74, 0, 72, 70, 72, 0, 75, 0, 74, 72, 70, 0 },
        { 79, 0, 77, 74, 72, 0, 70, 67, 69, 0, 72, 74, 77, 0, 74, 0 },
        { 74, 77, 79, 0, 82, 0, 79, 77, 75, 0, 72, 70, 74, 0, 67, 0 },
        1, 0, 1.65f, 0.20f, 0, 3.0f,
        { "BD ", "CLP", "HAT", "FNK", "CLV", "FM2", "ARP", "SYS" }
    },

    // ===================== FASTTRACKER II / MOD CHIPTUNE (4 TRACKS) =====================
    {
        "Keygen Cascade (FT2)",
        "X-Amp Chiptune",
        "XM",
        SynthStyle::Ft2Chip,
        142,
        94.0,
        { 40, 48, 50, 47 },
        {{ { 64, 67, 71 }, { 60, 64, 67 }, { 62, 66, 69 }, { 59, 63, 66 } }},
        { 76, 79, 83, 79, 76, 74, 71, 74, 76, 79, 83, 86, 83, 79, 76, 0 },
        { 83, 0, 81, 79, 78, 0, 76, 74, 76, 79, 81, 83, 88, 0, 83, 0 },
        { 88, 86, 83, 79, 81, 79, 76, 74, 76, 78, 79, 83, 86, 83, 79, 0 },
        0, 0, 1.35f, 0.72f, 2, 2.0f,
        { "KCK", "SNR", "NOI", "TRI", "SQ1", "PUL", "ARP", "SUB" }
    },
    {
        "Cracktro Starlight (XM)",
        "X-Amp Chiptune",
        "XM",
        SynthStyle::Ft2Chip,
        148,
        92.0,
        { 48, 43, 45, 41 },
        {{ { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 }, { 53, 57, 60 } }},
        { 72, 76, 79, 84, 79, 76, 74, 79, 76, 72, 69, 72, 76, 74, 72, 0 },
        { 84, 0, 83, 79, 81, 0, 79, 76, 77, 76, 74, 72, 74, 76, 79, 0 },
        { 88, 84, 79, 84, 86, 83, 79, 83, 84, 81, 76, 81, 77, 79, 84, 0 },
        0, 0, 1.10f, 0.85f, 2, 2.0f,
        { "KCK", "SNR", "HAT", "BAS", "CHD", "LD1", "ARP", "SHN" }
    },
    {
        "8-Bit Boss Rush (MOD)",
        "X-Amp Chiptune",
        "MOD",
        SynthStyle::Ft2Chip,
        154,
        90.0,
        { 40, 41, 43, 47 },
        {{ { 52, 55, 59 }, { 53, 57, 60 }, { 55, 59, 62 }, { 59, 63, 66 } }},
        { 76, 77, 76, 71, 76, 79, 77, 76, 74, 76, 74, 71, 75, 76, 79, 83 },
        { 88, 83, 79, 83, 86, 81, 77, 81, 83, 79, 76, 79, 87, 83, 78, 83 },
        { 76, 0, 77, 0, 79, 83, 81, 79, 77, 76, 74, 72, 71, 75, 78, 83 },
        2, 2, 2.30f, 0.80f, 2, 3.0f,
        { "DBL", "SNR", "CYM", "SHD", "PWR", "BOS", "ARP", "SUB" }
    },
    {
        "Amiga Raindrops (MOD)",
        "X-Amp Chiptune",
        "MOD",
        SynthStyle::Ft2Chip,
        112,
        116.0,
        { 45, 41, 48, 43 },
        {{ { 57, 60, 67 }, { 53, 57, 64 }, { 60, 64, 67 }, { 55, 59, 62 } }},
        { 76, 0, 0, 72, 0, 74, 0, 71, 72, 0, 0, 69, 0, 71, 0, 0 },
        { 81, 0, 79, 0, 76, 0, 72, 0, 74, 0, 76, 74, 72, 0, 71, 0 },
        { 79, 0, 76, 72, 74, 0, 71, 67, 69, 0, 72, 76, 74, 0, 72, 0 },
        3, 3, 0.85f, 0.50f, 1, 2.0f,
        { "KCK", "SNR", "SHK", "SUB", "PAD", "MLD", "DRP", "AIR" }
    },
});

float MidiToHz(std::int16_t midi) noexcept
{
    if (midi <= 0)
        return 0.0f;
    return 440.0f * std::pow(2.0f, (static_cast<float>(midi) - 69.0f) / 12.0f);
}

std::array<char, 4> MidiToNote(std::int16_t midi) noexcept
{
    if (midi <= 0)
        return { '-', '-', '-', '\0' };
    constexpr std::array<const char*, 12> kNames = {
        "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"
    };
    const int n = ((midi % 12) + 12) % 12;
    const int oct = std::clamp((midi / 12) - 1, 0, 9);
    return { kNames[static_cast<std::size_t>(n)][0],
             kNames[static_cast<std::size_t>(n)][1],
             static_cast<char>('0' + oct),
             '\0' };
}

float ScaleDecay(float decayAt44100, float sampleRate) noexcept
{
    return std::pow(decayAt44100, 44100.0f / sampleRate);
}
}

std::span<const DemoSong> DemoSongs() noexcept
{
    return kDemoSongs;
}

FmSynth::FmSynth(std::size_t songIdx, float sampleRate) noexcept
    : m_sampleRate(sampleRate)
{
    Reset(songIdx);
}

void FmSynth::Reset(std::size_t songIdx) noexcept
{
    m_songIdx = songIdx % kDemoSongs.size();
    m_sampleCursor = 0;
    m_stepIndex = 0;
    m_stepPhase = 0.0;
    m_rngState = 0x1337BEEFu;

    m_kickPhase = 0.0f;
    m_kickEnv = 0.0f;
    m_snareEnv = 0.0f;
    m_hatEnv = 0.0f;

    m_bassCPh = 0.0f;
    m_bassMPh = 0.0f;
    m_bassFreq = 55.0f;
    m_bassEnv = 0.0f;

    m_chordPh = { 0.0f, 0.0f, 0.0f };
    m_chordMPh = { 0.0f, 0.0f, 0.0f };
    m_chordFreq = { 220.0f, 261.63f, 329.63f };
    m_chordEnv = 0.0f;

    m_leadCPh = 0.0f;
    m_leadMPh = 0.0f;
    m_leadFreq = 440.0f;
    m_leadEnv = 0.0f;

    m_arpPh = 0.0f;
    m_arpFreq = 523.25f;
    m_arpEnv = 0.0f;

    m_padPh = { 0.0f, 0.0f };
    m_padFreq = { 220.0f, 330.0f };
    m_padEnv = 0.0f;

    m_snapshot = {};
    m_snapshot.valid = true;
    m_snapshot.bpm = kDemoSongs[m_songIdx].bpm;
    m_snapshot.chNames = kDemoSongs[m_songIdx].channelNames;
    TriggerStep(0);
}

void FmSynth::SeekSeconds(double sec) noexcept
{
    const DemoSong& song = kDemoSongs[m_songIdx];
    const double clamped = std::clamp(sec, 0.0, song.durationSec);
    const double bpm = static_cast<double>(song.bpm);
    const double sr = static_cast<double>(m_sampleRate);
    const double samplesPerStep = (sr * 60.0) / (bpm * 4.0);
    m_sampleCursor = static_cast<std::uint64_t>(clamped * sr);
    const double totalSteps = (clamped * sr) / samplesPerStep;
    m_stepIndex = static_cast<std::uint64_t>(totalSteps);
    m_stepPhase = (totalSteps - std::floor(totalSteps)) * samplesPerStep;
    TriggerStep(m_stepIndex);
}

float FmSynth::NextNoise() noexcept
{
    m_rngState ^= m_rngState << 13;
    m_rngState ^= m_rngState >> 17;
    m_rngState ^= m_rngState << 5;
    return (static_cast<float>(m_rngState & 0xFFFFu) / 32768.0f) - 1.0f;
}

void FmSynth::TriggerStep(std::uint64_t stepU64) noexcept
{
    const DemoSong& song = kDemoSongs[m_songIdx];
    const std::size_t step = static_cast<std::size_t>(stepU64 & 63u);
    const std::size_t pat = static_cast<std::size_t>((stepU64 >> 6) & 7u);
    const std::size_t bar = (step >> 4) & 3u;
    const std::size_t sub = step & 15u;

    const bool isIntro = (pat == 0);
    const bool isBreakdown = (pat == 4 && bar < 2);
    const std::int16_t root = song.roots[bar];
    const auto& chord = song.chords[bar];

    m_snapshot.valid = true;
    m_snapshot.bpm = song.bpm;
    m_snapshot.row = static_cast<std::uint8_t>(step);
    m_snapshot.pattern = static_cast<std::uint8_t>(pat);
    m_snapshot.chNames = song.channelNames;
    for (std::size_t c = 0; c < Dsp::kNumTrackerChannels; ++c)
    {
        m_snapshot.chNotes[c] = { '-', '-', '-', '\0' };
        m_snapshot.chInst[c] = static_cast<std::uint8_t>(c + 1);
    }

    // CH0: Kick
    if (!isBreakdown)
    {
        bool hitKick = false;
        switch (song.drumMode)
        {
        case 0: hitKick = (sub == 0 || sub == 4 || sub == 8 || sub == 12 || (bar == 3 && sub == 14)); break;
        case 1: hitKick = (sub == 0 || sub == 6 || sub == 10 || (bar == 3 && sub == 14)); break;
        case 2: hitKick = (sub == 0 || sub == 2 || sub == 4 || sub == 8 || sub == 10 || sub == 12 || sub == 14); break;
        default: hitKick = (sub == 0 || sub == 10); break;
        }
        if (hitKick && (!isIntro || sub == 0 || sub == 8))
        {
            m_kickEnv = 1.0f;
            m_kickPhase = 0.0f;
            m_snapshot.chNotes[0] = { 'C', '-', '1', '\0' };
        }
    }

    // CH1: Snare
    if (!isIntro && !isBreakdown)
    {
        const bool hitSnare = (song.drumMode == 3)
            ? (sub == 8)
            : (sub == 4 || sub == 12 || (bar == 3 && sub == 15));
        if (hitSnare)
        {
            m_snareEnv = (sub == 15) ? 0.65f : 0.95f;
            m_snapshot.chNotes[1] = { 'D', '#', '3', '\0' };
        }
    }
    else if (bar == 3 && (sub == 12 || sub == 14 || sub == 15))
    {
        m_snareEnv = 0.72f;
        m_snapshot.chNotes[1] = { 'E', '-', '3', '\0' };
    }

    // CH2: Hi-hat
    bool hitHat = false;
    switch (song.drumMode)
    {
    case 1: hitHat = (sub == 2 || sub == 6 || sub == 8 || sub == 10 || sub == 14); break;
    case 2: hitHat = true; break;
    case 3: hitHat = ((sub & 3u) == 2u); break;
    default: hitHat = ((sub & 1u) == 0u || sub == 15); break;
    }
    if (hitHat)
    {
        m_hatEnv = ((sub & 3u) == 2u) ? 0.68f : 0.34f;
        m_snapshot.chNotes[2] = { 'F', '#', '6', '\0' };
    }

    // CH3: Bass
    bool hitBass = false;
    switch (song.bassMode)
    {
    case 0: hitBass = true; break;
    case 1: hitBass = (sub == 0 || sub == 3 || sub == 6 || sub == 10 || sub == 12 || sub == 14); break;
    case 2: hitBass = (sub == 0 || sub == 2 || sub == 3 || sub == 6 || sub == 8 || sub == 10 || sub == 11 || sub == 14); break;
    default: hitBass = (sub == 0 || sub == 8); break;
    }
    if (hitBass && !isBreakdown)
    {
        const std::int16_t octJump = (song.bassMode == 0 && (sub & 1u) == 1u)
            ? 12
            : ((song.bassMode == 1 && sub == 12) ? 7 : 0);
        const std::int16_t bm = static_cast<std::int16_t>(root + octJump);
        m_bassFreq = MidiToHz(bm);
        m_bassEnv = ((sub & 3u) == 0u) ? 0.95f : 0.70f;
        m_snapshot.chNotes[3] = MidiToNote(bm);
    }

    // CH4: Chords
    bool hitChord = false;
    switch (song.style)
    {
    case SynthStyle::AdlibOpl2: hitChord = (sub == 0 || sub == 6 || sub == 10); break;
    case SynthStyle::Ft2Chip:   hitChord = (sub == 0 || sub == 4 || sub == 8 || sub == 12); break;
    case SynthStyle::RadFm:     hitChord = (sub == 0 || sub == 6 || sub == 10 || (bar == 3 && sub == 14)); break;
    }
    if (hitChord)
    {
        for (std::size_t k = 0; k < 3; ++k)
            m_chordFreq[k] = MidiToHz(chord[k]);
        m_chordEnv = 0.82f;
        m_snapshot.chNotes[4] = MidiToNote(chord[0]);
    }

    // CH5: Melody lead
    if (!isIntro)
    {
        std::int16_t leadNote = 0;
        switch (pat)
        {
        case 1:
        case 5: leadNote = song.leadA[sub]; break;
        case 2:
        case 6: leadNote = song.leadB[sub]; break;
        case 3:
        case 7: leadNote = song.leadC[sub]; break;
        case 4: leadNote = (bar >= 2) ? song.leadA[sub] : 0; break;
        default: break;
        }
        if (leadNote > 0)
        {
            const std::int16_t shiftOct = (pat == 7 && bar >= 2) ? 12 : 0;
            const std::int16_t finalM = static_cast<std::int16_t>(leadNote + shiftOct);
            m_leadFreq = MidiToHz(finalM);
            m_leadEnv = 0.94f;
            m_snapshot.chNotes[5] = MidiToNote(finalM);
        }
    }

    // CH6: Arpeggio
    const bool hitArp = (song.arpSpeed == 1) ? ((sub & 1u) == 0u) : true;
    if (hitArp)
    {
        const std::size_t arpIdx = (step + pat) % 3u;
        const std::int16_t arpOct = (song.arpSpeed == 2 && (((step / 3u) & 1u) == 1u)) ? 24 : 12;
        const std::int16_t am = static_cast<std::int16_t>(chord[arpIdx] + arpOct);
        m_arpFreq = MidiToHz(am);
        m_arpEnv = isBreakdown ? 0.72f : 0.56f;
        m_snapshot.chNotes[6] = MidiToNote(am);
    }

    // CH7: Pad
    if (sub == 0)
    {
        m_padFreq[0] = MidiToHz(static_cast<std::int16_t>(chord[0] - 12));
        m_padFreq[1] = MidiToHz(chord[2]);
        m_padEnv = (isBreakdown || isIntro) ? 0.80f : 0.62f;
        m_snapshot.chNotes[7] = MidiToNote(chord[2]);
    }
}

bool FmSynth::RenderStereo(float* outL, float* outR, std::size_t frames) noexcept
{
    const DemoSong& song = kDemoSongs[m_songIdx];
    const double sr = static_cast<double>(m_sampleRate);
    const double samplesPerStep = (sr * 60.0) / (static_cast<double>(song.bpm) * 4.0);
    const std::uint64_t maxSamples = static_cast<std::uint64_t>(song.durationSec * sr);
    const float invSr = 1.0f / m_sampleRate;

    const float kickDec = ScaleDecay(0.99932f, m_sampleRate);
    const float snareDec = ScaleDecay(0.99912f, m_sampleRate);
    const float hatDec = ScaleDecay(0.9975f, m_sampleRate);
    const float bassDec = ScaleDecay(song.bassMode == 3 ? 0.99990f : 0.99966f, m_sampleRate);
    const float chordDec = ScaleDecay(0.99978f, m_sampleRate);
    const float leadDec = ScaleDecay(0.99982f, m_sampleRate);
    const float arpDec = ScaleDecay(0.9995f, m_sampleRate);
    const float padDec = ScaleDecay(0.99993f, m_sampleRate);

    for (std::size_t i = 0; i < frames; ++i)
    {
        if (m_sampleCursor >= maxSamples)
        {
            std::fill(outL + i, outL + frames, 0.0f);
            std::fill(outR + i, outR + frames, 0.0f);
            return false;
        }

        m_stepPhase += 1.0;
        if (m_stepPhase >= samplesPerStep)
        {
            m_stepPhase -= samplesPerStep;
            ++m_stepIndex;
            TriggerStep(m_stepIndex);
        }

        const float tSec = static_cast<float>(m_sampleCursor) * invSr;

        const float kickF = 40.0f + 140.0f * m_kickEnv * m_kickEnv;
        m_kickPhase += kTwoPi * kickF * invSr;
        if (m_kickPhase > kTwoPi) m_kickPhase -= kTwoPi;
        const float kickS = std::sin(m_kickPhase) * m_kickEnv * 0.40f;
        m_kickEnv *= kickDec;

        const float noise = NextNoise();
        const float snareS = (noise * 0.65f + std::sin(m_kickPhase * 2.2f) * 0.35f) * m_snareEnv * 0.27f;
        m_snareEnv *= snareDec;

        const float hatS = noise * m_hatEnv * 0.13f;
        m_hatEnv *= hatDec;

        m_bassMPh += kTwoPi * (m_bassFreq * 2.0f) * invSr;
        m_bassCPh += kTwoPi * m_bassFreq * invSr;
        if (m_bassMPh > kTwoPi) m_bassMPh -= kTwoPi;
        if (m_bassCPh > kTwoPi) m_bassCPh -= kTwoPi;
        const float bassMod = std::sin(m_bassMPh) * (1.7f * m_bassEnv + 0.45f);
        const float bassS = std::sin(m_bassCPh + bassMod) * m_bassEnv * 0.30f;
        m_bassEnv *= bassDec;

        float chL = 0.0f;
        float chR = 0.0f;
        for (std::size_t k = 0; k < 3; ++k)
        {
            m_chordMPh[k] += kTwoPi * (m_chordFreq[k] * song.chordFmRatio) * invSr;
            m_chordPh[k] += kTwoPi * m_chordFreq[k] * invSr;
            if (m_chordMPh[k] > kTwoPi) m_chordMPh[k] -= kTwoPi;
            if (m_chordPh[k] > kTwoPi) m_chordPh[k] -= kTwoPi;
            const float s = std::sin(m_chordPh[k] + std::sin(m_chordMPh[k]) * 1.15f * m_chordEnv) * m_chordEnv * 0.085f;
            chL += s * (k == 0 ? 1.2f : (k == 1 ? 0.9f : 0.6f));
            chR += s * (k == 0 ? 0.6f : (k == 1 ? 0.9f : 1.2f));
        }
        m_chordEnv *= chordDec;

        const float vib = std::sin(tSec * 34.0f) * 0.0055f;
        const float lf = m_leadFreq * (1.0f + vib);
        m_leadMPh += kTwoPi * (lf * 2.0f) * invSr;
        m_leadCPh += kTwoPi * lf * invSr;
        if (m_leadMPh > kTwoPi) m_leadMPh -= kTwoPi;
        if (m_leadCPh > kTwoPi) m_leadCPh -= kTwoPi;
        const float fmLead = std::sin(m_leadCPh + std::sin(m_leadMPh) * song.leadFmIdx);
        const float pwmThresh = kPi * (0.45f + 0.25f * std::sin(tSec * 2.4f));
        const float pulseLead = (m_leadCPh < pwmThresh) ? 0.55f : -0.55f;
        const float pm = song.leadPulseMix;
        const float leadS = (fmLead * (1.0f - pm) + pulseLead * pm) * m_leadEnv * 0.23f;
        m_leadEnv *= leadDec;

        m_arpPh += kTwoPi * m_arpFreq * invSr;
        if (m_arpPh > kTwoPi) m_arpPh -= kTwoPi;
        const float arpRaw = (song.style == SynthStyle::AdlibOpl2)
            ? (std::sin(m_arpPh + std::sin(m_arpPh * 3.0f) * 0.9f) * 0.6f)
            : ((m_arpPh < kPi * 0.5f) ? 0.62f : -0.62f);
        const float arpS = arpRaw * m_arpEnv * 0.12f;
        m_arpEnv *= arpDec;

        m_padPh[0] += kTwoPi * m_padFreq[0] * invSr;
        m_padPh[1] += kTwoPi * (m_padFreq[1] * 1.0035f) * invSr;
        if (m_padPh[0] > kTwoPi) m_padPh[0] -= kTwoPi;
        if (m_padPh[1] > kTwoPi) m_padPh[1] -= kTwoPi;
        const float padL = std::sin(m_padPh[0]) * m_padEnv * 0.095f;
        const float padR = std::sin(m_padPh[1]) * m_padEnv * 0.095f;
        m_padEnv *= padDec;

        const float panArp = 0.5f + 0.45f * std::sin(tSec * 1.85f);
        const float mixL = kickS + snareS * 0.95f + hatS * 0.78f + bassS + chL + leadS * 0.92f + arpS * (1.0f - panArp) + padL;
        const float mixR = kickS + snareS * 1.05f + hatS * 1.22f + bassS + chR + leadS * 1.08f + arpS * panArp + padR;

        outL[i] = std::tanh(mixL * 1.15f);
        outR[i] = std::tanh(mixR * 1.15f);
        ++m_sampleCursor;
    }

    m_snapshot.chLevel = {
        m_kickEnv, m_snareEnv, m_hatEnv, m_bassEnv,
        m_chordEnv, m_leadEnv, m_arpEnv, m_padEnv
    };
    return true;
}

double FmSynth::CurrentSeconds() const noexcept
{
    return static_cast<double>(m_sampleCursor) / static_cast<double>(m_sampleRate);
}
}
