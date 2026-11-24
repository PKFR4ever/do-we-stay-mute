#pragma once

#include "dwsm/audio/mono_clip.hpp"

#include <cstdint>
#include <variant>

namespace dwsm::matching {

struct RelativeLatency {
    // Positive means wet envelope follows dry. Quantized to approximately 1 ms.
    std::int64_t wet_lag_frames{};
    double peak_correlation{};
    double zero_lag_correlation{};
    double off_peak_margin{};
    std::uint32_t consistent_windows{}; // two-second windows within 3 ms of aggregate lag
    std::uint32_t total_windows{};
};

enum class LatencyError {
    rate_mismatch,
    unsupported_rate,
    too_short,
    duration_mismatch,
    silence_or_clipping,
    ambiguous_envelope,
};

using LatencyResult = std::variant<RelativeLatency, LatencyError>;

// Approximate dry/wet envelope delay in synchronized recordings of the same take.
// This does not measure USB round-trip or prove a reamp route.
LatencyResult estimate_relative_latency(const audio::MonoClip& dry,
                                        const audio::MonoClip& wet);
const char* describe(LatencyError error) noexcept;

} // namespace dwsm::matching
