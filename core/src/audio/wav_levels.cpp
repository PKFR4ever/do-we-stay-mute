#include "dwsm/audio/wav_levels.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dwsm::audio {
namespace {

struct Accumulator {
    double peak{};
    double sum{};
    double square_sum{};
    std::uint64_t clipped{};
};

constexpr std::size_t max_channels = 8;
constexpr std::size_t block_frames = 4096;

} // namespace

WavLevelAnalysis analyze_wav_levels(std::istream& stream) {
    const auto inspected = inspect_wav(stream);
    if (const auto* error = std::get_if<WavError>(&inspected)) {
        return *error;
    }
    const auto info = std::get<WavInfo>(inspected);
    if (info.format_tag != 1 || info.bits_per_sample != 16) {
        return LevelsError::unsupported_sample_format;
    }
    if (info.channels > max_channels) {
        return LevelsError::unsupported_channel_count;
    }
    if (info.frames == 0) {
        return LevelsError::empty_audio;
    }

    stream.clear();
    stream.seekg(static_cast<std::streamoff>(info.data_offset), std::ios::beg);
    if (!stream) {
        return LevelsError::unreadable_audio;
    }

    std::array<unsigned char, block_frames * max_channels * 2> bytes{};
    std::vector<Accumulator> sums(info.channels);
    double stereo_product_sum = 0.0;
    std::uint64_t remaining = info.frames;
    while (remaining > 0) {
        const auto frames = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, block_frames));
        const auto byte_count = frames * info.channels * 2;
        if (!stream.read(reinterpret_cast<char*>(bytes.data()),
                         static_cast<std::streamsize>(byte_count))) {
            return LevelsError::unreadable_audio;
        }
        for (std::size_t frame = 0; frame < frames; ++frame) {
            double stereo_left = 0.0;
            double stereo_right = 0.0;
            for (std::size_t channel = 0; channel < info.channels; ++channel) {
                const auto index = (frame * info.channels + channel) * 2;
                const auto unsigned_sample = static_cast<int>(bytes[index]) |
                                             (static_cast<int>(bytes[index + 1]) << 8);
                const int sample = unsigned_sample < 32768 ? unsigned_sample : unsigned_sample - 65536;
                const double normalized = static_cast<double>(sample) / 32768.0;
                auto& sum = sums[channel];
                sum.peak = std::max(sum.peak, std::abs(normalized));
                sum.sum += normalized;
                sum.square_sum += normalized * normalized;
                if (std::abs(sample) >= 32767) {
                    ++sum.clipped;
                }
                if (channel == 0) {
                    stereo_left = normalized;
                } else if (channel == 1) {
                    stereo_right = normalized;
                }
            }
            if (info.channels == 2) {
                stereo_product_sum += stereo_left * stereo_right;
            }
        }
        remaining -= frames;
    }

    WavLevels result{info, {}, std::nullopt};
    result.channels.reserve(info.channels);
    const auto count = static_cast<double>(info.frames);
    for (const auto& sum : sums) {
        result.channels.push_back({sum.peak, std::sqrt(sum.square_sum / count),
                                   sum.sum / count, sum.clipped});
    }
    if (info.channels == 2) {
        const auto& left = sums[0];
        const auto& right = sums[1];
        const double left_variance = std::max(0.0, left.square_sum - left.sum * left.sum / count);
        const double right_variance = std::max(0.0, right.square_sum - right.sum * right.sum / count);
        const double denominator = std::sqrt(left_variance * right_variance);
        if (denominator > 0.0) {
            const double covariance = stereo_product_sum - left.sum * right.sum / count;
            result.stereo_correlation = std::clamp(covariance / denominator, -1.0, 1.0);
        }
    }
    return result;
}

const char* describe(LevelsError error) noexcept {
    switch (error) {
    case LevelsError::unsupported_sample_format: return "level analysis currently requires 16-bit PCM";
    case LevelsError::unsupported_channel_count: return "level analysis supports up to 8 channels";
    case LevelsError::empty_audio: return "WAV contains no audio frames";
    case LevelsError::unreadable_audio: return "audio data could not be read";
    }
    return "unknown level-analysis error";
}

} // namespace dwsm::audio
