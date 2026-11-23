#include "dwsm/audio/wav_info.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <variant>

int main(int argc, char* argv[]) {
    if (argc != 2 || std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: wav_probe <file.wav>\n"
                     "Inspect RIFF/WAVE metadata before a DI or reference test.\n";
        return argc == 2 ? 0 : 2;
    }
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) {
        std::cerr << "Cannot open WAV file.\n";
        return 1;
    }
    const auto inspected = dwsm::audio::inspect_wav(file);
    if (const auto* error = std::get_if<dwsm::audio::WavError>(&inspected)) {
        std::cerr << "Invalid WAV: " << dwsm::audio::describe(*error) << '\n';
        return 1;
    }
    const auto& info = std::get<dwsm::audio::WavInfo>(inspected);
    std::cout << "Encoding: " << (info.format_tag == 1 ? "PCM" : "IEEE float") << '\n'
              << "Channels: " << info.channels << '\n'
              << "Sample rate: " << info.sample_rate << " Hz\n"
              << "Sample depth: " << info.bits_per_sample << " bits\n"
              << "Frames: " << info.frames << '\n'
              << "Duration: " << std::fixed << std::setprecision(3) << info.duration_seconds
              << " s\n";
    return 0;
}
