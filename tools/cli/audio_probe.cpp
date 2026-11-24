#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <iostream>
#include <array>
#include <cstdint>
#include <climits>
#include <string>
#include <string_view>

namespace {

std::string utf8(const wchar_t* value) {
    const auto size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), size, nullptr, nullptr);
    result.pop_back();
    return result;
}

std::string json_escape(std::string_view value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size());
    for (unsigned char c : value) {
        switch (c) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        default:
            if (c < 0x20) {
                result += "\\u00";
                result += digits[c >> 4];
                result += digits[c & 0x0f];
            } else {
                result += static_cast<char>(c);
            }
        }
    }
    return result;
}

bool list_inputs(bool json) {
    const auto count = waveInGetNumDevs();
    bool ok = true;
    if (json) {
        std::cout << "  \"audio_inputs\": [\n";
    } else {
        std::cout << "Audio inputs: " << count << '\n';
    }
    for (UINT id = 0; id < count; ++id) {
        WAVEINCAPSW caps{};
        const auto result = waveInGetDevCapsW(id, &caps, sizeof(caps));
        if (result != MMSYSERR_NOERROR) {
            ok = false;
        }
        if (json) {
            std::cout << (id ? ",\n" : "") << "    {\"id\": " << id;
            if (result == MMSYSERR_NOERROR) {
                std::cout << ", \"name\": \"" << json_escape(utf8(caps.szPname))
                          << "\", \"channels\": " << caps.wChannels
                          << ", \"legacy_format_mask\": " << caps.dwFormats;
            } else {
                std::cout << ", \"error_code\": " << result;
            }
            std::cout << '}';
        } else if (result == MMSYSERR_NOERROR) {
            std::cout << "  [" << id << "] " << utf8(caps.szPname) << " (channels " << caps.wChannels
                      << ", legacy format mask " << caps.dwFormats << ")\n";
        } else {
            std::cerr << "  [" << id << "] capability query failed: WinMM " << result << '\n';
        }
    }
    if (json) {
        std::cout << "\n  ],\n";
    }
    return ok;
}

bool list_outputs(bool json) {
    const auto count = waveOutGetNumDevs();
    bool ok = true;
    if (json) {
        std::cout << "  \"audio_outputs\": [\n";
    } else {
        std::cout << "Audio outputs: " << count << '\n';
    }
    for (UINT id = 0; id < count; ++id) {
        WAVEOUTCAPSW caps{};
        const auto result = waveOutGetDevCapsW(id, &caps, sizeof(caps));
        if (result != MMSYSERR_NOERROR) {
            ok = false;
        }
        if (json) {
            std::cout << (id ? ",\n" : "") << "    {\"id\": " << id;
            if (result == MMSYSERR_NOERROR) {
                std::cout << ", \"name\": \"" << json_escape(utf8(caps.szPname))
                          << "\", \"channels\": " << caps.wChannels
                          << ", \"legacy_format_mask\": " << caps.dwFormats;
            } else {
                std::cout << ", \"error_code\": " << result;
            }
            std::cout << '}';
        } else if (result == MMSYSERR_NOERROR) {
            std::cout << "  [" << id << "] " << utf8(caps.szPname) << " (channels " << caps.wChannels
                      << ", legacy format mask " << caps.dwFormats << ")\n";
        } else {
            std::cerr << "  [" << id << "] capability query failed: WinMM " << result << '\n';
        }
    }
    if (json) {
        std::cout << "\n  ]\n";
    }
    return ok;
}

int query_ampero_formats() {
    UINT input_id = UINT_MAX, output_id = UINT_MAX;
    for (UINT id = 0; id < waveInGetNumDevs(); ++id) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) continue;
        if (std::wstring_view(caps.szPname).find(L"Ampero One") == std::wstring_view::npos)
            continue;
        if (input_id != UINT_MAX) {
            std::cerr << "Multiple Ampero One audio inputs; refusing ambiguous query.\n";
            return 1;
        }
        input_id = id;
    }
    for (UINT id = 0; id < waveOutGetNumDevs(); ++id) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) continue;
        if (std::wstring_view(caps.szPname).find(L"Ampero One") == std::wstring_view::npos)
            continue;
        if (output_id != UINT_MAX) {
            std::cerr << "Multiple Ampero One audio outputs; refusing ambiguous query.\n";
            return 1;
        }
        output_id = id;
    }
    if (input_id == UINT_MAX || output_id == UINT_MAX) {
        std::cerr << "A unique Ampero One input and output are required.\n";
        return 1;
    }
    std::cout << "WinMM WAVE_FORMAT_QUERY only; no stream is opened.\n"
                 "Driver acceptance does not prove ASIO support, reamp routing, or usable audio.\n";
    constexpr std::array<DWORD, 3> rates{44100, 48000, 96000};
    for (const DWORD rate : rates) {
        for (const WORD channels : {WORD{1}, WORD{2}}) {
            WAVEFORMATEX format{};
            format.wFormatTag = WAVE_FORMAT_PCM;
            format.nChannels = channels;
            format.nSamplesPerSec = rate;
            format.wBitsPerSample = 16;
            format.nBlockAlign = static_cast<WORD>(channels * sizeof(std::int16_t));
            format.nAvgBytesPerSec = rate * format.nBlockAlign;
            const MMRESULT input = waveInOpen(nullptr, input_id, &format, 0, 0,
                                              WAVE_FORMAT_QUERY);
            const MMRESULT output = waveOutOpen(nullptr, output_id, &format, 0, 0,
                                                WAVE_FORMAT_QUERY);
            std::cout << rate << " Hz, " << channels << " channel(s), PCM16: input "
                      << (input == MMSYSERR_NOERROR ? "accepted" : "rejected")
                      << " (" << input << "), output "
                      << (output == MMSYSERR_NOERROR ? "accepted" : "rejected")
                      << " (" << output << ")\n";
        }
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: audio_probe [--json|--query-ampero-formats]\n"
                     "List Windows legacy audio endpoints (read-only; no playback or capture).\n"
                     "Query Ampero One PCM16 input/output driver acceptance without opening a stream.\n"
                     "Format queries do not establish ASIO or USB reamp support.\n";
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--query-ampero-formats")
        return query_ampero_formats();
    const bool json = argc == 2 && std::string_view(argv[1]) == "--json";
    if (argc != 1 && !json) {
        std::cerr << "Usage: audio_probe [--json|--query-ampero-formats]\n";
        return 2;
    }

    if (json) {
        std::cout << "{\n  \"schema_version\": 1,\n";
    } else {
        std::cout << "Windows legacy audio endpoint inventory (read-only)\n";
    }
    const bool inputs_ok = list_inputs(json);
    const bool outputs_ok = list_outputs(json);
    if (json) {
        std::cout << "}\n";
    }
    return inputs_ok && outputs_ok ? 0 : 1;
}
