#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace shareaudio {

class PcmTransition {
public:
    static constexpr std::size_t ramp_frames = 96;
    void apply(std::span<std::uint8_t> pcm);
    void observe(std::span<const std::uint8_t> pcm);
    [[nodiscard]] bool fading_in() const { return fade_remaining_ != 0; }
    std::vector<std::uint8_t> conceal(std::size_t frames);
    void reset();

private:
    std::array<std::int32_t, 2> last_ {};
    std::size_t fade_remaining_ {};
};

} // namespace shareaudio
