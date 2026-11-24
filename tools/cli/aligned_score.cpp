#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/aligned_score.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <variant>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: aligned_score target-wet.wav candidate-wet.wav\n"
                     "Offline same-performance mono PCM16 comparison; no hardware action.\n";
        return 0;
    }
    if (argc != 3) {
        std::cerr << "Expected target and candidate WAV paths. Try --help.\n";
        return 2;
    }
    std::ifstream target_file(std::filesystem::path(argv[1]), std::ios::binary);
    std::ifstream candidate_file(std::filesystem::path(argv[2]), std::ios::binary);
    if (!target_file || !candidate_file) {
        std::cerr << "Cannot open one or both WAV files.\n";
        return 2;
    }
    const auto target = dwsm::audio::read_mono_pcm16(target_file);
    const auto candidate = dwsm::audio::read_mono_pcm16(candidate_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&target)) {
        std::cerr << "Target: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&candidate)) {
        std::cerr << "Candidate: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    const auto& target_clip = std::get<dwsm::audio::MonoClip>(target);
    const auto& candidate_clip = std::get<dwsm::audio::MonoClip>(candidate);
    const auto result = dwsm::matching::score_aligned_resampled(target_clip, candidate_clip);
    if (const auto* error = std::get_if<dwsm::matching::ScoreError>(&result)) {
        std::cerr << "Cannot score: " << dwsm::matching::describe(*error) << '\n';
        return 2;
    }
    const auto& score = std::get<dwsm::matching::AlignedScore>(result);
    if (target_clip.sample_rate != candidate_clip.sample_rate)
        std::cout << "Candidate resampled for analysis from " << candidate_clip.sample_rate
                  << " Hz to " << target_clip.sample_rate << " Hz; source files unchanged.\n";
    std::cout << std::fixed << std::setprecision(4)
              << "Candidate lag: " << score.candidate_lag_frames << " frames\n"
              << "Overlap: " << score.overlap_frames << " frames\n"
              << "Spectral loss: " << score.spectral_loss << " (lower is closer)\n"
              << "Envelope loss: " << score.envelope_loss << " (lower is closer)\n"
              << "Candidate RMS level difference: " << score.level_difference_db << " dB\n"
              << "These are component distances, not a similarity percentage.\n";
    return 0;
}
