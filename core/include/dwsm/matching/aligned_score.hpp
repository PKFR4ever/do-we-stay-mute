#pragma once

#include "dwsm/audio/mono_clip.hpp"

#include <cstdint>
#include <variant>

namespace dwsm::matching {

struct AlignedScore {
    // Positive lag means candidate audio arrives later than target audio.
    std::int64_t candidate_lag_frames{};
    std::uint64_t overlap_frames{};
    double spectral_loss{};       // energy-weighted log-magnitude difference; lower is closer
    double envelope_loss{};       // mean absolute log-RMS difference; lower is closer
    double level_difference_db{}; // candidate RMS minus target RMS; measured before level matching
};

enum class ScoreError {
    rate_mismatch,
    unsupported_rate,
    too_short,
    duration_mismatch,
    target_silent,
    candidate_silent,
    target_clipped,
    candidate_clipped,
    no_alignment,
    resampling_failed,
};

using ScoreResult = std::variant<AlignedScore, ScoreError>;

// Same-performance target and candidate only. Pure offline analysis; no hardware writes.
ScoreResult score_aligned(const audio::MonoClip& target, const audio::MonoClip& candidate);
// Resample a mismatched-rate candidate offline before the same-performance score.
// Reported lag/overlap are in target-rate frames. Original clips are unchanged.
ScoreResult score_aligned_resampled(const audio::MonoClip& target,
                                   const audio::MonoClip& candidate);
const char* describe(ScoreError error) noexcept;

} // namespace dwsm::matching
