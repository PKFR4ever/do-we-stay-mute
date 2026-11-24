#include "dwsm/matching/candidate_quality.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <vector>

int main() {
    dwsm::matching::ReferenceScore score;
    score.level_difference_db = -13.0;
    score.reference_dynamics_db = 15.0;
    score.candidate_dynamics_db = 8.0;
    auto quality = dwsm::matching::assess_candidate_quality(score);
    if (!quality.needs_review() || !quality.much_quieter ||
        !quality.much_less_dynamic || quality.strong_late_tail || quality.late_tail_db)
        return 1;
    score.level_difference_db = -2.0;
    score.candidate_dynamics_db = 13.0;
    quality = dwsm::matching::assess_candidate_quality(score);
    if (quality.needs_review()) return 1;

    constexpr std::uint32_t rate = 48000;
    dwsm::audio::MonoClip di{rate, std::vector<float>(rate * 4)};
    dwsm::audio::MonoClip wet = di;
    for (std::size_t i = 0; i < rate * 3 / 2; ++i) {
        const auto sample = static_cast<float>(0.2 * std::sin(
            2 * std::numbers::pi * 220.0 * i / rate));
        di.samples[i] = sample;
        wet.samples[i] = sample;
    }
    for (std::size_t i = rate * 2; i < wet.samples.size(); ++i)
        wet.samples[i] = static_cast<float>(0.05 * std::sin(
            2 * std::numbers::pi * 220.0 * i / rate));
    quality = dwsm::matching::assess_candidate_quality(score, &di, &wet);
    if (!quality.strong_late_tail || !quality.late_tail_db ||
        *quality.late_tail_db < -15.0 || *quality.late_tail_db > -10.0)
        return 1;
    std::fill(wet.samples.begin() + rate * 2, wet.samples.end(), 0.0f);
    quality = dwsm::matching::assess_candidate_quality(score, &di, &wet);
    if (quality.strong_late_tail || !quality.late_tail_db) return 1;
    wet.sample_rate = 44100;
    quality = dwsm::matching::assess_candidate_quality(score, &di, &wet);
    if (quality.strong_late_tail || quality.late_tail_db) return 1;
    std::cout << "candidate quality tests passed\n";
    return 0;
}
