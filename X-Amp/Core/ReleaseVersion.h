#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace XAmp::Core
{
// Release tags use vMAJOR.MINOR.PATCH.BUILD, optionally followed by -beta.
// The suffix is informational: installed packages carry only numeric versions.
inline std::optional<std::array<std::uint32_t, 4>> ParseReleaseVersion(std::string_view tag)
{
    if (!tag.empty() && tag.front() == 'v')
        tag.remove_prefix(1);
    std::array<std::uint32_t, 4> result{};
    for (std::size_t part = 0; part < result.size(); ++part)
    {
        std::size_t n = 0;
        while (n < tag.size() && tag[n] >= '0' && tag[n] <= '9')
        {
            result[part] = result[part] * 10 + static_cast<unsigned>(tag[n] - '0');
            if (result[part] > 65535)
                return std::nullopt;
            ++n;
        }
        if (n == 0)
            return std::nullopt;
        tag.remove_prefix(n);
        if (part != 3)
        {
            if (tag.empty() || tag.front() != '.')
                return std::nullopt;
            tag.remove_prefix(1);
        }
    }
    if (!tag.empty())
    {
        if (tag.front() != '-' || tag.size() == 1 || tag.size() > 33)
            return std::nullopt;
        tag.remove_prefix(1);
        for (const char c : tag)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '.' || c == '-'))
                return std::nullopt;
    }
    return result;
}
}
