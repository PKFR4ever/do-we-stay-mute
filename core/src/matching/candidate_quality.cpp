#include "dwsm/matching/candidate_quality.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace dwsm::matching {
namespace {

double rms(const audio::MonoClip& clip, std::size_t first, std::size_t last) {
    double squares = 0.0;
    for (std::size_t i = first; i < last; ++i)
        squares += static_cast<double>(clip.samples[i]) * clip.samples[i];
    return std::sqrt(squares / (last - first));
}

std::optional<double> late_tail_ratio(const audio::MonoClip& di,
                                      const audio::MonoClip& wet) {
    if (di.sample_rate != wet.sample_rate || di.sample_rate < 8000 ||
        di.samples.empty() || wet.samples.empty()) return std::nullopt;
    const auto rate = static_cast<std::size_t>(di.sample_rate);
    const auto window = rate / 50; // 20 ms
    if (di.samples.size() < rate || wet.samples.size() < rate) return std::nullopt;
    double peak_window = 0.0;
    for (std::size_t start = 0; start + window <= di.samples.size(); start += window)
        peak_window = std::max(peak_window, rms(di, start, start + window));
    if (peak_window < 0.01) return std::nullopt;
    const double gate = std::max(0.003, peak_window * 0.1);
    std::size_t dry_end = 0;
    for (std::size_t start = 0; start + window <= di.samples.size(); start += window)
        if (rms(di, start, start + window) >= gate) dry_end = start + window;
    if (dry_end < rate / 2) return std::nullopt;
    const auto tail_start = dry_end + rate / 2; // allow 500 ms for latency/sustain
    if (tail_start >= wet.samples.size() || wet.samples.size() - tail_start < rate / 2)
        return std::nullopt;
    const auto active_end = std::min(dry_end, wet.samples.size());
    if (active_end < rate / 2) return std::nullopt;
    const double active = rms(wet, 0, active_end);
    const double tail = rms(wet, tail_start, wet.samples.size());
    if (active < 0.01) return std::nullopt;
    return 20.0 * std::log10(std::max(tail, 1e-9) / active);
}

} // namespace

CandidateQuality assess_candidate_quality(const ReferenceScore& score,
                                           const audio::MonoClip* di,
                                           const audio::MonoClip* wet) {
    CandidateQuality quality;
    quality.much_quieter = score.level_difference_db < -12.0;
    quality.much_less_dynamic =
        score.candidate_dynamics_db < score.reference_dynamics_db - 6.0;
    if (di && wet) {
        quality.late_tail_db = late_tail_ratio(*di, *wet);
        quality.strong_late_tail = quality.late_tail_db && *quality.late_tail_db > -18.0;
    }
    return quality;
}

} // namespace dwsm::matching
