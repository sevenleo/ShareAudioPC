#include "audio/PcmTransition.h"

#include <algorithm>
#include <stdexcept>

namespace shareaudio {
namespace {
std::int32_t read_sample(std::span<const std::uint8_t> pcm, std::size_t offset)
{
    const auto value = static_cast<std::uint16_t>(pcm[offset]) | (static_cast<std::uint16_t>(pcm[offset + 1]) << 8U);
    return value <= 32767 ? value : static_cast<std::int32_t>(value) - 65536;
}

void write_sample(std::span<std::uint8_t> pcm, std::size_t offset, std::int32_t value)
{
    const auto encoded = static_cast<std::uint16_t>(static_cast<std::int16_t>(value));
    pcm[offset] = static_cast<std::uint8_t>(encoded);
    pcm[offset + 1] = static_cast<std::uint8_t>(encoded >> 8U);
}
}

void PcmTransition::observe(std::span<const std::uint8_t> pcm)
{
    if (pcm.size() % 4 != 0) throw std::invalid_argument("Unaligned stereo PCM data.");
    if (pcm.empty()) return;
    last_[0] = read_sample(pcm, pcm.size() - 4);
    last_[1] = read_sample(pcm, pcm.size() - 2);
}

void PcmTransition::apply(std::span<std::uint8_t> pcm)
{
    if (pcm.size() % 4 != 0) throw std::invalid_argument("Unaligned stereo PCM data.");
    for (std::size_t offset = 0; offset < pcm.size() && fade_remaining_ != 0; offset += 4) {
        const auto step = static_cast<std::int32_t>(ramp_frames - fade_remaining_ + 1);
        for (std::size_t channel = 0; channel < 2; ++channel) {
            const auto position = offset + channel * 2;
            write_sample(pcm, position, read_sample(pcm, position) * step / static_cast<std::int32_t>(ramp_frames));
        }
        --fade_remaining_;
    }
    observe(pcm);
}

std::vector<std::uint8_t> PcmTransition::conceal(std::size_t frames)
{
    std::vector<std::uint8_t> output(frames * 4, 0);
    const auto ramp = std::min(frames, ramp_frames);
    for (std::size_t i = 0; i < ramp; ++i) {
        const auto remaining = static_cast<std::int32_t>(ramp - i - 1);
        for (std::size_t channel = 0; channel < 2; ++channel)
            write_sample(output, i * 4 + channel * 2, last_[channel] * remaining / static_cast<std::int32_t>(ramp));
    }
    last_ = {};
    fade_remaining_ = ramp_frames;
    return output;
}

void PcmTransition::reset()
{
    last_ = {};
    fade_remaining_ = 0;
}

} // namespace shareaudio
