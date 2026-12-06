#include "dwsm/matching/aligned_score.hpp"
#include "dwsm/audio/resample.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

namespace dwsm::matching {
namespace {

struct SignalStats {
    double rms{};
    bool clipped{};
};

SignalStats stats(const std::vector<float>& samples) {
    double squares = 0.0;
    bool clipped = false;
    for (const float value : samples) {
        squares += static_cast<double>(value) * value;
        clipped |= std::abs(value) >= 0.999f;
    }
    return {samples.empty() ? 0.0 : std::sqrt(squares / samples.size()), clipped};
}

std::vector<double> rms_blocks(const std::vector<float>& samples, std::size_t block) {
    std::vector<double> values;
    values.reserve(samples.size() / block);
    for (std::size_t start = 0; start + block <= samples.size(); start += block) {
        double sum = 0.0;
        for (std::size_t i = start; i < start + block; ++i)
            sum += static_cast<double>(samples[i]) * samples[i];
        values.push_back(std::sqrt(sum / block));
    }
    return values;
}

void fft(std::vector<std::complex<double>>& values) {
    const std::size_t n = values.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        while (j & bit) { j ^= bit; bit >>= 1; }
        j ^= bit;
        if (i < j) std::swap(values[i], values[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> root(std::cos(angle), std::sin(angle));
        for (std::size_t start = 0; start < n; start += len) {
            std::complex<double> phase(1.0, 0.0);
            for (std::size_t i = 0; i < len / 2; ++i) {
                const auto even = values[start + i];
                const auto odd = values[start + i + len / 2] * phase;
                values[start + i] = even + odd;
                values[start + i + len / 2] = even - odd;
                phase *= root;
            }
        }
    }
}

double spectral_loss(const std::vector<float>& target, std::size_t target_start,
                     const std::vector<float>& candidate, std::size_t candidate_start,
                     std::size_t frames, std::size_t window_size, double reference_rms) {
    const auto hop = window_size / 2;
    std::vector<std::complex<double>> a(window_size), b(window_size);
    double total = 0.0;
    double weight_sum = 0.0;
    const double floor = std::max(1e-9, reference_rms * 0.001);
    for (std::size_t frame = 0; frame + window_size <= frames; frame += hop) {
        for (std::size_t i = 0; i < window_size; ++i) {
            const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / (window_size - 1));
            a[i] = static_cast<double>(target[target_start + frame + i]) * window;
            b[i] = static_cast<double>(candidate[candidate_start + frame + i]) * window;
        }
        fft(a);
        fft(b);
        for (std::size_t bin = 0; bin <= window_size / 2; ++bin) {
            const double left = std::abs(a[bin]) / window_size;
            const double right = std::abs(b[bin]) / window_size;
            // Energy weighting keeps near-silent bins from hiding differences in
            // the actual signal, especially for quiet or sparse guitar tones.
            const double weight = std::max(left, right) * std::max(left, right);
            total += weight * std::abs(std::log(std::max(left, floor)) -
                                       std::log(std::max(right, floor)));
            weight_sum += weight;
        }
    }
    return weight_sum > 0.0 ? total / weight_sum : 0.0;
}

double segment_rms(const std::vector<float>& samples, std::size_t start, std::size_t frames) {
    double squares = 0.0;
    for (std::size_t i = 0; i < frames; ++i)
        squares += static_cast<double>(samples[start + i]) * samples[start + i];
    return std::sqrt(squares / frames);
}

} // namespace

ScoreResult score_aligned(const audio::MonoClip& target, const audio::MonoClip& candidate) {
    if (target.sample_rate == 0 || target.sample_rate != candidate.sample_rate)
        return ScoreError::rate_mismatch;
    const auto rate = static_cast<std::size_t>(target.sample_rate);
    if (rate < 8000 || rate > 192000) return ScoreError::unsupported_rate;
    if (target.samples.size() < rate / 2 || candidate.samples.size() < rate / 2)
        return ScoreError::too_short;
    const auto longer = std::max(target.samples.size(), candidate.samples.size());
    const auto shorter = std::min(target.samples.size(), candidate.samples.size());
    if (longer - shorter > rate) return ScoreError::duration_mismatch;
    const auto target_stats = stats(target.samples);
    const auto candidate_stats = stats(candidate.samples);
    if (target_stats.rms < 0.001) return ScoreError::target_silent;
    if (candidate_stats.rms < 0.001) return ScoreError::candidate_silent;
    if (target_stats.clipped) return ScoreError::target_clipped;
    if (candidate_stats.clipped) return ScoreError::candidate_clipped;

    const auto block = std::max<std::size_t>(1, rate / 1000);
    const auto a = rms_blocks(target.samples, block);
    const auto b = rms_blocks(candidate.samples, block);
    const auto max_lag = static_cast<std::int64_t>(rate / (block * 4)); // about 250 ms
    double best = -2.0;
    std::int64_t best_lag = 0;
    for (std::int64_t lag = -max_lag; lag <= max_lag; ++lag) {
        const auto a_start = static_cast<std::size_t>(std::max<std::int64_t>(0, -lag));
        const auto b_start = static_cast<std::size_t>(std::max<std::int64_t>(0, lag));
        const auto count = std::min(a.size() - a_start, b.size() - b_start);
        if (count < 200) continue;
        double aa = 0.0, bb = 0.0, ab = 0.0, sum_a = 0.0, sum_b = 0.0;
        for (std::size_t i = 0; i < count; ++i) {
            const double x = a[a_start + i];
            const double y = b[b_start + i];
            aa += x * x;
            bb += y * y;
            ab += x * y;
            sum_a += x;
            sum_b += y;
        }
        const double covariance = ab - sum_a * sum_b / count;
        const double var_a = aa - sum_a * sum_a / count;
        const double var_b = bb - sum_b * sum_b / count;
        if (var_a <= 1e-12 || var_b <= 1e-12) continue;
        const double correlation = covariance / std::sqrt(var_a * var_b);
        if (correlation > best) { best = correlation; best_lag = lag; }
    }
    // A different performance can align by chance; reject weak envelope agreement.
    if (best < 0.35) return ScoreError::no_alignment;
    const auto lag_frames = best_lag * static_cast<std::int64_t>(block);
    const auto a_start = static_cast<std::size_t>(std::max<std::int64_t>(0, -lag_frames));
    const auto b_start = static_cast<std::size_t>(std::max<std::int64_t>(0, lag_frames));
    const auto frames = std::min(target.samples.size() - a_start, candidate.samples.size() - b_start);
    if (frames < rate / 2 || frames < 2048) return ScoreError::too_short;
    double envelope = 0.0;
    std::size_t envelope_count = 0;
    constexpr double floor = 1e-4;
    for (std::size_t i = 0; i + block <= frames; i += block) {
        double x = 0.0, y = 0.0;
        for (std::size_t j = 0; j < block; ++j) {
            x += static_cast<double>(target.samples[a_start + i + j]) * target.samples[a_start + i + j];
            y += static_cast<double>(candidate.samples[b_start + i + j]) * candidate.samples[b_start + i + j];
        }
        envelope += std::abs(std::log(std::max(floor, std::sqrt(x / block))) -
                             std::log(std::max(floor, std::sqrt(y / block))));
        ++envelope_count;
    }
    const auto short_loss = spectral_loss(target.samples, a_start, candidate.samples, b_start,
                                          frames, 512, target_stats.rms);
    const auto long_loss = spectral_loss(target.samples, a_start, candidate.samples, b_start,
                                         frames, 2048, target_stats.rms);
    const auto aligned_target_rms = segment_rms(target.samples, a_start, frames);
    const auto aligned_candidate_rms = segment_rms(candidate.samples, b_start, frames);
    return AlignedScore{lag_frames, frames, (short_loss + long_loss) / 2.0,
                        envelope / envelope_count,
                        20.0 * std::log10(aligned_candidate_rms / aligned_target_rms)};
}

ScoreResult score_aligned_resampled(const audio::MonoClip& target,
                                   const audio::MonoClip& candidate) {
    if (target.sample_rate == candidate.sample_rate) return score_aligned(target, candidate);
    if (target.sample_rate < 8000 || target.sample_rate > 192000 ||
        candidate.sample_rate < 8000 || candidate.sample_rate > 192000)
        return ScoreError::unsupported_rate;
    // A clipped source can fall below full scale after filtering; keep the raw-file check.
    if (stats(candidate.samples).clipped) return ScoreError::candidate_clipped;
    const auto converted = audio::resample_mono(candidate, target.sample_rate);
    if (std::holds_alternative<audio::ResampleError>(converted))
        return ScoreError::resampling_failed;
    return score_aligned(target, std::get<audio::MonoClip>(converted));
}

const char* describe(ScoreError error) noexcept {
    switch (error) {
    case ScoreError::rate_mismatch: return "sample rates differ";
    case ScoreError::unsupported_rate: return "analysis supports sample rates from 8 kHz to 192 kHz";
    case ScoreError::too_short: return "analysis requires at least 0.5 seconds of overlap";
    case ScoreError::duration_mismatch: return "durations differ by more than one second";
    case ScoreError::target_silent: return "target is nearly silent";
    case ScoreError::candidate_silent: return "candidate is nearly silent";
    case ScoreError::target_clipped: return "target has full-scale samples";
    case ScoreError::candidate_clipped: return "candidate has full-scale samples";
    case ScoreError::no_alignment: return "envelopes do not show a reliable same-performance alignment";
    case ScoreError::resampling_failed: return "candidate could not be resampled for analysis";
    }
    return "unknown aligned-score error";
}

} // namespace dwsm::matching
