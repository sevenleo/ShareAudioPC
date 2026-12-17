#pragma once

#include "app/Config.h"

#include <cstdint>
#include <string>

namespace shareaudio {

inline std::uint32_t http_pcm_chunk_size(const std::string& value)
{
    try {
        const auto parsed = std::stoull(value);
        if (parsed == Defaults::fast_packet_bytes || parsed == Defaults::balanced_packet_bytes) {
            return static_cast<std::uint32_t>(parsed);
        }
    } catch (const std::exception&) {
    }
    return Defaults::balanced_packet_bytes;
}

} // namespace shareaudio
