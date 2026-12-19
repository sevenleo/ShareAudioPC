#pragma once

#include "protocol/Protocol.h"
#include <chrono>
#include <optional>
#include <unordered_map>

namespace shareaudio {

struct UdpPlayoutFrame {
    std::vector<std::uint8_t> payload;
    std::uint16_t frames {};
    bool concealed {};
};

class AdaptiveUdpJitter {
public:
    using Clock = std::chrono::steady_clock;
    explicit AdaptiveUdpJitter(AudioMode mode);
    void push(UdpAudioPacket packet, Clock::time_point now);
    std::optional<UdpPlayoutFrame> pop(Clock::time_point now);
    [[nodiscard]] double clock_ratio() const { return clock_ratio_; }
    [[nodiscard]] std::chrono::nanoseconds target_delay() const { return target_; }
    [[nodiscard]] std::size_t pending_packets() const { return packets_.size(); }
    [[nodiscard]] std::size_t dropped_packets() const { return dropped_; }
    [[nodiscard]] std::size_t concealed_packets() const { return concealed_; }

private:
    void reset_timeline(std::uint32_t sequence, std::uint32_t timestamp, Clock::time_point now);
    AudioMode mode_;
    std::unordered_map<std::uint32_t, UdpAudioPacket> packets_;
    std::optional<std::uint32_t> expected_;
    std::optional<std::uint32_t> latest_sequence_;
    Clock::time_point deadline_ {};
    Clock::time_point last_arrival_ {};
    Clock::time_point anchor_time_ {};
    std::uint32_t last_timestamp_ {};
    std::uint32_t expected_timestamp_ {};
    std::uint32_t anchor_timestamp_ {};
    std::chrono::nanoseconds minimum_;
    std::chrono::nanoseconds maximum_;
    std::chrono::nanoseconds reorder_wait_;
    std::chrono::nanoseconds latency_limit_;
    std::chrono::nanoseconds target_;
    double jitter_ns_ {};
    double clock_ratio_ { 1.0 };
    std::uint16_t frame_count_;
    std::size_t dropped_ {};
    std::size_t concealed_ {};
};

} // namespace shareaudio
