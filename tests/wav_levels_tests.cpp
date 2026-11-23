#include "dwsm/audio/wav_levels.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <variant>

namespace {

void u16(std::string& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<char>(value & 0xff));
    bytes.push_back(static_cast<char>(value >> 8));
}

void u32(std::string& bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<char>((value >> shift) & 0xff));
    }
}

void chunk(std::string& bytes, const char* id, const std::string& contents) {
    bytes.append(id, 4);
    u32(bytes, static_cast<std::uint32_t>(contents.size()));
    bytes += contents;
    if (contents.size() & 1) {
        bytes.push_back('\0');
    }
}

std::string recording(const std::string& audio) {
    std::string format;
    u16(format, 1);
    u16(format, 2);
    u32(format, 48000);
    u32(format, 48000 * 4);
    u16(format, 4);
    u16(format, 16);
    std::string bytes("RIFF", 4);
    u32(bytes, 0);
    bytes += "WAVE";
    chunk(bytes, "JUNK", "x");
    chunk(bytes, "fmt ", format);
    chunk(bytes, "data", audio);
    const auto size = static_cast<std::uint32_t>(bytes.size() - 8);
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[4 + shift / 8] = static_cast<char>((size >> shift) & 0xff);
    }
    return bytes;
}

bool near(double actual, double expected, double tolerance = 0.0001) {
    return std::abs(actual - expected) < tolerance;
}

bool expect(bool result, const char* label) {
    if (!result) {
        std::cerr << "Failed: " << label << '\n';
    }
    return result;
}

dwsm::audio::WavLevelAnalysis analyze(const std::string& bytes) {
    std::istringstream stream(bytes, std::ios::binary);
    return dwsm::audio::analyze_wav_levels(stream);
}

} // namespace

int main() {
    bool ok = true;
    std::string samples;
    for (const int sample : {0, 0, 16384, -16384, -16384, 16384, 32767, -32768}) {
        u16(samples, static_cast<std::uint16_t>(sample));
    }
    const auto result = analyze(recording(samples));
    const auto* levels = std::get_if<dwsm::audio::WavLevels>(&result);
    ok &= expect(levels != nullptr, "valid stereo recording");
    if (levels) {
        ok &= expect(levels->info.frames == 4 && levels->info.data_offset > 44,
                     "data offset after padded metadata chunk");
        ok &= expect(near(levels->channels[0].rms, std::sqrt(0.375)) &&
                         near(levels->channels[1].rms, std::sqrt(0.375)),
                     "per-channel normalized RMS");
        ok &= expect(levels->channels[0].clipped_samples == 1 &&
                         levels->channels[1].clipped_samples == 1,
                     "full-scale PCM samples reported as clipped");
        ok &= expect(near(levels->channels[1].peak, 1.0) &&
                         near(levels->channels[0].dc_offset, 0.25),
                     "peak and DC offset");
        ok &= expect(levels->stereo_correlation &&
                         *levels->stereo_correlation < -0.9999,
                     "opposite channels are anti-correlated");
    }
    const auto empty = analyze(recording(""));
    ok &= expect(std::get_if<dwsm::audio::LevelsError>(&empty) &&
                     std::get<dwsm::audio::LevelsError>(empty) ==
                         dwsm::audio::LevelsError::empty_audio,
                 "empty audio rejected");
    return ok ? 0 : 1;
}
