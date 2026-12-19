#include "protocol/AdaptiveUdpJitter.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace shareaudio {
namespace {
std::int32_t sequence_difference(std::uint32_t a, std::uint32_t b)
{
    return std::bit_cast<std::int32_t>(a - b);
}
}

AdaptiveUdpJitter::AdaptiveUdpJitter(AudioMode mode)
    : mode_(mode)
    , minimum_(mode == AudioMode::Fast ? std::chrono::microseconds(5333)
          : mode == AudioMode::Balanced ? std::chrono::microseconds(10667) : std::chrono::milliseconds(20))
    , maximum_(mode == AudioMode::Fast ? std::chrono::milliseconds(15)
          : mode == AudioMode::Balanced ? std::chrono::milliseconds(25) : std::chrono::milliseconds(40))
    , reorder_wait_(mode == AudioMode::Fast ? std::chrono::milliseconds(5)
          : mode == AudioMode::Balanced ? std::chrono::milliseconds(10) : std::chrono::milliseconds(20))
    , latency_limit_(mode == AudioMode::Fast ? std::chrono::milliseconds(25)
          : mode == AudioMode::Balanced ? std::chrono::milliseconds(40) : std::chrono::milliseconds(60))
    , target_(minimum_)
    , frame_count_(mode == AudioMode::Efficient ? 960 : 256)
{
}

void AdaptiveUdpJitter::reset_timeline(std::uint32_t sequence, std::uint32_t timestamp, Clock::time_point now)
{
    dropped_ += packets_.size();
    packets_.clear();
    expected_ = sequence;
    expected_timestamp_ = timestamp;
    deadline_ = now + target_;
}

void AdaptiveUdpJitter::push(UdpAudioPacket packet, Clock::time_point now)
{
    if (!expected_) {
        reset_timeline(packet.sequence, packet.timestamp, now);
    } else {
        const auto difference = sequence_difference(packet.sequence, *expected_);
        if (difference < 0 || packets_.contains(packet.sequence)) {
            ++dropped_;
            return;
        }
        const auto ahead_frames = packet.timestamp - expected_timestamp_;
        if (ahead_frames >= 0x80000000U) {
            ++dropped_;
            return;
        }
        const auto maximum_frames = static_cast<std::uint64_t>(latency_limit_.count()) * Defaults::sample_rate / 1000000000ULL;
        if (difference >= 64 || ahead_frames > maximum_frames ||
            (packets_.empty() && now - deadline_ > latency_limit_)) {
            reset_timeline(packet.sequence, packet.timestamp, now);
        }
    }

    if (!latest_sequence_) {
        latest_sequence_ = packet.sequence;
        last_timestamp_ = anchor_timestamp_ = packet.timestamp;
        last_arrival_ = anchor_time_ = now;
    } else if (sequence_difference(packet.sequence, *latest_sequence_) > 0) {
        const auto source_frames = packet.timestamp - last_timestamp_;
        const auto arrived = std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_arrival_).count();
        const auto source_ns = static_cast<std::int64_t>(source_frames) * 1000000000LL / Defaults::sample_rate;
        if (source_frames <= Defaults::sample_rate * 2U && arrived >= 0 && arrived < 2000000000LL) {
            const double deviation = std::abs(static_cast<double>(arrived - source_ns));
            jitter_ns_ += (deviation - jitter_ns_) / 16.0;
            const auto desired = std::clamp(minimum_ + std::chrono::nanoseconds(static_cast<std::int64_t>(4 * jitter_ns_)),
                                            minimum_, maximum_);
            const auto delta = std::clamp(desired - target_, std::chrono::nanoseconds(-100000), std::chrono::nanoseconds(1000000));
            target_ += delta;
            deadline_ += delta;
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - anchor_time_).count();
        const auto source_since_anchor = packet.timestamp - anchor_timestamp_;
        if (elapsed >= 3000000000LL) {
            const double expected_frames = static_cast<double>(elapsed) * Defaults::sample_rate / 1000000000.0;
            if (elapsed <= 10000000000LL && std::abs(static_cast<double>(source_since_anchor) - expected_frames) < Defaults::sample_rate / 10.0) {
                const double observed = std::clamp(static_cast<double>(source_since_anchor) / expected_frames, 0.995, 1.005);
                clock_ratio_ = std::clamp(clock_ratio_ + (observed - clock_ratio_) * 0.25, 0.995, 1.005);
            }
            anchor_time_ = now;
            anchor_timestamp_ = packet.timestamp;
        }
        latest_sequence_ = packet.sequence;
        last_timestamp_ = packet.timestamp;
        last_arrival_ = now;
    }
    packets_.emplace(packet.sequence, std::move(packet));
}

std::optional<UdpPlayoutFrame> AdaptiveUdpJitter::pop(Clock::time_point now)
{
    if (!expected_ || packets_.empty() || now < deadline_) return std::nullopt;
    if (now - deadline_ > latency_limit_) {
        auto newest = packets_.begin();
        for (auto it = packets_.begin(); it != packets_.end(); ++it) {
            if (sequence_difference(it->first, newest->first) > 0) newest = it;
        }
        UdpAudioPacket packet = std::move(newest->second);
        dropped_ += packets_.size() - 1;
        packets_.clear();
        expected_ = packet.sequence;
        expected_timestamp_ = packet.timestamp;
        deadline_ = now;
        packets_.emplace(packet.sequence, std::move(packet));
    }
    auto found = packets_.find(*expected_);
    UdpPlayoutFrame frame;
    if (found == packets_.end()) {
        if (now < deadline_ + reorder_wait_) return std::nullopt;
        frame.frames = frame_count_;
        frame.concealed = true;
        ++concealed_;
    } else {
        frame.frames = found->second.frame_count;
        expected_timestamp_ = found->second.timestamp;
        frame_count_ = frame.frames;
        frame.payload = std::move(found->second.payload);
        packets_.erase(found);
    }
    ++*expected_;
    expected_timestamp_ += frame.frames;
    deadline_ += std::chrono::nanoseconds(static_cast<std::int64_t>(
        static_cast<double>(frame.frames) * 1000000000.0 / (Defaults::sample_rate * clock_ratio_)));
    return frame;
}

} // namespace shareaudio
