#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <iostream>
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
    const auto count = midiInGetNumDevs();
    bool ok = true;
    if (json) {
        std::cout << "  \"midi_inputs\": [\n";
    } else {
        std::cout << "MIDI inputs: " << count << '\n';
    }
    for (UINT id = 0; id < count; ++id) {
        MIDIINCAPSW caps{};
        const auto result = midiInGetDevCapsW(id, &caps, sizeof(caps));
        if (result != MMSYSERR_NOERROR) {
            ok = false;
        }
        if (json) {
            std::cout << (id ? ",\n" : "") << "    {\"id\": " << id;
            if (result == MMSYSERR_NOERROR) {
                std::cout << ", \"name\": \"" << json_escape(utf8(caps.szPname))
                          << "\", \"manufacturer_id\": " << caps.wMid
                          << ", \"product_id\": " << caps.wPid << ", \"driver_version\": "
                          << caps.vDriverVersion;
            } else {
                std::cout << ", \"error_code\": " << result;
            }
            std::cout << '}';
        } else if (result == MMSYSERR_NOERROR) {
            std::cout << "  [" << id << "] " << utf8(caps.szPname) << " (manufacturer " << caps.wMid
                      << ", product " << caps.wPid << ", driver " << caps.vDriverVersion
                      << ")\n";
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
    const auto count = midiOutGetNumDevs();
    bool ok = true;
    if (json) {
        std::cout << "  \"midi_outputs\": [\n";
    } else {
        std::cout << "MIDI outputs: " << count << '\n';
    }
    for (UINT id = 0; id < count; ++id) {
        MIDIOUTCAPSW caps{};
        const auto result = midiOutGetDevCapsW(id, &caps, sizeof(caps));
        if (result != MMSYSERR_NOERROR) {
            ok = false;
        }
        if (json) {
            std::cout << (id ? ",\n" : "") << "    {\"id\": " << id;
            if (result == MMSYSERR_NOERROR) {
                std::cout << ", \"name\": \"" << json_escape(utf8(caps.szPname))
                          << "\", \"manufacturer_id\": " << caps.wMid
                          << ", \"product_id\": " << caps.wPid << ", \"driver_version\": "
                          << caps.vDriverVersion;
            } else {
                std::cout << ", \"error_code\": " << result;
            }
            std::cout << '}';
        } else if (result == MMSYSERR_NOERROR) {
            std::cout << "  [" << id << "] " << utf8(caps.szPname) << " (manufacturer " << caps.wMid
                      << ", product " << caps.wPid << ", driver " << caps.vDriverVersion
                      << ")\n";
        } else {
            std::cerr << "  [" << id << "] capability query failed: WinMM " << result << '\n';
        }
    }
    if (json) {
        std::cout << "\n  ]\n";
    }
    return ok;
}

const char* open_error(MMRESULT result) {
    switch (result) {
    case MMSYSERR_ALLOCATED: return "port is already allocated (possibly by another app)";
    case MMSYSERR_BADDEVICEID: return "port ID is no longer valid";
    case MMSYSERR_NODRIVER: return "driver is unavailable";
    case MMSYSERR_NOMEM: return "insufficient memory";
    default: return "WinMM could not open the port";
    }
}

int check_ampero_open() {
    constexpr wchar_t name[] = L"Ampero One Subdevice";
    UINT input_id = 0;
    UINT output_id = 0;
    unsigned input_matches = 0;
    unsigned output_matches = 0;
    for (UINT id = 0; id < midiInGetNumDevs(); ++id) {
        MIDIINCAPSW caps{};
        if (midiInGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname) == name) {
            input_id = id;
            ++input_matches;
        }
    }
    for (UINT id = 0; id < midiOutGetNumDevs(); ++id) {
        MIDIOUTCAPSW caps{};
        if (midiOutGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname) == name) {
            output_id = id;
            ++output_matches;
        }
    }
    if (input_matches != 1 || output_matches != 1) {
        std::cerr << "Expected one Ampero One input and output; found " << input_matches
                  << " input(s) and " << output_matches << " output(s). Nothing opened.\n";
        return 1;
    }

    HMIDIIN input = nullptr;
    auto result = midiInOpen(&input, input_id, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Input open failed: " << open_error(result) << " (WinMM " << result << ")\n";
        return 1;
    }
    result = midiInClose(input);
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Input close failed: WinMM " << result << '\n';
        return 1;
    }
    std::cout << "Ampero One MIDI input opened and closed successfully; receive was not started.\n";

    HMIDIOUT output = nullptr;
    result = midiOutOpen(&output, output_id, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Output open failed: " << open_error(result) << " (WinMM " << result
                  << ")\n";
        return 1;
    }
    result = midiOutClose(output);
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Output close failed: WinMM " << result << '\n';
        return 1;
    }
    std::cout << "Ampero One MIDI output opened and closed successfully; no message was sent.\n";
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: device_probe [--json | --check-open-ampero]\n"
                     "List Windows MIDI endpoints (read-only; sends no messages).\n"
                     "--check-open-ampero opens and closes the uniquely named ports without sending data.\n";
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--check-open-ampero") {
        return check_ampero_open();
    }
    const bool json = argc == 2 && std::string_view(argv[1]) == "--json";
    if (argc != 1 && !json) {
        std::cerr << "Usage: device_probe [--json | --check-open-ampero]\n";
        return 2;
    }

    if (json) {
        std::cout << "{\n  \"schema_version\": 1,\n";
    } else {
        std::cout << "Windows MIDI endpoint inventory (read-only)\n";
    }
    const bool inputs_ok = list_inputs(json);
    const bool outputs_ok = list_outputs(json);
    if (json) {
        std::cout << "}\n";
    }
    return inputs_ok && outputs_ok ? 0 : 1;
}
