#include "dwsm/audio/resample.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace dwsm::audio {
namespace {

constexpr std::size_t max_frames = 12'000'000;
constexpr int base_radius = 24;

double sinc(double x) {
    if (std::abs(x) < 1e-12) return 1.0;
    const double radians = std::numbers::pi * x;
    return std::sin(radians) / radians;
}

double blackman(double distance, int radius) {
    const double phase = std::numbers::pi * distance / radius;
    return 0.42 + 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
}

} // namespace

ResampleResult resample_mono(const MonoClip& source, std::uint32_t target_rate) {
    if (source.sample_rate < 8000 || source.sample_rate > 192000 ||
        target_rate < 8000 || target_rate > 192000)
        return ResampleError::unsupported_rate;
    if (source.samples.empty()) return ResampleError::empty_audio;
    if (source.samples.size() > max_frames) return ResampleError::too_long;
    for (float sample : source.samples)
        if (!std::isfinite(sample)) return ResampleError::nonfinite_sample;

    const auto count = (static_cast<std::uint64_t>(source.samples.size()) * target_rate +
                        source.sample_rate / 2) / source.sample_rate;
    if (count == 0) return ResampleError::empty_audio;
    if (count > max_frames) return ResampleError::too_long;
    if (source.sample_rate == target_rate) return source;

    MonoClip output{target_rate, {}};
    output.samples.resize(static_cast<std::size_t>(count));
    const double cutoff = std::min(1.0, static_cast<double>(target_rate) / source.sample_rate);
    const int radius = static_cast<int>(std::ceil(base_radius / cutoff));
    for (std::size_t frame = 0; frame < output.samples.size(); ++frame) {
        const double position = static_cast<double>(frame) * source.sample_rate / target_rate;
        const auto center = static_cast<std::int64_t>(std::floor(position));
        const auto first = std::max<std::int64_t>(0, center - radius + 1);
        const auto last = std::min<std::int64_t>(
            static_cast<std::int64_t>(source.samples.size()) - 1, center + radius);
        double sum = 0.0;
        double weight_sum = 0.0;
        for (auto index = first; index <= last; ++index) {
            const double distance = position - static_cast<double>(index);
            const double weight = cutoff * sinc(cutoff * distance) * blackman(distance, radius);
            sum += static_cast<double>(source.samples[static_cast<std::size_t>(index)]) * weight;
            weight_sum += weight;
        }
        output.samples[frame] = static_cast<float>(sum / weight_sum);
    }
    return output;
}

const char* describe(ResampleError error) noexcept {
    switch (error) {
    case ResampleError::unsupported_rate: return "sample rate must be between 8 kHz and 192 kHz";
    case ResampleError::empty_audio: return "cannot resample an empty clip";
    case ResampleError::nonfinite_sample: return "clip contains a non-finite sample";
    case ResampleError::too_long: return "resampled clip exceeds the 12-million-frame analysis limit";
    }
    return "unknown resampling error";
}

} // namespace dwsm::audio
