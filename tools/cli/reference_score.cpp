#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/candidate_quality.hpp"
#include "dwsm/matching/reference_score.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: reference_score reference-guitar.wav candidate1.wav [candidate2.wav ...]\n"
                     "       reference_score reference-guitar.wav candidate-wet.wav --di same-take-di.wav\n"
                     "Offline cross-performance mono PCM16 timbre summary; no hardware action.\n";
        return 0;
    }
    const bool has_di = argc == 5 && std::string_view(argv[3]) == "--di";
    if (argc < 3 || argc > 34 ||
        (argc > 3 && std::string_view(argv[3]) == "--di" && !has_di)) {
        std::cerr << "Expected a reference and 1..32 candidate WAV paths. Try --help.\n";
        return 2;
    }
    const int candidate_end = has_di ? 3 : argc;
    std::ifstream a_file(std::filesystem::path(argv[1]), std::ios::binary);
    if (!a_file) {
        std::cerr << "Cannot open reference WAV.\n";
        return 2;
    }
    const auto decoded_reference = dwsm::audio::read_mono_pcm16(a_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&decoded_reference)) {
        std::cerr << "Reference: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    const auto& reference = std::get<dwsm::audio::MonoClip>(decoded_reference);
    std::optional<dwsm::audio::MonoClip> di_clip;
    if (has_di) {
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
    std::map<std::uint32_t, dwsm::matching::PreparedReference> prepared;
    for (int index = 2; index < candidate_end; ++index) {
        std::ifstream b_file(std::filesystem::path(argv[index]), std::ios::binary);
        if (!b_file) {
            std::cerr << "Cannot open candidate WAV: " << argv[index] << '\n';
            return 2;
        }
        const auto decoded = dwsm::audio::read_mono_pcm16(b_file);
        if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&decoded)) {
            std::cerr << "Candidate " << argv[index] << ": "
                      << dwsm::audio::describe(*error) << '\n';
            return 2;
        }
        const auto& candidate = std::get<dwsm::audio::MonoClip>(decoded);
        auto found = prepared.find(candidate.sample_rate);
        if (found == prepared.end()) {
            const auto result = dwsm::matching::prepare_reference(reference,
                                                                    candidate.sample_rate);
            if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&result)) {
                std::cerr << "Cannot prepare reference: "
                          << dwsm::matching::describe(*error) << '\n';
                return 2;
            }
            found = prepared.emplace(candidate.sample_rate,
                std::get<dwsm::matching::PreparedReference>(result)).first;
        }
        const auto result = dwsm::matching::score_reference(found->second, candidate);
        if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&result)) {
            std::cerr << "Cannot score " << argv[index] << ": "
                      << dwsm::matching::describe(*error) << '\n';
            return 2;
        }
        const auto& score = std::get<dwsm::matching::ReferenceScore>(result);
        const auto quality = dwsm::matching::assess_candidate_quality(
            score, di_clip ? &*di_clip : nullptr, di_clip ? &candidate : nullptr);
        if (candidate_end > 3) std::cout << "Candidate: " << argv[index] << '\n';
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
        if (index + 1 < candidate_end) std::cout << '\n';
    }
    return 0;
}
