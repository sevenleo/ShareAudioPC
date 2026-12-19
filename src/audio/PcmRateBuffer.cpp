#include "audio/PcmRateBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace shareaudio {

PcmRateBuffer::PcmRateBuffer(std::size_t capacity_frames, std::size_t channels)
    : bytes_(capacity_frames * channels * 2), frame_bytes_(channels * 2), channels_(channels)
{
    if (capacity_frames < 2 || channels == 0) throw std::invalid_argument("Invalid PCM buffer size.");
}

std::size_t PcmRateBuffer::push(std::span<const std::uint8_t> input)
{
    if (input.size() % frame_bytes_ != 0) throw std::invalid_argument("Unaligned PCM data.");
    std::size_t dropped = 0;
    if (input.size() > bytes_.size()) {
        dropped += (input.size() - bytes_.size()) / frame_bytes_;
        input = input.last(bytes_.size());
        phase_ = 0;
    }
    if (input.size() + size_ > bytes_.size()) {
        const auto excess = input.size() + size_ - bytes_.size();
        read_offset_ = (read_offset_ + excess) % bytes_.size();
        size_ -= excess;
        dropped += excess / frame_bytes_;
        phase_ = 0;
    }
    const auto write_offset = (read_offset_ + size_) % bytes_.size();
    const auto first = std::min(input.size(), bytes_.size() - write_offset);
    if (first != 0) std::memcpy(bytes_.data() + write_offset, input.data(), first);
    if (first < input.size()) std::memcpy(bytes_.data(), input.data() + first, input.size() - first);
    size_ += input.size();
    return dropped;
}

std::int32_t PcmRateBuffer::sample(std::size_t frame_offset, std::size_t channel) const
{
    const auto offset = (read_offset_ + frame_offset * frame_bytes_ + channel * 2) % bytes_.size();
    const auto value = static_cast<std::uint16_t>(bytes_[offset])
        | (static_cast<std::uint16_t>(bytes_[(offset + 1) % bytes_.size()]) << 8U);
    return value <= 32767 ? value : static_cast<std::int32_t>(value) - 65536;
}

std::size_t PcmRateBuffer::read(std::span<std::uint8_t> output, double ratio)
{
    if (output.size() % frame_bytes_ != 0 || !std::isfinite(ratio) || ratio < 0.995 || ratio > 1.005)
        throw std::invalid_argument("Invalid PCM read parameters.");
    const auto requested = output.size() / frame_bytes_;
    if (ratio == 1.0 && phase_ == 0) {
        const auto count = std::min(output.size(), size_);
        const auto first = std::min(count, bytes_.size() - read_offset_);
        if (first != 0) std::memcpy(output.data(), bytes_.data() + read_offset_, first);
        if (first < count) std::memcpy(output.data() + first, bytes_.data(), count - first);
        read_offset_ = (read_offset_ + count) % bytes_.size();
        size_ -= count;
        return count / frame_bytes_;
    }
    std::size_t written = 0;
    while (written < requested && pending_frames() >= 2) {
        for (std::size_t channel = 0; channel < channels_; ++channel) {
            const auto first = sample(0, channel);
            const auto second = sample(1, channel);
            const auto interpolated = std::clamp<long>(std::lround(first + (second - first) * phase_), -32768, 32767);
            const auto encoded = static_cast<std::uint16_t>(static_cast<std::int16_t>(interpolated));
            const auto offset = written * frame_bytes_ + channel * 2;
            output[offset] = static_cast<std::uint8_t>(encoded);
            output[offset + 1] = static_cast<std::uint8_t>(encoded >> 8U);
        }
        phase_ += ratio;
        const auto consumed = static_cast<std::size_t>(phase_);
        phase_ -= static_cast<double>(consumed);
        read_offset_ = (read_offset_ + consumed * frame_bytes_) % bytes_.size();
        size_ -= consumed * frame_bytes_;
        ++written;
    }
    return written;
}

} // namespace shareaudio
