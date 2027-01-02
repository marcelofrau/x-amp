#pragma once

#include <algorithm>

namespace XAmp::Core
{
class FirstRunAutoplay
{
public:
    void Start() noexcept { m_remaining = 2.0f; }
    void Cancel() noexcept { m_remaining = 0.0f; }

    [[nodiscard]] bool Advance(float deltaSeconds) noexcept
    {
        if (m_remaining <= 0.0f)
            return false;
        m_remaining -= std::max(0.0f, deltaSeconds);
        if (m_remaining > 0.0f)
            return false;
        m_remaining = 0.0f;
        return true;
    }

private:
    float m_remaining = 0.0f;
};
}
