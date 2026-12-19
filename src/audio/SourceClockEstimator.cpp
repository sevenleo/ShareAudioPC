#include "audio/SourceClockEstimator.h"
#include "app/Config.h"
#include <algorithm>
#include <cmath>

namespace shareaudio {

double SourceClockEstimator::observe(std::uint64_t frames, Clock::time_point now)
{
    if (!anchor_frames_ || frames < *anchor_frames_ || now < anchor_time_) {
        anchor_frames_ = frames;
        anchor_time_ = now;
        return ratio_;
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - anchor_time_).count();
    if (elapsed >= 3000000000LL) {
        const double expected = static_cast<double>(elapsed) * Defaults::sample_rate / 1000000000.0;
        const double count = static_cast<double>(frames - *anchor_frames_);
        if (elapsed <= 10000000000LL && count > 0 && std::abs(count - expected) < Defaults::sample_rate / 10.0) {
            const auto observed = std::clamp(count / expected, 0.995, 1.005);
            ratio_ = std::clamp(ratio_ + (observed - ratio_) * 0.25, 0.995, 1.005);
        }
        anchor_frames_ = frames;
        anchor_time_ = now;
    }
    return ratio_;
}

} // namespace shareaudio
