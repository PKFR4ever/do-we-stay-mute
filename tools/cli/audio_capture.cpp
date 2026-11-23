#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr int max_seconds = 30;
constexpr WORD channels = 2;
constexpr WORD bits_per_sample = 16;

bool find_ampero_input(UINT& input_id) {
    unsigned matches = 0;
    for (UINT id = 0; id < waveInGetNumDevs(); ++id) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname).find(L"Ampero One") != std::wstring_view::npos) {
            input_id = id;
            ++matches;
        }
    }
    if (matches != 1) {
        std::cerr << "Expected one Ampero One audio input; found " << matches << ".\n";
    }
    return matches == 1;
}

WAVEFORMATEX pcm_format(DWORD sample_rate) {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = channels;
    format.nSamplesPerSec = sample_rate;
    format.wBitsPerSample = bits_per_sample;
    format.nBlockAlign = channels * bits_per_sample / 8;
    format.nAvgBytesPerSec = sample_rate * format.nBlockAlign;
    return format;
}

void put_le16(std::array<unsigned char, 44>& header, std::size_t offset, std::uint16_t value) {
    header[offset] = static_cast<unsigned char>(value & 0xff);
    header[offset + 1] = static_cast<unsigned char>(value >> 8);
}

void put_le32(std::array<unsigned char, 44>& header, std::size_t offset, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        header[offset + i] = static_cast<unsigned char>((value >> (i * 8)) & 0xff);
    }
}

bool write_wav(const std::wstring& path, const WAVEFORMATEX& format,
               const std::vector<char>& audio, DWORD bytes) {
    auto* file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::cerr << "Cannot create output WAV (existing files are never overwritten): Windows "
                  << GetLastError() << '\n';
        return false;
    }
    std::array<unsigned char, 44> header{};
    std::copy_n("RIFF", 4, header.begin());
    put_le32(header, 4, bytes + 36);
    std::copy_n("WAVEfmt ", 8, header.begin() + 8);
    put_le32(header, 16, 16);
    put_le16(header, 20, WAVE_FORMAT_PCM);
    put_le16(header, 22, format.nChannels);
    put_le32(header, 24, format.nSamplesPerSec);
    put_le32(header, 28, format.nAvgBytesPerSec);
    put_le16(header, 32, format.nBlockAlign);
    put_le16(header, 34, format.wBitsPerSample);
    std::copy_n("data", 4, header.begin() + 36);
    put_le32(header, 40, bytes);

    DWORD written = 0;
    const bool header_ok = WriteFile(file, header.data(), static_cast<DWORD>(header.size()),
                                     &written, nullptr) != 0 && written == header.size();
    const bool data_ok = header_ok && WriteFile(file, audio.data(), bytes, &written, nullptr) != 0 &&
                         written == bytes;
    const bool close_ok = CloseHandle(file) != 0;
    if (!header_ok || !data_ok || !close_ok) {
        DeleteFileW(path.c_str());
        std::cerr << "Failed to write complete WAV.\n";
        return false;
    }
    return true;
}

void print_levels(const std::vector<char>& audio, DWORD bytes, DWORD sample_rate) {
    const auto frame_count = bytes / (channels * bits_per_sample / 8);
    std::array<double, channels> square_sum{};
    std::array<int, channels> peak{};
    std::array<std::uint64_t, channels> clipped{};
    for (std::size_t frame = 0; frame < frame_count; ++frame) {
        for (std::size_t channel = 0; channel < channels; ++channel) {
            const auto offset = (frame * channels + channel) * 2;
            const int unsigned_sample = static_cast<unsigned char>(audio[offset]) |
                                        (static_cast<int>(static_cast<unsigned char>(audio[offset + 1])) << 8);
            const int sample = unsigned_sample >= 32768 ? unsigned_sample - 65536 : unsigned_sample;
            const int magnitude = std::abs(sample);
            peak[channel] = std::max(peak[channel], magnitude);
            square_sum[channel] += static_cast<double>(sample) * sample;
            if (magnitude >= 32767) {
                ++clipped[channel];
            }
        }
    }
    std::cout << "Captured " << frame_count << " frame(s), " << std::fixed
              << std::setprecision(3) << static_cast<double>(frame_count) / sample_rate
              << " second(s), " << sample_rate << " Hz, stereo 16-bit PCM.\n";
    for (std::size_t channel = 0; channel < channels; ++channel) {
        const double rms = frame_count == 0 ? 0.0 : std::sqrt(square_sum[channel] / frame_count);
        std::cout << "  Channel " << (channel + 1) << ": peak=" << std::setprecision(4)
                  << peak[channel] / 32768.0 << ", RMS=" << rms / 32768.0
                  << ", clipped_samples=" << clipped[channel] << '\n';
    }
}

