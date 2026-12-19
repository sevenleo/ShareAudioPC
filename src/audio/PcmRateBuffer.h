#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace shareaudio {

class PcmRateBuffer {
public:
    PcmRateBuffer(std::size_t capacity_frames, std::size_t channels);
    std::size_t push(std::span<const std::uint8_t> bytes);
    std::size_t read(std::span<std::uint8_t> output, double input_per_output);
    [[nodiscard]] std::size_t pending_frames() const { return size_ / frame_bytes_; }
    [[nodiscard]] std::size_t capacity_frames() const { return bytes_.size() / frame_bytes_; }

private:
    std::int32_t sample(std::size_t frame_offset, std::size_t channel) const;
    std::vector<std::uint8_t> bytes_;
    std::size_t frame_bytes_;
    std::size_t channels_;
    std::size_t read_offset_ {};
    std::size_t size_ {};
    double phase_ {};
};

} // namespace shareaudio
