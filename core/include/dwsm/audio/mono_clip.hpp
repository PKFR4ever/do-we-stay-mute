#pragma once

#include <cstdint>
#include <istream>
#include <variant>
#include <vector>

namespace dwsm::audio {

struct MonoClip {
    std::uint32_t sample_rate{};
    std::vector<float> samples;
};

enum class MonoReadError {
    invalid_wav,
    requires_mono_pcm16,
    too_long,
    empty_audio,
    unreadable_audio,
};

using MonoReadResult = std::variant<MonoClip, MonoReadError>;

// Bounded decoder for offline analysis, not an audio callback. Input starts at byte zero.
MonoReadResult read_mono_pcm16(std::istream& stream);
const char* describe(MonoReadError error) noexcept;

} // namespace dwsm::audio