int capture_audio(int seconds, const std::wstring& path, bool arm) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::cerr << "Output path already exists; choose a new WAV filename.\n";
        return 1;
    }
    UINT input_id = 0;
    if (!find_ampero_input(input_id)) {
        return 1;
    }
    HWAVEIN input = nullptr;
    WAVEFORMATEX format{};
    MMRESULT result = MMSYSERR_ERROR;
    for (const DWORD rate : {48000UL, 44100UL}) {
        format = pcm_format(rate);
        result = waveInOpen(&input, input_id, &format, 0, 0, CALLBACK_NULL);
        if (result == MMSYSERR_NOERROR) {
            break;
        }
    }
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Cannot open Ampero audio input at 48/44.1 kHz stereo PCM16: WinMM "
                  << result << '\n';
        return 1;
    }

    std::vector<char> audio(static_cast<std::size_t>(seconds + 1) * format.nAvgBytesPerSec);
    WAVEHDR header{};
    header.lpData = audio.data();
    header.dwBufferLength = static_cast<DWORD>(audio.size());
    bool prepared = false;
    bool canceled = false;
    result = waveInPrepareHeader(input, &header, sizeof(header));
    if (result == MMSYSERR_NOERROR) {
        prepared = true;
        result = waveInAddBuffer(input, &header, sizeof(header));
    }
    if (result == MMSYSERR_NOERROR && arm) {
        std::cout << "Ampero input ready. Press Enter in this terminal when you are ready.\n"
                     "Recording begins after a local 3-second countdown.\n" << std::flush;
        std::wstring line;
        if (!std::getline(std::wcin, line)) {
            std::cerr << "No local start key received.\n";
            canceled = true;
        } else {
            for (int count = 3; count > 0; --count) {
                std::cout << count << "... " << std::flush;
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
    }
    if (result == MMSYSERR_NOERROR && !canceled) {
        result = waveInStart(input);
        if (result == MMSYSERR_NOERROR) {
            std::cout << "RECORDING NOW: Ampero One USB input for " << seconds
                      << " second(s); no playback or device control.\n" << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(seconds));
            result = waveInStop(input);
            std::cout << "Recording stopped.\n" << std::flush;
        }
    }
    const auto reset_result = waveInReset(input);
    if (result == MMSYSERR_NOERROR && reset_result != MMSYSERR_NOERROR) {
        result = reset_result;
    }
    if (prepared) {
        const auto unprepare_result = waveInUnprepareHeader(input, &header, sizeof(header));
        if (result == MMSYSERR_NOERROR && unprepare_result != MMSYSERR_NOERROR) {
            result = unprepare_result;
        }
    }
    const auto close_result = waveInClose(input);
    if (result == MMSYSERR_NOERROR && close_result != MMSYSERR_NOERROR) {
        result = close_result;
    }
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Audio capture setup or shutdown failed: WinMM " << result << '\n';
        return 1;
    }
    if (canceled) {
        return 2;
    }
    if (header.dwBytesRecorded == 0 || header.dwBytesRecorded % format.nBlockAlign != 0) {
        std::cerr << "No complete PCM frames were captured.\n";
        return 1;
    }
    print_levels(audio, header.dwBytesRecorded, format.nSamplesPerSec);
    if (!write_wav(path, format, audio, header.dwBytesRecorded)) {
        return 1;
    }
    std::cout << "WAV saved. This is a USB input check, not a reamp test.\n";
    return 0;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--help") {
        std::cout << "Usage: audio_capture --seconds <1..30> --out <new.wav> [--arm]\n"
                     "Record the Ampero One USB audio input as stereo PCM16.\n"
                     "--arm waits for Enter in this terminal, then counts down 3 seconds locally.\n"
                     "No playback or device control; existing files are never overwritten.\n";
        return 0;
    }
    const bool arm = argc == 6 && std::wstring_view(argv[5]) == L"--arm";
    if ((argc != 5 && !arm) || std::wstring_view(argv[1]) != L"--seconds" ||
        std::wstring_view(argv[3]) != L"--out" || std::wstring_view(argv[4]).empty()) {
        std::cerr << "Usage: audio_capture --seconds <1..30> --out <new.wav> [--arm]\n";
        return 2;
    }
    wchar_t* end = nullptr;
    const auto seconds = std::wcstol(argv[2], &end, 10);
    if (*end != L'\0' || seconds < 1 || seconds > max_seconds) {
        std::cerr << "Duration must be between 1 and 30 seconds.\n";
        return 2;
    }
    return capture_audio(static_cast<int>(seconds), argv[4], arm);
}
