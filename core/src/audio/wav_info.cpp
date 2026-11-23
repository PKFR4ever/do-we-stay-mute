#include "dwsm/audio/wav_info.hpp"

#include <array>
#include <cstring>
#include <limits>

namespace dwsm::audio {
namespace {

bool read_bytes(std::istream& stream, char* buffer, std::streamsize count) {
    return static_cast<bool>(stream.read(buffer, count));
}

std::uint16_t u16(const char* data) {
    return static_cast<std::uint16_t>(static_cast<unsigned char>(data[0])) |
           static_cast<std::uint16_t>(static_cast<unsigned char>(data[1]) << 8);
}

std::uint32_t u32(const char* data) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(data[0])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(data[3])) << 24);
}

bool id_is(const char* actual, const char* expected) {
    return std::memcmp(actual, expected, 4) == 0;
}

} // namespace

WavInspection inspect_wav(std::istream& stream) {
    stream.clear();
    stream.seekg(0, std::ios::end);
    const auto end = stream.tellg();
    if (end < 0) {
        return WavError::unreadable;
    }
    const auto file_size = static_cast<std::uint64_t>(end);
    if (file_size < 12) {
        return WavError::truncated;
    }
    stream.seekg(0, std::ios::beg);
    std::array<char, 12> header{};
    if (!read_bytes(stream, header.data(), header.size())) {
        return WavError::unreadable;
    }
    if (!id_is(header.data(), "RIFF") || !id_is(header.data() + 8, "WAVE")) {
        return WavError::invalid_container;
    }
    const auto riff_end = static_cast<std::uint64_t>(u32(header.data() + 4)) + 8;
    if (riff_end > file_size) {
        return WavError::truncated;
    }
    if (riff_end < 12) {
        return WavError::invalid_container;
    }

    bool has_format = false;
    bool has_audio = false;
    std::uint16_t format_tag = 0;
    std::uint16_t channels = 0;
    std::uint32_t sample_rate = 0;
    std::uint32_t byte_rate = 0;
    std::uint16_t block_align = 0;
    std::uint16_t bits_per_sample = 0;
    std::uint32_t audio_bytes = 0;
    std::uint64_t data_offset = 0;
    std::uint64_t offset = 12;

    while (offset + 8 <= riff_end) {
        stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
        std::array<char, 8> chunk{};
        if (!read_bytes(stream, chunk.data(), chunk.size())) {
            return WavError::truncated;
        }
        const auto size = static_cast<std::uint64_t>(u32(chunk.data() + 4));
        const auto next = offset + 8 + size + (size & 1);
        if (next > riff_end || next > file_size) {
            return WavError::truncated;
        }
        if (id_is(chunk.data(), "fmt ") && !has_format) {
            if (size < 16) {
                return WavError::invalid_audio_format;
            }
            std::array<char, 16> fmt{};
            if (!read_bytes(stream, fmt.data(), fmt.size())) {
                return WavError::truncated;
            }
            format_tag = u16(fmt.data());
            channels = u16(fmt.data() + 2);
            sample_rate = u32(fmt.data() + 4);
            byte_rate = u32(fmt.data() + 8);
            block_align = u16(fmt.data() + 12);
            bits_per_sample = u16(fmt.data() + 14);
            has_format = true;
        } else if (id_is(chunk.data(), "data") && !has_audio) {
            audio_bytes = static_cast<std::uint32_t>(size);
            data_offset = offset + 8;
            has_audio = true;
        }
        offset = next;
    }
    if (!has_format) {
        return WavError::missing_format;
    }
    if (!has_audio) {
        return WavError::missing_audio;
    }
    if (format_tag != 1 && format_tag != 3) {
        return WavError::unsupported_format;
    }
    if (channels == 0 || sample_rate == 0 || bits_per_sample == 0 || bits_per_sample % 8 != 0 ||
        (format_tag == 1 && bits_per_sample != 8 && bits_per_sample != 16 &&
         bits_per_sample != 24 && bits_per_sample != 32) ||
        (format_tag == 3 && bits_per_sample != 32)) {
        return WavError::invalid_audio_format;
    }
    const auto expected_align = static_cast<std::uint32_t>(channels) * (bits_per_sample / 8);
    const auto expected_rate = static_cast<std::uint64_t>(sample_rate) * expected_align;
    if (expected_align != block_align || expected_rate > std::numeric_limits<std::uint32_t>::max() ||
        expected_rate != byte_rate || audio_bytes % block_align != 0) {
        return WavError::invalid_audio_format;
    }
    const auto frames = static_cast<std::uint64_t>(audio_bytes / block_align);
    return WavInfo{format_tag, channels, sample_rate, bits_per_sample, frames,
                   static_cast<double>(frames) / sample_rate, data_offset, audio_bytes};
}

const char* describe(WavError error) noexcept {
    switch (error) {
    case WavError::unreadable: return "file is unreadable or not seekable";
    case WavError::invalid_container: return "expected a RIFF/WAVE file";
    case WavError::truncated: return "file or chunk is truncated";
    case WavError::missing_format: return "missing fmt chunk";
    case WavError::missing_audio: return "missing data chunk";
    case WavError::unsupported_format: return "audio encoding is not PCM or 32-bit float";
    case WavError::invalid_audio_format: return "invalid sample format, rate, alignment, or data size";
    }
    return "unknown WAV error";
}

} // namespace dwsm::audio
