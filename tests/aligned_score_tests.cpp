#include "dwsm/matching/aligned_score.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <variant>

int main() {
    constexpr std::uint32_t rate = 48000;
    dwsm::audio::MonoClip target{rate, {}};
    target.samples.resize(rate);
    for (std::size_t i = 0; i < target.samples.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        const double pulse = 0.35 + 0.5 * std::pow(std::sin(2.0 * std::numbers::pi * 3.0 * time), 2);
        target.samples[i] = static_cast<float>(pulse * (0.32 * std::sin(2.0 * std::numbers::pi * 220.0 * time) +
                                                         0.08 * std::sin(2.0 * std::numbers::pi * 1700.0 * time)));
    }
    dwsm::audio::MonoClip delayed{rate, std::vector<float>(target.samples.size() + 5760, 0.0f)};
    std::copy(target.samples.begin(), target.samples.end(), delayed.samples.begin() + 5760);
    const auto same = dwsm::matching::score_aligned(target, delayed);
    if (!std::holds_alternative<dwsm::matching::AlignedScore>(same)) {
        std::cerr << "Delayed identical signal was not scored\n";
        return 1;
    }
    const auto reference = std::get<dwsm::matching::AlignedScore>(same);
    if (std::abs(reference.candidate_lag_frames - 5760) > 48 ||
        reference.spectral_loss > 0.002 || reference.envelope_loss > 0.002) {
        std::cerr << "Identical signal did not align near zero loss\n";
        return 1;
    }
    auto quieter = delayed;
    for (auto& sample : quieter.samples) sample *= 0.5f;
    const auto changed = dwsm::matching::score_aligned(target, quieter);
    if (!std::holds_alternative<dwsm::matching::AlignedScore>(changed)) return 1;
    const auto attenuation = std::get<dwsm::matching::AlignedScore>(changed);
    if (attenuation.spectral_loss <= reference.spectral_loss + 0.003 ||
        attenuation.envelope_loss <= reference.envelope_loss + 0.1 ||
        attenuation.level_difference_db > -5.5) {
        std::cerr << "Gain change did not increase component distances: "
                  << attenuation.spectral_loss << ", " << attenuation.envelope_loss
                  << ", " << attenuation.level_difference_db << '\n';
        return 1;
    }
    auto darker = delayed;
    for (std::size_t i = 0; i < target.samples.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        const double pulse = 0.35 + 0.5 * std::pow(std::sin(2.0 * std::numbers::pi * 3.0 * time), 2);
        darker.samples[i + 5760] = static_cast<float>(pulse * 0.32 *
            std::sin(2.0 * std::numbers::pi * 220.0 * time));
    }
    const auto eq_changed = dwsm::matching::score_aligned(target, darker);
    if (!std::holds_alternative<dwsm::matching::AlignedScore>(eq_changed) ||
        std::get<dwsm::matching::AlignedScore>(eq_changed).spectral_loss <=
            reference.spectral_loss + 0.001) {
        std::cerr << "Removing high frequency partial did not change spectral loss\n";
        return 1;
    }
    // A sparse signal at roughly the level of a real USB reamp capture must
    // retain useful spectral contrast after scoring.
    auto quiet_target = target;
    auto quiet_darker = darker;
    for (auto& sample : quiet_target.samples) sample *= 0.03f;
    for (auto& sample : quiet_darker.samples) sample *= 0.03f;
    const auto quiet_same = dwsm::matching::score_aligned(quiet_target, quiet_target);
    const auto quiet_changed = dwsm::matching::score_aligned(quiet_target, quiet_darker);
    if (!std::holds_alternative<dwsm::matching::AlignedScore>(quiet_same) ||
        !std::holds_alternative<dwsm::matching::AlignedScore>(quiet_changed) ||
        std::get<dwsm::matching::AlignedScore>(quiet_changed).spectral_loss <=
            std::get<dwsm::matching::AlignedScore>(quiet_same).spectral_loss + 0.05) {
        std::cerr << "Quiet spectral change was hidden by near-silent bins\n";
        return 1;
    }
    auto clipped = delayed;
    clipped.samples[6000] = 1.0f;
    if (!std::holds_alternative<dwsm::matching::ScoreError>(
            dwsm::matching::score_aligned(target, clipped)) ||
        std::get<dwsm::matching::ScoreError>(dwsm::matching::score_aligned(target, clipped)) !=
            dwsm::matching::ScoreError::candidate_clipped) return 1;
    std::cout << "aligned score tests passed\n";
    return 0;
}
