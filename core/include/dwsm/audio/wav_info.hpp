#pragma once

#include <cstdint>
#include <istream>
#include <variant>

namespace dwsm::audio {

struct WavInfo {
    std::uint16_t format_tag{};
    std::uint16_t channels{};
    std::uint32_t sample_rate{};
    std::uint16_t bits_per_sample{};
    std::uint64_t frames{};
    double duration_seconds{};
    std::uint64_t data_offset{};
    std::uint32_t data_bytes{};
};

enum class WavError {
    unreadable,
    invalid_container,
    truncated,
    missing_format,
    missing_audio,
    unsupported_format,
    invalid_audio_format,
};

using WavInspection = std::variant<WavInfo, WavError>;

// Reads metadata only. The stream must support seeking and start at byte zero.
WavInspection inspect_wav(std::istream& stream);
const char* describe(WavError error) noexcept;

} // namespace dwsm::audio
