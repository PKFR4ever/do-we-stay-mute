#include "dwsm/audio/resample.hpp"
#include "dwsm/matching/aligned_score.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <numbers>
#include <variant>

namespace {

dwsm::audio::MonoClip tone(std::uint32_t rate, double hz) {
    dwsm::audio::MonoClip clip{rate, std::vector<float>(rate)};
    for (std::size_t i = 0; i < clip.samples.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        clip.samples[i] = static_cast<float>(
            (0.35 + 0.45 * std::pow(std::sin(2.0 * std::numbers::pi * 3.0 * time), 2)) *
            0.5 * std::sin(2.0 * std::numbers::pi * hz * time));
    }
    return clip;
}

double rms(const dwsm::audio::MonoClip& clip) {
    double sum = 0.0;
    for (float value : clip.samples) sum += static_cast<double>(value) * value;
    return std::sqrt(sum / clip.samples.size());
}

} // namespace

int main() {
    dwsm::audio::MonoClip constant{48000, std::vector<float>(48000, 0.25f)};
    const auto converted = dwsm::audio::resample_mono(constant, 44100);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(converted)) return 1;
    const auto& output = std::get<dwsm::audio::MonoClip>(converted);
    if (output.sample_rate != 44100 || output.samples.size() != 44100 ||
        constant.sample_rate != 48000 || constant.samples.size() != 48000) return 1;
    for (float value : output.samples)
        if (std::abs(value - 0.25f) > 0.0001f) return 1;

    const auto low = dwsm::audio::resample_mono(tone(48000, 1000.0), 8000);
    const auto high = dwsm::audio::resample_mono(tone(48000, 12000.0), 8000);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(low) ||
        !std::holds_alternative<dwsm::audio::MonoClip>(high)) return 1;
    if (rms(std::get<dwsm::audio::MonoClip>(low)) < 0.18 ||
        rms(std::get<dwsm::audio::MonoClip>(high)) > 0.01) {
        std::cerr << "Downsampling did not retain passband and reject aliasing\n";
        return 1;
    }

    const auto original = tone(48000, 440.0);
    const auto at_44100 = dwsm::audio::resample_mono(original, 44100);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(at_44100)) return 1;
    const auto scored = dwsm::matching::score_aligned_resampled(
        original, std::get<dwsm::audio::MonoClip>(at_44100));
    if (!std::holds_alternative<dwsm::matching::AlignedScore>(scored)) return 1;
    const auto& score = std::get<dwsm::matching::AlignedScore>(scored);
    if (std::abs(score.candidate_lag_frames) > 48 || score.spectral_loss > 0.02 ||
        score.envelope_loss > 0.02) {
        std::cerr << "Same-performance score changed too much after resampling: "
                  << score.spectral_loss << ", " << score.envelope_loss << '\n';
        return 1;
    }

    auto clipped = original;
    clipped.samples[10] = 1.0f;
    const auto rejected = dwsm::matching::score_aligned_resampled(
        original, clipped);
    // The raw source must be rejected even if resampling smooths its clipped sample.
    const auto rejected_mixed = dwsm::matching::score_aligned_resampled(
        std::get<dwsm::audio::MonoClip>(at_44100), clipped);
    if (!std::holds_alternative<dwsm::matching::ScoreError>(rejected) ||
        std::get<dwsm::matching::ScoreError>(rejected) !=
            dwsm::matching::ScoreError::candidate_clipped ||
        !std::holds_alternative<dwsm::matching::ScoreError>(rejected_mixed) ||
        std::get<dwsm::matching::ScoreError>(rejected_mixed) !=
            dwsm::matching::ScoreError::candidate_clipped) return 1;

    auto invalid = original;
    invalid.samples[0] = std::numeric_limits<float>::quiet_NaN();
    if (!std::holds_alternative<dwsm::audio::ResampleError>(
            dwsm::audio::resample_mono(invalid, 44100)) ||
        std::get<dwsm::audio::ResampleError>(dwsm::audio::resample_mono(invalid, 44100)) !=
            dwsm::audio::ResampleError::nonfinite_sample) return 1;
    if (!std::holds_alternative<dwsm::audio::ResampleError>(
            dwsm::audio::resample_mono(original, 0))) return 1;
    std::cout << "resample tests passed\n";
    return 0;
}
