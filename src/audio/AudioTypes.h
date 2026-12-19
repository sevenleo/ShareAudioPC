#pragma once

#include "app/Config.h"
#include "app/Result.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace shareaudio {

struct AudioDevice {
    std::string id;
    std::string name;
    bool is_default {};
};

using PcmBytes = std::vector<std::uint8_t>;
using PcmCallback = std::function<void(std::span<const std::uint8_t>)>;

struct AudioStats {
    std::size_t bytes_processed {};
    std::size_t underruns {};
    std::size_t overruns {};
    std::size_t buffered_frames {};
    std::size_t callback_period_frames {};
    std::size_t buffer_capacity_frames {};
    double clock_ratio { 1.0 };
};

} // namespace shareaudio
