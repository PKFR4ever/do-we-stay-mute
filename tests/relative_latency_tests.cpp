#include "dwsm/matching/relative_latency.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <variant>
#include <vector>

namespace {

dwsm::audio::MonoClip dry_fixture() {
    constexpr std::uint32_t rate = 48000;
    dwsm::audio::MonoClip clip{rate, std::vector<float>(rate * 3)};
    std::uint32_t random = 19;
    for (std::size_t block = 0; block < clip.samples.size() / 48; ++block) {
        random = 1664525u * random + 1013904223u;
        const double amplitude = (random % 9 < 3) ? 0.04 : 0.25 + 0.35 * (random % 100) / 100.0;
        for (std::size_t offset = 0; offset < 48; ++offset) {
            const auto frame = block * 48 + offset;
            clip.samples[frame] = static_cast<float>(
                amplitude * std::sin(2.0 * std::numbers::pi * 440.0 * frame / rate));
        }
    }
    return clip;
}

bool expects_lag(const dwsm::audio::MonoClip& dry, const dwsm::audio::MonoClip& wet,
                 std::int64_t frames) {
    const auto result = dwsm::matching::estimate_relative_latency(dry, wet);
    if (!std::holds_alternative<dwsm::matching::RelativeLatency>(result)) return false;
    const auto& latency = std::get<dwsm::matching::RelativeLatency>(result);
    return latency.wet_lag_frames == frames && latency.peak_correlation > 0.35 &&
           latency.off_peak_margin > 0.03 && latency.consistent_windows == 1 &&
           latency.total_windows == 1;
}

} // namespace

int main() {
    const auto dry = dry_fixture();
    auto wet = dry;
    constexpr std::size_t late = 48 * 12;
    for (std::size_t frame = 0; frame < wet.samples.size(); ++frame) {
        const float input = frame >= late ? dry.samples[frame - late] : 0.0f;
        wet.samples[frame] = static_cast<float>(0.5 * std::tanh(2.0 * input));
    }
    if (!expects_lag(dry, wet, static_cast<std::int64_t>(late)) ||
        !expects_lag(wet, dry, -static_cast<std::int64_t>(late))) {
        std::cerr << "Known synthetic dry/wet offset was not recovered\n";
        return 1;
    }
    auto silent = wet;
    std::fill(silent.samples.begin(), silent.samples.end(), 0.0f);
    const auto rejected = dwsm::matching::estimate_relative_latency(dry, silent);
    if (!std::holds_alternative<dwsm::matching::LatencyError>(rejected) ||
        std::get<dwsm::matching::LatencyError>(rejected) !=
            dwsm::matching::LatencyError::silence_or_clipping) return 1;
    auto short_wet = wet;
    short_wet.samples.resize(48000 / 2);
    const auto too_short = dwsm::matching::estimate_relative_latency(dry, short_wet);
    if (!std::holds_alternative<dwsm::matching::LatencyError>(too_short) ||
        std::get<dwsm::matching::LatencyError>(too_short) !=
            dwsm::matching::LatencyError::too_short) return 1;
    auto featureless = dry;
    for (std::size_t frame = 0; frame < featureless.samples.size(); ++frame)
        featureless.samples[frame] = static_cast<float>(
            0.2 * std::sin(2.0 * std::numbers::pi * 1000.0 * frame / 48000));
    const auto ambiguous = dwsm::matching::estimate_relative_latency(featureless, featureless);
    if (!std::holds_alternative<dwsm::matching::LatencyError>(ambiguous) ||
        std::get<dwsm::matching::LatencyError>(ambiguous) !=
            dwsm::matching::LatencyError::ambiguous_envelope) return 1;
    std::cout << "relative latency tests passed\n";
    return 0;
}
