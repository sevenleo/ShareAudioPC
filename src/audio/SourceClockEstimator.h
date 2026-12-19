#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace shareaudio {

class SourceClockEstimator {
public:
    using Clock = std::chrono::steady_clock;
    double observe(std::uint64_t frames, Clock::time_point now);
    [[nodiscard]] double ratio() const { return ratio_; }

private:
    std::optional<std::uint64_t> anchor_frames_;
    Clock::time_point anchor_time_ {};
    double ratio_ { 1.0 };
};

} // namespace shareaudio
