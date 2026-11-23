#include "dwsm/audio/wav_levels.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>
#include <variant>

namespace {

double dbfs(double amplitude) {
    return amplitude > 0.0 ? 20.0 * std::log10(amplitude)
                           : -std::numeric_limits<double>::infinity();
}

bool read_levels(const char* path, dwsm::audio::WavLevels& levels) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Cannot open WAV: " << path << '\n';
        return false;
    }
    const auto result = dwsm::audio::analyze_wav_levels(file);
    if (const auto* error = std::get_if<dwsm::audio::WavError>(&result)) {
        std::cerr << "Invalid WAV: " << dwsm::audio::describe(*error) << '\n';
        return false;
    }
    if (const auto* error = std::get_if<dwsm::audio::LevelsError>(&result)) {
        std::cerr << "Cannot analyze WAV: " << dwsm::audio::describe(*error) << '\n';
        return false;
    }
    levels = std::get<dwsm::audio::WavLevels>(result);
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: wav_levels <file.wav> [--baseline <quiet.wav>]\n"
                     "Analyze 16-bit PCM WAV levels without device access.\n"
                     "A baseline is a separate quiet recording with matching rate and channels.\n";
        return 0;
    }
    if ((argc != 2 && argc != 4) ||
        (argc == 4 && std::string_view(argv[2]) != "--baseline")) {
        std::cerr << "Usage: wav_levels <file.wav> [--baseline <quiet.wav>]\n";
        return 2;
    }

    dwsm::audio::WavLevels levels;
    if (!read_levels(argv[1], levels)) {
        return 1;
    }
    dwsm::audio::WavLevels baseline;
    if (argc == 4) {
        if (!read_levels(argv[3], baseline)) {
            return 1;
        }
        if (baseline.info.sample_rate != levels.info.sample_rate ||
            baseline.info.channels != levels.info.channels) {
            std::cerr << "Baseline must have the same sample rate and channel count.\n";
            return 1;
        }
    }

    std::cout << std::fixed << std::setprecision(3)
              << "Frames: " << levels.info.frames << ", duration: "
              << levels.info.duration_seconds << " s, rate: " << levels.info.sample_rate
              << " Hz, channels: " << levels.info.channels << '\n';
    for (std::size_t channel = 0; channel < levels.channels.size(); ++channel) {
        const auto& value = levels.channels[channel];
        std::cout << "Channel " << channel + 1 << ": peak " << dbfs(value.peak)
                  << " dBFS, RMS " << dbfs(value.rms) << " dBFS, DC "
                  << value.dc_offset << ", clipped samples " << value.clipped_samples << '\n';
        if (argc == 4) {
            const auto& quiet = baseline.channels[channel];
            std::cout << "  Baseline RMS " << dbfs(quiet.rms) << " dBFS";
            if (quiet.rms > 0.0 && value.rms > 0.0) {
                std::cout << "; recording/baseline " << dbfs(value.rms / quiet.rms)
                          << " dB";
            }
            std::cout << '\n';
        }
    }
    if (levels.stereo_correlation) {
        std::cout << "Stereo correlation: " << *levels.stereo_correlation << '\n';
    } else if (levels.info.channels == 2) {
        std::cout << "Stereo correlation: undefined (constant channel)\n";
    }
    return 0;
}
