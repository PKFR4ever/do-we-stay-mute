#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/reference_score.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <variant>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: reference_score reference-guitar.wav candidate-wet.wav\n"
                     "Offline cross-performance mono PCM16 timbre summary; no hardware action.\n";
        return 0;
    }
    if (argc != 3) {
        std::cerr << "Expected reference and candidate WAV paths. Try --help.\n";
        return 2;
    }
    std::ifstream a_file(std::filesystem::path(argv[1]), std::ios::binary);
    std::ifstream b_file(std::filesystem::path(argv[2]), std::ios::binary);
    if (!a_file || !b_file) {
        std::cerr << "Cannot open one or both WAV files.\n";
        return 2;
    }
    const auto a = dwsm::audio::read_mono_pcm16(a_file);
    const auto b = dwsm::audio::read_mono_pcm16(b_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&a)) {
        std::cerr << "Reference: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&b)) {
        std::cerr << "Candidate: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    const auto result = dwsm::matching::score_reference(std::get<dwsm::audio::MonoClip>(a),
                                                         std::get<dwsm::audio::MonoClip>(b));
    if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&result)) {
        std::cerr << "Cannot score: " << dwsm::matching::describe(*error) << '\n';
        return 2;
    }
    const auto& score = std::get<dwsm::matching::ReferenceScore>(result);
    std::cout << std::fixed << std::setprecision(4)
              << "Spectral-band distance: " << score.band_distance << '\n'
              << "Dynamics distance: " << score.dynamics_distance_db << " dB\n"
              << "Attack-density distance: " << score.onset_distance_hz << " /s\n"
              << "Candidate RMS level difference: " << score.level_difference_db << " dB\n"
              << "Approximate summaries for isolated guitar; pitch, riff and recording conditions affect them.\n"
              << "These components are not a calibrated similarity percentage.\n";
    return 0;
}
