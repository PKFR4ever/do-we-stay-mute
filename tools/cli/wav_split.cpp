#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "dwsm/audio/wav_info.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <variant>

namespace {

void put_u16(std::array<unsigned char, 44>& bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = static_cast<unsigned char>(value & 0xff);
    bytes[offset + 1] = static_cast<unsigned char>(value >> 8);
}

void put_u32(std::array<unsigned char, 44>& bytes, std::size_t offset, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes[offset + shift / 8] = static_cast<unsigned char>((value >> shift) & 0xff);
    }
}

std::array<unsigned char, 44> mono_header(std::uint32_t frames, std::uint32_t sample_rate) {
    std::array<unsigned char, 44> bytes{};
    std::copy_n("RIFF", 4, bytes.begin());
    put_u32(bytes, 4, 36 + frames * 2);
    std::copy_n("WAVEfmt ", 8, bytes.begin() + 8);
    put_u32(bytes, 16, 16);
    put_u16(bytes, 20, 1);
    put_u16(bytes, 22, 1);
    put_u32(bytes, 24, sample_rate);
    put_u32(bytes, 28, sample_rate * 2);
    put_u16(bytes, 32, 2);
    put_u16(bytes, 34, 16);
    std::copy_n("data", 4, bytes.begin() + 36);
    put_u32(bytes, 40, frames * 2);
    return bytes;
}

bool write_all(HANDLE file, const void* buffer, DWORD bytes) {
    DWORD written = 0;
    return WriteFile(file, buffer, bytes, &written, nullptr) != 0 && written == bytes;
}

int split(const wchar_t* input_path, const wchar_t* left_path, const wchar_t* right_path) {
    if (std::wstring_view(left_path) == right_path) {
        std::cerr << "Left and right output paths must differ.\n";
        return 2;
    }
    std::ifstream input(std::filesystem::path(input_path), std::ios::binary);
    if (!input) {
        std::cerr << "Cannot open input WAV.\n";
        return 1;
    }
    const auto inspected = dwsm::audio::inspect_wav(input);
    if (const auto* error = std::get_if<dwsm::audio::WavError>(&inspected)) {
        std::cerr << "Invalid WAV: " << dwsm::audio::describe(*error) << '\n';
        return 1;
    }
    const auto info = std::get<dwsm::audio::WavInfo>(inspected);
    if (info.format_tag != 1 || info.bits_per_sample != 16 || info.channels != 2 ||
        info.frames == 0) {
        std::cerr << "Input must be a nonempty stereo 16-bit PCM WAV.\n";
        return 1;
    }

    HANDLE left = CreateFileW(left_path, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (left == INVALID_HANDLE_VALUE) {
        std::cerr << "Cannot create left output (existing files are never overwritten): Windows "
                  << GetLastError() << '\n';
        return 1;
    }
    HANDLE right = CreateFileW(right_path, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (right == INVALID_HANDLE_VALUE) {
        std::cerr << "Cannot create right output (existing files are never overwritten): Windows "
                  << GetLastError() << '\n';
        CloseHandle(left);
        DeleteFileW(left_path);
        return 1;
    }

    const auto header = mono_header(static_cast<std::uint32_t>(info.frames), info.sample_rate);
    bool ok = write_all(left, header.data(), static_cast<DWORD>(header.size())) &&
              write_all(right, header.data(), static_cast<DWORD>(header.size()));
    input.clear();
    input.seekg(static_cast<std::streamoff>(info.data_offset), std::ios::beg);
    ok = ok && static_cast<bool>(input);
    constexpr std::size_t block_frames = 4096;
    std::array<unsigned char, block_frames * 4> stereo{};
    std::array<unsigned char, block_frames * 2> left_mono{};
    std::array<unsigned char, block_frames * 2> right_mono{};
    std::uint64_t remaining = info.frames;
    while (ok && remaining > 0) {
        const auto frames = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, block_frames));
        const auto stereo_bytes = frames * 4;
        ok = static_cast<bool>(input.read(reinterpret_cast<char*>(stereo.data()),
                                          static_cast<std::streamsize>(stereo_bytes)));
        if (!ok) {
            break;
        }
        for (std::size_t frame = 0; frame < frames; ++frame) {
            left_mono[frame * 2] = stereo[frame * 4];
            left_mono[frame * 2 + 1] = stereo[frame * 4 + 1];
            right_mono[frame * 2] = stereo[frame * 4 + 2];
            right_mono[frame * 2 + 1] = stereo[frame * 4 + 3];
        }
        const auto mono_bytes = static_cast<DWORD>(frames * 2);
        ok = write_all(left, left_mono.data(), mono_bytes) &&
             write_all(right, right_mono.data(), mono_bytes);
        remaining -= frames;
    }
    const bool left_closed = CloseHandle(left) != 0;
    const bool right_closed = CloseHandle(right) != 0;
    if (!ok || !left_closed || !right_closed) {
        DeleteFileW(left_path);
        DeleteFileW(right_path);
        std::cerr << "Split failed; incomplete outputs were removed.\n";
        return 1;
    }
    std::cout << "Saved left and right mono WAVs (" << info.frames
              << " frames each). Source was not changed.\n";
    return 0;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--help") {
        std::cout << "Usage: wav_split <stereo.wav> <new-left.wav> <new-right.wav>\n"
                     "Split stereo PCM16 into separate mono WAVs without changing the source.\n"
                     "Existing output files are never overwritten.\n";
        return 0;
    }
    if (argc != 4 || std::wstring_view(argv[1]).empty() ||
        std::wstring_view(argv[2]).empty() || std::wstring_view(argv[3]).empty()) {
        std::cerr << "Usage: wav_split <stereo.wav> <new-left.wav> <new-right.wav>\n";
        return 2;
    }
    return split(argv[1], argv[2], argv[3]);
}
