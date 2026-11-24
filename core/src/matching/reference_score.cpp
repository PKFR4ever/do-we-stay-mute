#include "dwsm/matching/reference_score.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

namespace dwsm::matching {
namespace {

constexpr std::size_t fft_size = 2048;
constexpr double floor_energy = 1e-5;

void fft(std::vector<std::complex<double>>& values) {
    const auto n = values.size();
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

struct Profile {
    double rms{};
    bool clipped{};
    std::size_t active_count{};
    std::array<double, 8> bands{};
    double dynamics_db{};
    double onset_hz{};
};

double quantile(std::vector<double> values, double proportion) {
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(proportion * (values.size() - 1))];
}

Profile analyze(const audio::MonoClip& clip, double upper_hz) {
    Profile result;
    double squares = 0.0;
    for (const float sample : clip.samples) {
        squares += static_cast<double>(sample) * sample;
        result.clipped |= std::abs(sample) >= 0.999f;
    }
    result.rms = std::sqrt(squares / clip.samples.size());

    const std::size_t hop = std::max<std::size_t>(1, clip.sample_rate / 100); // 10 ms
    std::vector<double> levels;
    std::vector<double> crests;
    std::vector<std::size_t> active_starts;
    double max_window_rms = 0.0;
    for (std::size_t start = 0; start + fft_size <= clip.samples.size(); start += hop) {
        double sum = 0.0, peak = 0.0;
        for (std::size_t i = start; i < start + fft_size; ++i) {
            const double value = clip.samples[i];
            sum += value * value;
            peak = std::max(peak, std::abs(value));
        }
        const double rms = std::sqrt(sum / fft_size);
        levels.push_back(rms);
        crests.push_back(peak / std::max(rms, floor_energy));
        max_window_rms = std::max(max_window_rms, rms);
    }
    const double gate = std::max(0.003, max_window_rms * 0.1);
    std::vector<double> active_db;
    std::vector<double> active_crest_db;
    std::size_t onsets = 0;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (levels[i] < gate) continue;
        active_starts.push_back(i * hop);
        active_db.push_back(20.0 * std::log10(levels[i]));
        active_crest_db.push_back(20.0 * std::log10(crests[i]));
        if (i > 0 && levels[i] > levels[i - 1] * 1.8 &&
            levels[i] - levels[i - 1] > 0.01) ++onsets;
    }
    result.active_count = active_starts.size();
    if (result.active_count < 10) return result;
    result.dynamics_db = quantile(active_db, 0.9) - quantile(active_db, 0.1) +
                         quantile(active_crest_db, 0.5);
    result.onset_hz = static_cast<double>(onsets) * clip.sample_rate / clip.samples.size();

    std::vector<std::complex<double>> spectrum(fft_size);
    const std::size_t step = std::max<std::size_t>(1, (active_starts.size() + 255) / 256);
    std::size_t spectra = 0;
    for (std::size_t index = 0; index < active_starts.size(); index += step) {
        const auto start = active_starts[index];
        for (std::size_t i = 0; i < fft_size; ++i) {
            const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / (fft_size - 1));
            spectrum[i] = static_cast<double>(clip.samples[start + i]) * window;
        }
        fft(spectrum);
        std::array<double, 8> energy{};
        for (std::size_t bin = 1; bin <= fft_size / 2; ++bin) {
            const double hz = static_cast<double>(bin) * clip.sample_rate / fft_size;
            if (hz < 80.0 || hz >= upper_hz) continue;
            const double position = std::log(hz / 80.0) / std::log(upper_hz / 80.0);
            const auto band = std::min<std::size_t>(7, static_cast<std::size_t>(position * 8));
            energy[band] += std::norm(spectrum[bin]);
        }
        double total = 0.0;
        for (double value : energy) total += value;
        if (total <= 1e-12) continue;
        for (std::size_t band = 0; band < 8; ++band) result.bands[band] += energy[band] / total;
        ++spectra;
    }
    if (spectra) for (auto& band : result.bands) band /= spectra;
    return result;
}

} // namespace

ReferencePreparation prepare_reference(const audio::MonoClip& reference,
                                       std::uint32_t candidate_sample_rate) {
    if (reference.sample_rate < 8000 || reference.sample_rate > 192000 ||
        candidate_sample_rate < 8000 || candidate_sample_rate > 192000)
        return ReferenceError::unsupported_rate;
    if (reference.samples.size() < reference.sample_rate / 2)
        return ReferenceError::too_short;
    const double upper_hz = std::min({8000.0, reference.sample_rate * 0.45,
                                     candidate_sample_rate * 0.45});
    const auto a = analyze(reference, upper_hz);
    if (a.rms < 0.001) return ReferenceError::reference_silent;
    if (a.clipped) return ReferenceError::reference_clipped;
    if (a.active_count < 10)
        return ReferenceError::insufficient_active_audio;
    return PreparedReference{candidate_sample_rate, upper_hz, a.rms,
                             a.dynamics_db, a.onset_hz, a.bands};
}

ReferenceResult score_reference(const PreparedReference& reference,
                                const audio::MonoClip& candidate) {
    if (candidate.sample_rate != reference.candidate_sample_rate)
        return ReferenceError::candidate_rate_mismatch;
    if (candidate.samples.size() < candidate.sample_rate / 2)
        return ReferenceError::too_short;
    const auto b = analyze(candidate, reference.upper_hz);
    if (b.rms < 0.001) return ReferenceError::candidate_silent;
    if (b.clipped) return ReferenceError::candidate_clipped;
    if (b.active_count < 10) return ReferenceError::insufficient_active_audio;
    double band_distance = 0.0;
    for (std::size_t i = 0; i < 8; ++i)
        band_distance += std::abs(std::log(reference.bands[i] + floor_energy) -
                                  std::log(b.bands[i] + floor_energy));
    return ReferenceScore{band_distance / 8.0,
                          std::abs(reference.dynamics_db - b.dynamics_db),
                          std::abs(reference.onset_hz - b.onset_hz),
                          20.0 * std::log10(b.rms / reference.rms),
                          reference.dynamics_db, b.dynamics_db,
                          reference.bands, b.bands};
}

ReferenceResult score_reference(const audio::MonoClip& reference,
                                const audio::MonoClip& candidate) {
    const auto prepared = prepare_reference(reference, candidate.sample_rate);
    if (const auto* error = std::get_if<ReferenceError>(&prepared)) return *error;
    return score_reference(std::get<PreparedReference>(prepared), candidate);
}

const char* describe(ReferenceError error) noexcept {
    switch (error) {
    case ReferenceError::unsupported_rate: return "sample rates must be between 8 kHz and 192 kHz";
    case ReferenceError::candidate_rate_mismatch: return "candidate rate differs from prepared reference";
    case ReferenceError::too_short: return "both clips must contain at least 0.5 seconds";
    case ReferenceError::reference_silent: return "reference is nearly silent";
    case ReferenceError::candidate_silent: return "candidate is nearly silent";
    case ReferenceError::reference_clipped: return "reference contains full-scale samples";
    case ReferenceError::candidate_clipped: return "candidate contains full-scale samples";
    case ReferenceError::insufficient_active_audio: return "not enough active guitar audio";
    }
    return "unknown reference-score error";
}

} // namespace dwsm::matching
