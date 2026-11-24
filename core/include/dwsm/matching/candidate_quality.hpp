#pragma once

#include "dwsm/matching/reference_score.hpp"

#include <optional>

namespace dwsm::matching {

struct CandidateQuality {
    bool much_quieter{};
    bool much_less_dynamic{};
    bool strong_late_tail{};
    std::optional<double> late_tail_db;

    // Heuristic review flags, not a judgment of whether a creative tone is good.
    bool needs_review() const noexcept {
        return much_quieter || much_less_dynamic || strong_late_tail;
    }
};

// DI and wet must be time-aligned recordings of the same take. If they are
// absent or unusable, the late-tail check is omitted. Thresholds are screening
// heuristics; no candidate is deleted and the user can still choose it.
CandidateQuality assess_candidate_quality(const ReferenceScore& score,
                                           const audio::MonoClip* di = nullptr,
                                           const audio::MonoClip* wet = nullptr);

} // namespace dwsm::matching
