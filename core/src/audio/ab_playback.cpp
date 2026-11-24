#include "dwsm/audio/ab_playback.hpp"
#include "dwsm/audio/resample.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dwsm::audio {
namespace {

struct Stats { double rms{}; bool clipped{}; };

Stats stats(const std::vector<float>& samples) {
    double squares = 0.0;
    bool clipped = false;
    for (float sample : samples) {
        squares += static_cast<double>(sample) * sample;
        clipped |= !std::isfinite(sample) || std::abs(sample) >= 0.999f;
    }
    return {samples.empty() ? 0.0 : std::sqrt(squares / samples.size()), clipped};
}

std::vector<std::int16_t> scale(const std::vector<float>& samples, double gain) {
    std::vector<std::int16_t> output;
    output.reserve(samples.size());
    for (float sample : samples) {
        const double value = std::clamp(static_cast<double>(sample) * gain * 32768.0,
                                        -32768.0, 32767.0);
        output.push_back(static_cast<std::int16_t>(std::lround(value)));
    }
    return output;
}

void write_u16(std::ostream& stream, std::uint16_t value) {
    stream.put(static_cast<char>(value & 0xff));
    stream.put(static_cast<char>((value >> 8) & 0xff));
}
void write_u32(std::ostream& stream, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) stream.put(static_cast<char>((value >> (i * 8)) & 0xff));
}

} // namespace

PlaybackPrepResult prepare_ab_playback(const MonoClip& target, const MonoClip& candidate) {
    if (target.sample_rate != candidate.sample_rate) return PlaybackPrepError::rate_mismatch;
    if (target.sample_rate < 8000 || target.sample_rate > 192000)
        return PlaybackPrepError::invalid_rate;
    const auto a = stats(target.samples);
    const auto b = stats(candidate.samples);
    if (a.rms < 0.001 || b.rms < 0.001) return PlaybackPrepError::silence;
    if (a.clipped || b.clipped) return PlaybackPrepError::clipping;
    const double common_rms = std::min({a.rms, b.rms, 0.1}); // -20 dBFS RMS audition ceiling
    const double a_gain = common_rms / a.rms;
    const double b_gain = common_rms / b.rms;
    return MatchedPlayback{target.sample_rate, scale(target.samples, a_gain),
                           scale(candidate.samples, b_gain), a_gain, b_gain,
                           20.0 * std::log10(b.rms / a.rms)};
}

PlaybackPrepResult prepare_ab_playback_resampled(const MonoClip& target,
                                                const MonoClip& candidate) {
    if (target.sample_rate == candidate.sample_rate)
        return prepare_ab_playback(target, candidate);
    if (target.sample_rate < 8000 || target.sample_rate > 192000 ||
        candidate.sample_rate < 8000 || candidate.sample_rate > 192000)
        return PlaybackPrepError::invalid_rate;
    if (stats(candidate.samples).clipped) return PlaybackPrepError::clipping;
    const auto converted = resample_mono(candidate, target.sample_rate);
    if (std::holds_alternative<ResampleError>(converted))
        return PlaybackPrepError::resampling_failed;
    return prepare_ab_playback(target, std::get<MonoClip>(converted));
}

bool write_mono_pcm16_wav(std::ostream& stream, std::uint32_t rate,
                          const std::vector<std::int16_t>& samples) {
    if (rate == 0 || rate > std::numeric_limits<std::uint32_t>::max() / 2 ||
        samples.size() > (std::numeric_limits<std::uint32_t>::max() - 36) / 2)
        return false;
    const auto data_bytes = static_cast<std::uint32_t>(samples.size() * 2);
    stream.write("RIFF", 4);
    write_u32(stream, data_bytes + 36);
    stream.write("WAVEfmt ", 8);
    write_u32(stream, 16);
    write_u16(stream, 1);
    write_u16(stream, 1);
    write_u32(stream, rate);
    write_u32(stream, rate * 2);
    write_u16(stream, 2);
    write_u16(stream, 16);
    stream.write("data", 4);
    write_u32(stream, data_bytes);
    for (const auto sample : samples) write_u16(stream, static_cast<std::uint16_t>(sample));
    return static_cast<bool>(stream);
}

const char* describe(PlaybackPrepError error) noexcept {
    switch (error) {
    case PlaybackPrepError::rate_mismatch: return "sample rates differ";
    case PlaybackPrepError::silence: return "one audio file is nearly silent";
    case PlaybackPrepError::clipping: return "one audio file contains full-scale or invalid samples";
    case PlaybackPrepError::invalid_rate: return "playback supports 8 kHz to 192 kHz";
    case PlaybackPrepError::resampling_failed: return "candidate could not be resampled for playback";
    }
    return "unknown playback preparation error";
}

} // namespace dwsm::audio
