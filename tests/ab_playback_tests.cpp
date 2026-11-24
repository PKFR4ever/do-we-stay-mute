#include "dwsm/audio/ab_playback.hpp"
#include "dwsm/audio/resample.hpp"

#include <cmath>
#include <iostream>
#include <numbers>
#include <sstream>
#include <variant>

int main() {
    dwsm::audio::MonoClip target{48000, std::vector<float>(48000)};
    auto candidate = target;
    for (std::size_t i = 0; i < target.samples.size(); ++i) {
        const float value = static_cast<float>(0.4 * std::sin(2.0 * std::numbers::pi * i / 240.0));
        target.samples[i] = value;
        candidate.samples[i] = value * 0.5f;
    }
    const auto prepared = dwsm::audio::prepare_ab_playback(target, candidate);
    if (!std::holds_alternative<dwsm::audio::MatchedPlayback>(prepared)) return 1;
    const auto& match = std::get<dwsm::audio::MatchedPlayback>(prepared);
    if (std::abs(match.target_gain * 0.4 / std::sqrt(2.0) - 0.1) > 1e-4 ||
        std::abs(match.candidate_gain * 0.2 / std::sqrt(2.0) - 0.1) > 1e-4 ||
        std::abs(match.original_level_difference_db + 6.0206) > 0.01 ||
        match.target != match.candidate) {
        std::cerr << "A/B level matching did not preserve equal audition level and original measurement\n";
        return 1;
    }
    std::stringstream wav(std::ios::in | std::ios::out | std::ios::binary);
    if (!dwsm::audio::write_mono_pcm16_wav(wav, match.sample_rate, match.target)) return 1;
    const auto decoded = dwsm::audio::read_mono_pcm16(wav);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(decoded) ||
        std::get<dwsm::audio::MonoClip>(decoded).samples.size() != target.samples.size()) {
        std::cerr << "Prepared playback WAV failed to round-trip\n";
        return 1;
    }
    candidate.samples[0] = 1.0f;
    const auto clipped = dwsm::audio::prepare_ab_playback(target, candidate);
    if (!std::holds_alternative<dwsm::audio::PlaybackPrepError>(clipped) ||
        std::get<dwsm::audio::PlaybackPrepError>(clipped) != dwsm::audio::PlaybackPrepError::clipping)
        return 1;
    candidate.samples[0] = 0.0f;
    const auto candidate_44100 = dwsm::audio::resample_mono(candidate, 44100);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(candidate_44100)) return 1;
    const auto mixed = dwsm::audio::prepare_ab_playback_resampled(
        target, std::get<dwsm::audio::MonoClip>(candidate_44100));
    if (!std::holds_alternative<dwsm::audio::MatchedPlayback>(mixed)) return 1;
    const auto& mixed_audio = std::get<dwsm::audio::MatchedPlayback>(mixed);
    if (mixed_audio.sample_rate != 48000 || mixed_audio.target.size() != 48000 ||
        mixed_audio.candidate.size() != 48000 ||
        std::abs(mixed_audio.original_level_difference_db + 6.0206) > 0.02) return 1;
    std::cout << "A/B playback preparation tests passed\n";
    return 0;
}
