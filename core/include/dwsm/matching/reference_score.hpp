#pragma once

#include "dwsm/audio/mono_clip.hpp"

#include <array>
#include <cstdint>
#include <variant>

namespace dwsm::matching {

struct ReferenceScore {
    double band_distance{};       // distance between level-normalized spectral band profiles
    double dynamics_distance_db{}; // difference in active-window level spread and crest factor
    double onset_distance_hz{};   // difference in detected attack density; performance dependent
    double level_difference_db{}; // candidate full-clip RMS minus reference full-clip RMS
    double reference_dynamics_db{};
    double candidate_dynamics_db{};
    std::array<double, 8> reference_bands{};
    std::array<double, 8> candidate_bands{};
};

struct PreparedReference {
    std::uint32_t candidate_sample_rate{};
    double upper_hz{};
    double rms{};
    double dynamics_db{};
    double onset_hz{};
    std::array<double, 8> bands{};
};

enum class ReferenceError {
    unsupported_rate,
    candidate_rate_mismatch,
    too_short,
    reference_silent,
    candidate_silent,
    reference_clipped,
    candidate_clipped,
    insufficient_active_audio,
};

using ReferenceResult = std::variant<ReferenceScore, ReferenceError>;
using ReferencePreparation = std::variant<PreparedReference, ReferenceError>;

// For unrelated performances of isolated guitar. Summaries are approximate,
// not a calibrated similarity percentage or evidence of the same recording chain.
ReferenceResult score_reference(const audio::MonoClip& reference,
                                const audio::MonoClip& candidate);
// Reuse the reference analysis for many candidates at one sample rate.
ReferencePreparation prepare_reference(const audio::MonoClip& reference,
                                       std::uint32_t candidate_sample_rate);
ReferenceResult score_reference(const PreparedReference& reference,
                                const audio::MonoClip& candidate);
const char* describe(ReferenceError error) noexcept;

} // namespace dwsm::matching
