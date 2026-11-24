#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/reference_score.hpp"
#include "dwsm/matching/candidate_quality.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: reference_score reference-guitar.wav candidate-wet.wav [--di same-take-di.wav]\n"
                     "Offline cross-performance mono PCM16 timbre summary; no hardware action.\n";
        return 0;
    }
    if (argc != 3 && !(argc == 5 && std::string_view(argv[3]) == "--di")) {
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
    std::optional<dwsm::audio::MonoClip> di_clip;
    if (argc == 5) {
        std::ifstream di_file(std::filesystem::path(argv[4]), std::ios::binary);
        if (!di_file) {
            std::cerr << "Cannot open DI WAV.\n";
            return 2;
        }
        auto decoded = dwsm::audio::read_mono_pcm16(di_file);
        if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&decoded)) {
            std::cerr << "DI: " << dwsm::audio::describe(*error) << '\n';
            return 2;
        }
        di_clip = std::get<dwsm::audio::MonoClip>(std::move(decoded));
    }
    const auto quality = dwsm::matching::assess_candidate_quality(
        score, di_clip ? &*di_clip : nullptr,
        di_clip ? &std::get<dwsm::audio::MonoClip>(b) : nullptr);
    std::cout << std::fixed << std::setprecision(4)
              << "Spectral-band distance: " << score.band_distance << '\n'
              << "Dynamics distance: " << score.dynamics_distance_db << " dB\n"
              << "Attack-density distance: " << score.onset_distance_hz << " /s\n"
              << "Candidate RMS level difference: " << score.level_difference_db << " dB\n"
              << "Reference/candidate dynamics: " << score.reference_dynamics_db << " / "
              << score.candidate_dynamics_db << " dB\n"
              << "Approximate summaries for isolated guitar; pitch, riff and recording conditions affect them.\n"
              << "These components are not a calibrated similarity percentage.\n";
    if (quality.much_quieter)
        std::cout << "Review: candidate is more than 12 dB quieter than reference.\n";
    if (quality.much_less_dynamic)
        std::cout << "Review: candidate has more than 6 dB less active-window dynamics.\n";
    if (quality.late_tail_db)
        std::cout << "Post-DI late-tail level: " << *quality.late_tail_db
                  << " dB relative to active wet audio.\n";
    if (quality.strong_late_tail)
        std::cout << "Review: strong late tail after the DI ends; audition for excess ambience.\n";
    return 0;
}
