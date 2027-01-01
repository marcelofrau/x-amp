#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace XAmp::Visuals::Pulsr
{
// One thing the script asked of the graphics card, kept until the thread that owns it gets there.
struct Order
{
    enum class Kind : std::uint8_t { Make, Data, Submit };
    Kind kind = Kind::Make;
    std::uint32_t id = 0;
    std::string what;
    std::string text;
    std::uint32_t at = 0;
    std::uint32_t pitch = 0;
    std::vector<std::uint8_t> bytes;
    std::vector<double> numbers;
};

// pulsrweb's own code, running one of its looks on a thread of its own. Nothing here touches the
// graphics card: what the code asks of one is handed over as orders, a picture's worth at a time.
class Script
{
public:
    Script(std::string look, int width, int height);
    // Does not wait: a script in the middle of something ends by itself.
    ~Script();
    Script(const Script&) = delete;
    Script& operator=(const Script&) = delete;

    void Push(const float* left, const float* right, std::size_t count);
    // Asks for the next picture. If the last one is still being made, its time is added to the next one's.
    void Ask(int width, int height, float deltaSeconds);
    // The orders that are ready, in order. With `wait`, first lets the script finish what it was asked.
    [[nodiscard]] std::deque<Order> Take(bool wait);
    // What went wrong, if the script gave up.
    [[nodiscard]] std::string Error() const;

private:
    struct Shared;
    std::shared_ptr<Shared> m_shared;
};
}
