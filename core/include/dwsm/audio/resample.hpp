#pragma once

#include "dwsm/audio/mono_clip.hpp"

#include <cstdint>
#include <variant>

namespace dwsm::audio {

enum class ResampleError {
    unsupported_rate,
    empty_audio,
    nonfinite_sample,
    too_long,
};

using ResampleResult = std::variant<MonoClip, ResampleError>;

// Offline band-limited mono resampling. This allocates and is not for an audio callback.
ResampleResult resample_mono(const MonoClip& source, std::uint32_t target_rate);
const char* describe(ResampleError error) noexcept;

} // namespace dwsm::audio
