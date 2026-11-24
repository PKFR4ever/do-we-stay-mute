#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

namespace {

constexpr std::size_t buffer_count = 8;
constexpr std::size_t buffer_size = 65536;
constexpr std::size_t event_capacity = 1024;
constexpr std::size_t preview_bytes = 16;

struct Event {
    UINT type{};
    DWORD_PTR value{};
    DWORD timestamp{};
};

struct Capture {
    std::array<std::array<char, buffer_size>, buffer_count> buffers{};
    std::array<MIDIHDR, buffer_count> headers{};
    std::array<Event, event_capacity> events{};
    std::atomic<std::size_t> event_count{0};
};

void CALLBACK on_midi(HMIDIIN, UINT type, DWORD_PTR instance, DWORD_PTR value, DWORD_PTR timestamp) {
    if (type != MIM_DATA && type != MIM_ERROR && type != MIM_LONGDATA &&
        type != MIM_LONGERROR) {
        return;
    }
    if ((type == MIM_LONGDATA || type == MIM_LONGERROR) &&
        reinterpret_cast<const MIDIHDR*>(value)->dwBytesRecorded == 0) {
        return;
    }
    auto* capture = reinterpret_cast<Capture*>(instance);
    const auto index = capture->event_count.fetch_add(1, std::memory_order_relaxed);
    if (index < event_capacity) {
        capture->events[index] = {type, value, static_cast<DWORD>(timestamp)};
    }
}

bool find_input(UINT& input_id) {
    unsigned matches = 0;
    for (UINT id = 0; id < midiInGetNumDevs(); ++id) {
        MIDIINCAPSW caps{};
        if (midiInGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname) == L"Ampero One Subdevice") {
            input_id = id;
            ++matches;
        }
    }
    if (matches != 1) {
        std::cerr << "Expected one Ampero One MIDI input; found " << matches << ".\n";
    }
    return matches == 1;
}

void print_events(const Capture& capture) {
    const auto count = capture.event_count.load(std::memory_order_relaxed);
    const auto stored = count < event_capacity ? count : event_capacity;
    std::cout << "Received " << count << " MIDI event(s)";
    if (count > stored) {
        std::cout << "; first " << stored << " retained";
    }
    std::cout << ".\n";
    for (std::size_t i = 0; i < stored; ++i) {
        const auto& event = capture.events[i];
        std::cout << "  +" << event.timestamp << " ms ";
        if (event.type == MIM_DATA || event.type == MIM_ERROR) {
            const auto packed = static_cast<std::uint32_t>(event.value);
            std::cout << (event.type == MIM_DATA ? "short" : "short-error") << " bytes";
            for (int shift = 0; shift < 24; shift += 8) {
                std::cout << ' ' << std::hex << std::setw(2) << std::setfill('0')
                          << ((packed >> shift) & 0xff) << std::dec;
            }
        } else {
            const auto* header = reinterpret_cast<const MIDIHDR*>(event.value);
            const auto length = static_cast<std::size_t>(header->dwBytesRecorded);
            std::cout << (event.type == MIM_LONGDATA ? "sysex" : "sysex-error")
                      << " length=" << length << " prefix=";
            const auto preview = length < preview_bytes ? length : preview_bytes;
            for (std::size_t byte = 0; byte < preview; ++byte) {
                const auto value = static_cast<unsigned char>(header->lpData[byte]);
                std::cout << (byte ? " " : "") << std::hex << std::setw(2) << std::setfill('0')
                          << static_cast<unsigned>(value) << std::dec;
            }
            if (length > preview) {
                std::cout << " ...";
            }
        }
        std::cout << '\n';
    }
}

int capture_for(int seconds, bool arm) {
    UINT input_id = 0;
    if (!find_input(input_id)) {
        return 1;
    }

    Capture capture;
    HMIDIIN input = nullptr;
    auto result = midiInOpen(&input, input_id, reinterpret_cast<DWORD_PTR>(&on_midi),
                             reinterpret_cast<DWORD_PTR>(&capture), CALLBACK_FUNCTION);
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Cannot open Ampero MIDI input: WinMM " << result << '\n';
        return 1;
    }

    std::size_t prepared = 0;
    std::size_t queued = 0;
    for (std::size_t i = 0; i < buffer_count; ++i) {
        auto& header = capture.headers[i];
        header.lpData = capture.buffers[i].data();
        header.dwBufferLength = static_cast<DWORD>(buffer_size);
        header.dwUser = i;
        result = midiInPrepareHeader(input, &header, sizeof(header));
        if (result != MMSYSERR_NOERROR) {
            break;
        }
        ++prepared;
        result = midiInAddBuffer(input, &header, sizeof(header));
        if (result != MMSYSERR_NOERROR) {
            break;
        }
        ++queued;
    }
    bool canceled = false;
    if (result == MMSYSERR_NOERROR && arm) {
        std::cout << "Ampero MIDI input ready. Press Enter in this terminal when ready.\n"
                     "A local 5-second countdown will start before listening.\n" << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            std::cerr << "No local start key received.\n";
            canceled = true;
        } else {
            for (int remaining = 5; remaining > 0; --remaining) {
                std::cout << "Listening in " << remaining << "...\n" << std::flush;
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
    }
    if (result == MMSYSERR_NOERROR && !canceled) {
        result = midiInStart(input);
        if (result == MMSYSERR_NOERROR) {
            std::cout << "LISTENING NOW on Ampero One MIDI input for " << seconds
                      << " second(s); receive-only.\n" << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(seconds));
            result = midiInStop(input);
            std::cout << "Listening stopped.\n" << std::flush;
        }
    }
    const auto reset_result = midiInReset(input);
    if (result == MMSYSERR_NOERROR && reset_result != MMSYSERR_NOERROR) {
        result = reset_result;
    }
    for (std::size_t i = 0; i < prepared; ++i) {
        const auto unprepare_result = midiInUnprepareHeader(input, &capture.headers[i],
                                                           sizeof(MIDIHDR));
        if (result == MMSYSERR_NOERROR && unprepare_result != MMSYSERR_NOERROR) {
            result = unprepare_result;
        }
    }
    const auto close_result = midiInClose(input);
    if (result == MMSYSERR_NOERROR && close_result != MMSYSERR_NOERROR) {
        result = close_result;
    }
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Capture setup or shutdown failed: WinMM " << result
                  << " (prepared " << prepared << ", queued " << queued << ").\n";
        return 1;
    }
    if (canceled) return 2;
    print_events(capture);
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: midi_capture --seconds <1..60> [--arm]\n"
                     "Listen to the Ampero One MIDI input (receive-only; sends no data).\n"
                     "--arm waits for Enter, then counts down 5 seconds in this terminal.\n"
                     "Shows short messages and only the first 16 bytes of each SysEx.\n";
        return 0;
    }
    const bool arm = argc == 4 && std::string_view(argv[3]) == "--arm";
    if ((argc != 3 && !arm) || std::string_view(argv[1]) != "--seconds") {
        std::cerr << "Usage: midi_capture --seconds <1..60> [--arm]\n";
        return 2;
    }
    char* end = nullptr;
    const auto seconds = std::strtol(argv[2], &end, 10);
    if (*end != '\0' || seconds < 1 || seconds > 60) {
        std::cerr << "Duration must be between 1 and 60 seconds.\n";
        return 2;
    }
    return capture_for(static_cast<int>(seconds), arm);
}
