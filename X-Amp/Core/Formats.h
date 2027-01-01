#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace XAmp::Core
{
enum class FormatCategory : std::uint8_t
{
    ModernLossless,
    ModernLossy,
    VintageAudio,
    Tracker,
    ConsoleGme,
    ConsoleStream,
    ConsoleEmu,
    RetroAdlib,
    RetroC64,
    Midi,
    Video,
};

struct FormatInfo
{
    std::string_view ext;
    std::string_view badge;
    FormatCategory category;
    bool supportsSubsong = false;
    bool availableInM1 = false;
};

[[nodiscard]] std::span<const FormatInfo> AllFormats() noexcept;
[[nodiscard]] std::optional<FormatInfo> LookupFormat(std::string_view pathOrName) noexcept;
[[nodiscard]] bool IsKnownFormat(std::string_view pathOrName) noexcept;
[[nodiscard]] bool IsDecodableFormat(std::string_view pathOrName) noexcept;
[[nodiscard]] bool IsVideoFormat(std::string_view pathOrName) noexcept;
[[nodiscard]] std::string BadgeForFormat(std::string_view pathOrName);
[[nodiscard]] const char* CategoryLabel(FormatCategory category) noexcept;
}
