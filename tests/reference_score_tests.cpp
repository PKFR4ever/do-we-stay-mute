#include "dwsm/matching/reference_score.hpp"

#include <cmath>
#include <iostream>
#include <numbers>
#include <variant>

namespace {
dwsm::audio::MonoClip make_clip(double high_gain, double output_gain, double pulse_rate,
                                 std::uint32_t sample_rate = 48000) {
    dwsm::audio::MonoClip clip{sample_rate, std::vector<float>(sample_rate * 2)};
    for (std::size_t i = 0; i < clip.samples.size(); ++i) {
        const double t = static_cast<double>(i) / sample_rate;
        const double pulse = 0.45 + 0.35 * std::pow(std::sin(std::numbers::pi * pulse_rate * t), 2);
        clip.samples[i] = static_cast<float>(output_gain * pulse *
            (0.32 * std::sin(2 * std::numbers::pi * 220 * t) +
             high_gain * std::sin(2 * std::numbers::pi * 1720 * t)));
    }
    return clip;
}
}

int main() {
    const auto target = make_clip(0.12, 1.0, 2.0);
    const auto self_result = dwsm::matching::score_reference(target, target);
    const auto* self = std::get_if<dwsm::matching::ReferenceScore>(&self_result);
    if (!self || self->band_distance > 1e-9 || self->dynamics_distance_db > 1e-9 ||
        std::abs(self->level_difference_db) > 1e-9) return 1;

    const auto different_phrase = make_clip(0.12, 1.0, 3.5);
    const auto phrase_result = dwsm::matching::score_reference(target, different_phrase);
    const auto* phrase = std::get_if<dwsm::matching::ReferenceScore>(&phrase_result);
    if (!phrase || phrase->band_distance > 0.15) {
        std::cerr << "Timing variation changed spectral profile excessively\n";
        return 1;
    }
    const auto prepared_result = dwsm::matching::prepare_reference(
        target, different_phrase.sample_rate);
    const auto* prepared = std::get_if<dwsm::matching::PreparedReference>(&prepared_result);
    if (!prepared) return 1;
    const auto cached_result = dwsm::matching::score_reference(*prepared, different_phrase);
    const auto* cached = std::get_if<dwsm::matching::ReferenceScore>(&cached_result);
    if (!cached || cached->band_distance != phrase->band_distance ||
        cached->dynamics_distance_db != phrase->dynamics_distance_db ||
        cached->onset_distance_hz != phrase->onset_distance_hz ||
        cached->level_difference_db != phrase->level_difference_db ||
        cached->reference_bands != phrase->reference_bands) return 1;
    const auto wrong_rate = dwsm::matching::score_reference(
        *prepared, make_clip(0.12, 1.0, 3.5, 44100));
    if (!std::holds_alternative<dwsm::matching::ReferenceError>(wrong_rate) ||
        std::get<dwsm::matching::ReferenceError>(wrong_rate) !=
            dwsm::matching::ReferenceError::candidate_rate_mismatch) return 1;
    const auto other_rate = dwsm::matching::score_reference(target, make_clip(0.12, 1.0, 3.5, 44100));
    if (!std::holds_alternative<dwsm::matching::ReferenceScore>(other_rate)) {
        std::cerr << "Cross-performance profile rejected a valid different sample rate\n";
        return 1;
    }

    const auto darker_result = dwsm::matching::score_reference(target, make_clip(0.01, 1.0, 3.5));
    const auto* darker = std::get_if<dwsm::matching::ReferenceScore>(&darker_result);
    if (!darker || darker->band_distance < phrase->band_distance + 0.2) {
        std::cerr << "High-frequency loss was not reflected in the band profile\n";
        return 1;
    }

    const auto quiet_result = dwsm::matching::score_reference(target, make_clip(0.12, 0.5, 2.0));
    const auto* quiet = std::get_if<dwsm::matching::ReferenceScore>(&quiet_result);
    if (!quiet || std::abs(quiet->level_difference_db + 6.0206) > 0.05 ||
        quiet->band_distance > 1e-9) return 1;

    auto clipped = target;
    clipped.samples[500] = 1.0f;
    const auto clipped_result = dwsm::matching::score_reference(target, clipped);
    if (!std::holds_alternative<dwsm::matching::ReferenceError>(clipped_result) ||
        std::get<dwsm::matching::ReferenceError>(clipped_result) !=
            dwsm::matching::ReferenceError::candidate_clipped) return 1;
    const dwsm::audio::MonoClip silent{48000, std::vector<float>(48000, 0.0f)};
    const auto silent_result = dwsm::matching::score_reference(silent, target);
    if (!std::holds_alternative<dwsm::matching::ReferenceError>(silent_result) ||
        std::get<dwsm::matching::ReferenceError>(silent_result) !=
            dwsm::matching::ReferenceError::reference_silent) return 1;
    std::cout << "reference score tests passed\n";
    return 0;
}
