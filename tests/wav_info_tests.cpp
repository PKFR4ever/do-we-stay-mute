#include "dwsm/audio/wav_info.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <variant>

namespace {

void append_u16(std::string& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<char>(value & 0xff));
    bytes.push_back(static_cast<char>((value >> 8) & 0xff));
}

void append_u32(std::string& bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<char>((value >> shift) & 0xff));
    }
}

void append_chunk(std::string& bytes, const char* id, const std::string& payload) {
    bytes.append(id, 4);
    append_u32(bytes, static_cast<std::uint32_t>(payload.size()));
    bytes += payload;
    if (payload.size() & 1) {
        bytes.push_back('\0');
    }
}

std::string wav(std::uint16_t format = 1, std::uint16_t alignment = 4,
                bool include_audio = true) {
    std::string format_bytes;
    append_u16(format_bytes, format);
    append_u16(format_bytes, 2);
    append_u32(format_bytes, 44100);
    append_u32(format_bytes, 44100 * alignment);
    append_u16(format_bytes, alignment);
    append_u16(format_bytes, 16);

    std::string bytes("RIFF", 4);
    append_u32(bytes, 0);
    bytes += "WAVE";
    append_chunk(bytes, "JUNK", "x");
    append_chunk(bytes, "fmt ", format_bytes);
    if (include_audio) {
        append_chunk(bytes, "data", std::string(8, '\0'));
    }
    const auto riff_size = static_cast<std::uint32_t>(bytes.size() - 8);
    for (int shift = 0; shift < 32; shift += 8) {
        bytes[4 + shift / 8] = static_cast<char>((riff_size >> shift) & 0xff);
    }
    return bytes;
}

dwsm::audio::WavInspection inspect(const std::string& bytes) {
    std::istringstream stream(bytes, std::ios::binary);
    return dwsm::audio::inspect_wav(stream);
}

bool expect(bool condition, const char* scenario) {
    if (!condition) {
        std::cerr << "Failed: " << scenario << '\n';
    }
    return condition;
}

bool is_error(const dwsm::audio::WavInspection& inspected, dwsm::audio::WavError error) {
    const auto* actual = std::get_if<dwsm::audio::WavError>(&inspected);
    return actual && *actual == error;
}

} // namespace

int main() {
    using dwsm::audio::WavError;
    using dwsm::audio::WavInfo;
    bool ok = true;

    const auto valid = inspect(wav());
    const auto* info = std::get_if<WavInfo>(&valid);
    ok &= expect(info && info->channels == 2 && info->sample_rate == 44100 &&
                     info->bits_per_sample == 16 && info->frames == 2,
                 "valid PCM with padded unknown chunk");

    auto truncated = wav();
    truncated.pop_back();
    ok &= expect(is_error(inspect(truncated), WavError::truncated), "truncated data chunk");
    ok &= expect(is_error(inspect(wav(1, 2)), WavError::invalid_audio_format),
                 "invalid block alignment");
    ok &= expect(is_error(inspect(wav(6)), WavError::unsupported_format),
                 "unsupported encoding");
    ok &= expect(is_error(inspect(wav(1, 4, false)), WavError::missing_audio),
                 "missing audio chunk");
    ok &= expect(is_error(inspect("not a wave file"), WavError::invalid_container),
                 "invalid RIFF container");
    return ok ? 0 : 1;
}
