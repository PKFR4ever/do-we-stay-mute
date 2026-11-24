#include "dwsm/matching/relative_latency.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dwsm::matching {
namespace {

struct SignalQuality { double rms{}; bool clipped{}; };

SignalQuality quality(const audio::MonoClip& clip) {
    double squares = 0.0;
    bool clipped = false;
    for (float sample : clip.samples) {
        squares += static_cast<double>(sample) * sample;
        clipped |= !std::isfinite(sample) || std::abs(sample) >= 0.999f;
    }
    return {std::sqrt(squares / clip.samples.size()), clipped};
}

std::vector<double> envelope(const audio::MonoClip& clip, std::size_t block) {
    std::vector<double> result;
    result.reserve(clip.samples.size() / block);
    for (std::size_t start = 0; start + block <= clip.samples.size(); start += block) {
        double squares = 0.0;
        for (std::size_t index = start; index < start + block; ++index)
            squares += static_cast<double>(clip.samples[index]) * clip.samples[index];
        result.push_back(std::sqrt(squares / block));
    }
    return result;
}

double correlation(const std::vector<double>& dry, const std::vector<double>& wet,
                   std::int64_t lag) {
    const auto dry_start = static_cast<std::size_t>(std::max<std::int64_t>(0, -lag));
    const auto wet_start = static_cast<std::size_t>(std::max<std::int64_t>(0, lag));
    const auto count = std::min(dry.size() - dry_start, wet.size() - wet_start);
    double a = 0.0, b = 0.0, aa = 0.0, bb = 0.0, ab = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        const double x = dry[dry_start + i];
        const double y = wet[wet_start + i];
        a += x;
        b += y;
        aa += x * x;
        bb += y * y;
        ab += x * y;
    }
    const double variance_a = aa - a * a / count;
    const double variance_b = bb - b * b / count;
    const double denominator = std::sqrt(std::max(0.0, variance_a) *
                                         std::max(0.0, variance_b));
    if (denominator < 1e-12) return -1.0;
    return std::clamp((ab - a * b / count) / denominator, -1.0, 1.0);
}

} // namespace

LatencyResult estimate_relative_latency(const audio::MonoClip& dry,
                                        const audio::MonoClip& wet) {
    if (dry.sample_rate != wet.sample_rate) return LatencyError::rate_mismatch;
    const auto rate = static_cast<std::size_t>(dry.sample_rate);
    if (rate < 8000 || rate > 192000) return LatencyError::unsupported_rate;
    if (dry.samples.size() < rate || wet.samples.size() < rate)
        return LatencyError::too_short;
    const auto longer = std::max(dry.samples.size(), wet.samples.size());
    const auto shorter = std::min(dry.samples.size(), wet.samples.size());
    if (longer - shorter > rate / 10) return LatencyError::duration_mismatch;
    const auto dry_quality = quality(dry);
    const auto wet_quality = quality(wet);
    if (dry_quality.clipped || wet_quality.clipped ||
        dry_quality.rms < 0.001 || wet_quality.rms < 0.001)
        return LatencyError::silence_or_clipping;

    const auto block = std::max<std::size_t>(1, rate / 1000);
    const auto a = envelope(dry, block);
    const auto b = envelope(wet, block);
    const auto max_lag = static_cast<std::int64_t>(rate / (10 * block));
    std::vector<double> scores;
    scores.reserve(static_cast<std::size_t>(2 * max_lag + 1));
    double best = -2.0;
    std::int64_t best_lag = 0;
    for (std::int64_t lag = -max_lag; lag <= max_lag; ++lag) {
        const double score = correlation(a, b, lag);
        scores.push_back(score);
        if (score > best) { best = score; best_lag = lag; }
    }
    const auto separation = static_cast<std::int64_t>(std::max<std::size_t>(1, rate / (200 * block)));
    double off_peak = -2.0;
    for (std::int64_t lag = -max_lag; lag <= max_lag; ++lag) {
        if (std::abs(lag - best_lag) >= separation)
            off_peak = std::max(off_peak, scores[static_cast<std::size_t>(lag + max_lag)]);
    }
    const double margin = best - off_peak;
    if (std::abs(best_lag) == max_lag || best < 0.35 || margin < 0.03)
        return LatencyError::ambiguous_envelope;

    const auto window_size = static_cast<std::size_t>(2 * rate / block);
    const auto common_size = std::min(a.size(), b.size());
    std::uint32_t consistent = 0;
    std::uint32_t total = 0;
    const auto tolerance = static_cast<std::int64_t>(std::max<std::size_t>(1, 3 * rate / (1000 * block)));
    for (std::size_t start = 0; start + window_size <= common_size; start += window_size) {
        const std::vector<double> window_a(a.begin() + static_cast<std::ptrdiff_t>(start),
                                           a.begin() + static_cast<std::ptrdiff_t>(start + window_size));
        const std::vector<double> window_b(b.begin() + static_cast<std::ptrdiff_t>(start),
                                           b.begin() + static_cast<std::ptrdiff_t>(start + window_size));
        double window_best = -2.0;
        std::int64_t window_lag = 0;
        for (std::int64_t lag = -max_lag; lag <= max_lag; ++lag) {
            const double score = correlation(window_a, window_b, lag);
            if (score > window_best) { window_best = score; window_lag = lag; }
        }
        ++total;
        if (window_best >= 0.35 && std::abs(window_lag - best_lag) <= tolerance)
            ++consistent;
    }
    return RelativeLatency{best_lag * static_cast<std::int64_t>(block), best,
                           scores[static_cast<std::size_t>(max_lag)], margin,
                           consistent, total};
}

const char* describe(LatencyError error) noexcept {
    switch (error) {
    case LatencyError::rate_mismatch: return "dry and wet sample rates differ";
    case LatencyError::unsupported_rate: return "analysis supports 8 kHz to 192 kHz";
    case LatencyError::too_short: return "at least one second is needed";
    case LatencyError::duration_mismatch: return "capture durations differ by more than 100 ms";
    case LatencyError::silence_or_clipping: return "dry or wet audio is silent, invalid or clipped";
    case LatencyError::ambiguous_envelope: return "no distinct dry/wet envelope delay was found";
    }
    return "unknown relative-latency error";
}

} // namespace dwsm::matching
