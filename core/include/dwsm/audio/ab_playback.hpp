#pragma once

#include "dwsm/audio/mono_clip.hpp"

#include <cstdint>
#include <ostream>
#include <variant>
#include <vector>

namespace dwsm::audio {

struct MatchedPlayback {
    std::uint32_t sample_rate{};
    std::vector<std::int16_t> target;
    std::vector<std::int16_t> candidate;
    double target_gain{};
    double candidate_gain{};
    double original_level_difference_db{}; // candidate relative to target
};

enum class PlaybackPrepError {
    rate_mismatch,
    silence,
    clipping,
    invalid_rate,
    resampling_failed,
};

using PlaybackPrepResult = std::variant<MatchedPlayback, PlaybackPrepError>;

// Match to the quieter input, capped at -20 dBFS RMS, without amplification.
// Neither source WAV is changed.
PlaybackPrepResult prepare_ab_playback(const MonoClip& target, const MonoClip& candidate);
// Convert a different-rate candidate for a common-rate audition; source clips stay unchanged.
PlaybackPrepResult prepare_ab_playback_resampled(const MonoClip& target,
                                                const MonoClip& candidate);
bool write_mono_pcm16_wav(std::ostream& stream, std::uint32_t rate,
                          const std::vector<std::int16_t>& samples);
const char* describe(PlaybackPrepError error) noexcept;

} // namespace dwsm::audio
