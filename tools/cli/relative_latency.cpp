#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/relative_latency.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <variant>

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: relative_latency dry.wav wet.wav\n"
                     "Estimate relative envelope delay from same-take, synchronized mono PCM16 captures.\n"
                     "Positive lag means wet follows dry. This is not USB round-trip latency.\n";
        return 0;
    }
    if (argc != 3) {
        std::cerr << "Expected dry and wet WAV paths. Try --help.\n";
        return 2;
    }
    std::ifstream dry_file(std::filesystem::path(argv[1]), std::ios::binary);
    std::ifstream wet_file(std::filesystem::path(argv[2]), std::ios::binary);
    if (!dry_file || !wet_file) {
        std::cerr << "Cannot open one or both WAV files.\n";
        return 2;
    }
    const auto dry = dwsm::audio::read_mono_pcm16(dry_file);
    const auto wet = dwsm::audio::read_mono_pcm16(wet_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&dry)) {
        std::cerr << "Dry: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&wet)) {
        std::cerr << "Wet: " << dwsm::audio::describe(*error) << '\n';
        return 2;
    }
    const auto& dry_clip = std::get<dwsm::audio::MonoClip>(dry);
    const auto result = dwsm::matching::estimate_relative_latency(
        dry_clip, std::get<dwsm::audio::MonoClip>(wet));
    if (const auto* error = std::get_if<dwsm::matching::LatencyError>(&result)) {
        std::cerr << "Cannot estimate: " << dwsm::matching::describe(*error) << '\n';
        return 2;
    }
    const auto& estimate = std::get<dwsm::matching::RelativeLatency>(result);
    std::cout << std::fixed << std::setprecision(2)
              << "Wet relative to dry: " << estimate.wet_lag_frames << " frames ("
              << 1000.0 * estimate.wet_lag_frames / dry_clip.sample_rate << " ms)\n"
              << "Envelope correlation: peak " << estimate.peak_correlation
              << ", zero lag " << estimate.zero_lag_correlation
              << ", off-peak margin " << estimate.off_peak_margin << "\n"
              << "Two-second windows agreeing within 3 ms: "
              << estimate.consistent_windows << '/' << estimate.total_windows << "\n"
              << "Approximate same-capture envelope lag only; not a reamp round-trip measurement.\n";
    if (estimate.total_windows > 1 && estimate.consistent_windows != estimate.total_windows)
        std::cout << "Window lag varies; do not infer a fixed processing latency.\n";
    return 0;
}
