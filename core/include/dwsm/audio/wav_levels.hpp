#pragma once

#include "dwsm/audio/wav_info.hpp"

#include <cstdint>
#include <istream>
#include <optional>
#include <variant>
#include <vector>

namespace dwsm::audio {

struct ChannelLevels {
    double peak{};
    double rms{};
    double dc_offset{};
    std::uint64_t clipped_samples{};
};

struct WavLevels {
    WavInfo info;
    std::vector<ChannelLevels> channels;
    std::optional<double> stereo_correlation;
};

enum class LevelsError {
    unsupported_sample_format,
    unsupported_channel_count,
    empty_audio,
    unreadable_audio,
};

using WavLevelAnalysis = std::variant<WavLevels, WavError, LevelsError>;

// Streams PCM16 samples; no device access and no full-file audio allocation.
WavLevelAnalysis analyze_wav_levels(std::istream& stream);
const char* describe(LevelsError error) noexcept;

} // namespace dwsm::audio
