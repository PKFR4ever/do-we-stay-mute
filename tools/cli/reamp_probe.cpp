#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include "dwsm/audio/mono_clip.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

namespace {

constexpr DWORD sample_rate = 48000;
constexpr WORD channels = 2;
constexpr WORD bits = 16;
constexpr double max_peak = 0.125; // -18 dBFS; attenuate only.
constexpr int lead_seconds = 1;
constexpr int default_tail_seconds = 2;

WAVEFORMATEX format() {
    WAVEFORMATEX value{};
    value.wFormatTag = WAVE_FORMAT_PCM;
    value.nChannels = channels;
    value.nSamplesPerSec = sample_rate;
    value.wBitsPerSample = bits;
    value.nBlockAlign = channels * bits / 8;
    value.nAvgBytesPerSec = sample_rate * value.nBlockAlign;
    return value;
}

bool unique_ampero_endpoints(UINT& input_id, UINT& output_id) {
    int inputs = 0;
    int outputs = 0;
    for (UINT id = 0; id < waveInGetNumDevs(); ++id) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname).find(L"Ampero One") != std::wstring_view::npos) {
            input_id = id;
            ++inputs;
        }
    }
    for (UINT id = 0; id < waveOutGetNumDevs(); ++id) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
            std::wstring_view(caps.szPname).find(L"Ampero One") != std::wstring_view::npos) {
            output_id = id;
            ++outputs;
        }
    }
    if (inputs == 1 && outputs == 1) return true;
    std::cerr << "Expected one Ampero One audio input and output; found " << inputs << " input(s), "
              << outputs << " output(s). No stream opened.\n";
    return false;
}

bool windows_endpoints_ready() {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(initialized)) {
        std::cerr << "Cannot inspect Windows audio endpoint mute state: COM "
                  << std::hex << initialized << std::dec << '\n';
        return false;
    }
    bool ready = true;
    {
        Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(enumerator.GetAddressOf())))) {
            std::cerr << "Cannot inspect Windows audio endpoints. No stream opened.\n";
            ready = false;
        }
        if (ready) for (const EDataFlow flow : {eCapture, eRender}) {
            Microsoft::WRL::ComPtr<IMMDeviceCollection> collection;
            if (FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE,
                                                       collection.GetAddressOf()))) {
                ready = false;
                break;
            }
            UINT count = 0;
            if (FAILED(collection->GetCount(&count))) {
                ready = false;
                break;
            }
            unsigned matches = 0;
            BOOL muted = TRUE;
            float level = 0;
            for (UINT index = 0; index < count; ++index) {
                Microsoft::WRL::ComPtr<IMMDevice> device;
                Microsoft::WRL::ComPtr<IPropertyStore> properties;
                if (FAILED(collection->Item(index, device.GetAddressOf())) ||
                    FAILED(device->OpenPropertyStore(STGM_READ, properties.GetAddressOf()))) {
                    ready = false;
                    break;
                }
                PROPVARIANT name;
                PropVariantInit(&name);
                const HRESULT name_result = properties->GetValue(PKEY_Device_FriendlyName, &name);
                const bool ampero = SUCCEEDED(name_result) && name.vt == VT_LPWSTR &&
                    name.pwszVal && std::wstring_view(name.pwszVal).find(L"Ampero One") !=
                                        std::wstring_view::npos;
                PropVariantClear(&name);
                if (!ampero) continue;
                ++matches;
                Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume;
                if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                            reinterpret_cast<void**>(volume.GetAddressOf()))) ||
                    FAILED(volume->GetMute(&muted)) ||
                    FAILED(volume->GetMasterVolumeLevelScalar(&level))) {
                    ready = false;
                    break;
                }
            }
            const char* kind = flow == eCapture ? "capture" : "playback";
            if (!ready || matches != 1) {
                std::cerr << "Cannot uniquely inspect Windows Ampero One " << kind
                          << " endpoint; found " << matches << ". No stream opened.\n";
                ready = false;
                break;
            }
            std::cout << "Windows Ampero One " << kind << ": muted="
                      << (muted ? "true" : "false") << ", level=" << std::fixed
                      << std::setprecision(3) << level << '\n' << std::flush;
            if (muted || level <= 0) {
                std::cerr << "Windows Ampero One " << kind
                          << " endpoint is muted or at zero level. No stream opened.\n";
                ready = false;
                break;
            }
        }
    }
    CoUninitialize();
    return ready;
}

void le16(std::array<unsigned char, 44>& header, std::size_t offset, std::uint16_t value) {
    header[offset] = static_cast<unsigned char>(value & 0xff);
    header[offset + 1] = static_cast<unsigned char>(value >> 8);
}

void le32(std::array<unsigned char, 44>& header, std::size_t offset, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        header[offset + i] = static_cast<unsigned char>((value >> (i * 8)) & 0xff);
    }
}

bool save_capture(const std::wstring& path, const std::vector<char>& audio, DWORD bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::cerr << "Cannot create a new capture WAV: Windows " << GetLastError() << '\n';
        return false;
    }
    std::array<unsigned char, 44> header{};
    std::copy_n("RIFF", 4, header.begin());
    le32(header, 4, bytes + 36);
    std::copy_n("WAVEfmt ", 8, header.begin() + 8);
    le32(header, 16, 16);
    le16(header, 20, WAVE_FORMAT_PCM);
    le16(header, 22, channels);
    le32(header, 24, sample_rate);
    le32(header, 28, sample_rate * channels * bits / 8);
    le16(header, 32, channels * bits / 8);
    le16(header, 34, bits);
    std::copy_n("data", 4, header.begin() + 36);
    le32(header, 40, bytes);
    DWORD written = 0;
    const bool header_ok = WriteFile(file, header.data(), static_cast<DWORD>(header.size()),
                                     &written, nullptr) && written == header.size();
    const bool data_ok = header_ok && WriteFile(file, audio.data(), bytes, &written, nullptr) &&
                         written == bytes;
    const bool close_ok = CloseHandle(file) != 0;
    if (header_ok && data_ok && close_ok) return true;
    DeleteFileW(path.c_str());
    std::cerr << "Incomplete WAV write; partial file removed.\n";
    return false;
}

bool prepare_playback(const dwsm::audio::MonoClip& clip, std::vector<char>& playback,
                      double& peak, double& rms, double& scale) {
    if (clip.sample_rate != sample_rate || clip.samples.size() < sample_rate ||
        clip.samples.size() > static_cast<std::size_t>(sample_rate) * 10) {
        std::cerr << "DI must be mono PCM16 at 48 kHz and between 1 and 10 seconds.\n";
        return false;
    }
    double squares = 0;
    peak = 0;
    for (const float sample : clip.samples) {
        if (!std::isfinite(sample)) return false;
        peak = std::max(peak, std::abs(static_cast<double>(sample)));
        squares += static_cast<double>(sample) * sample;
    }
    rms = std::sqrt(squares / clip.samples.size());
    if (peak >= 0.99 || rms < 0.001) {
        std::cerr << "DI is clipped or nearly silent; choose a clean guitar clip.\n";
        return false;
    }
    scale = std::min(1.0, max_peak / peak);
    playback.resize(clip.samples.size() * 4);
    for (std::size_t index = 0; index < clip.samples.size(); ++index) {
        const auto sample = static_cast<std::int16_t>(std::lround(clip.samples[index] * scale * 32767));
        const auto low = static_cast<char>(sample & 0xff);
        const auto high = static_cast<char>((static_cast<std::uint16_t>(sample) >> 8) & 0xff);
        playback[index * 4] = low;
        playback[index * 4 + 1] = high;
        playback[index * 4 + 2] = low;
        playback[index * 4 + 3] = high;
    }
    return true;
}

int run(const std::wstring& di_path, const std::wstring& out_path, bool check_only,
        int tail_seconds) {
    if (GetFileAttributesW(out_path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::cerr << "Output path exists; choose a new WAV filename.\n";
        return 1;
    }
    std::ifstream input_file(std::filesystem::path(di_path), std::ios::binary);
    if (!input_file) {
        std::cerr << "Cannot open DI WAV.\n";
        return 1;
    }
    const auto decoded = dwsm::audio::read_mono_pcm16(input_file);
    if (!std::holds_alternative<dwsm::audio::MonoClip>(decoded)) {
        std::cerr << "Cannot decode mono PCM16 DI: "
                  << dwsm::audio::describe(std::get<dwsm::audio::MonoReadError>(decoded)) << '\n';
        return 1;
    }
    const auto& clip = std::get<dwsm::audio::MonoClip>(decoded);
    std::vector<char> playback;
    double peak = 0;
    double rms = 0;
    double scale = 1;
    if (!prepare_playback(clip, playback, peak, rms, scale)) return 1;
    UINT input_id = 0;
    UINT output_id = 0;
    if (!unique_ampero_endpoints(input_id, output_id)) return 1;
    if (!windows_endpoints_ready()) return 1;
    std::cout << "DI: " << std::fixed << std::setprecision(3)
              << static_cast<double>(clip.samples.size()) / sample_rate << " s, peak " << peak
              << ", RMS " << rms << "; playback scale " << scale
              << ", peak cap -18 dBFS, tail " << tail_seconds << " s.\n";
    if (check_only) {
        std::cout << "CHECK ONLY: no audio stream opened, no playback or recording.\n";
        return 0;
    }

    const auto pcm = format();
    HWAVEIN input = nullptr;
    HWAVEOUT output = nullptr;
    MMRESULT error = waveInOpen(&input, input_id, &pcm, 0, 0, CALLBACK_NULL);
    if (error != MMSYSERR_NOERROR) {
        std::cerr << "Cannot open Ampero input: WinMM " << error << '\n';
        return 1;
    }
    error = waveOutOpen(&output, output_id, &pcm, 0, 0, CALLBACK_NULL);
    if (error != MMSYSERR_NOERROR) {
        std::cerr << "Cannot open Ampero output: WinMM " << error << '\n';
        waveInClose(input);
        return 1;
    }

    const auto capture_seconds = static_cast<std::size_t>(lead_seconds + tail_seconds + 1) +
                                 (clip.samples.size() + sample_rate - 1) / sample_rate;
    std::vector<char> capture(capture_seconds * pcm.nAvgBytesPerSec);
    WAVEHDR in_header{};
    in_header.lpData = capture.data();
    in_header.dwBufferLength = static_cast<DWORD>(capture.size());
    WAVEHDR out_header{};
    out_header.lpData = playback.data();
    out_header.dwBufferLength = static_cast<DWORD>(playback.size());
    bool in_prepared = false;
    bool out_prepared = false;
    bool recorded = false;
    bool canceled = false;
    do {
        error = waveInPrepareHeader(input, &in_header, sizeof(in_header));
        if (error != MMSYSERR_NOERROR) break;
        in_prepared = true;
        error = waveInAddBuffer(input, &in_header, sizeof(in_header));
        if (error != MMSYSERR_NOERROR) break;
        error = waveOutPrepareHeader(output, &out_header, sizeof(out_header));
        if (error != MMSYSERR_NOERROR) break;
        out_prepared = true;

        std::cout << "Ampero USB input/output ready. Press Enter here; a local 3-second countdown "
                     "will begin. Keep the guitar quiet during this route test.\n" << std::flush;
        std::wstring line;
        if (!std::getline(std::wcin, line)) {
            canceled = true;
            break;
        }
        for (int count = 3; count > 0; --count) {
            std::cout << count << "... " << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        error = waveInStart(input);
        if (error != MMSYSERR_NOERROR) break;
        std::cout << "RECORDING NOW: one second of pre-playback input.\n" << std::flush;
        std::this_thread::sleep_for(std::chrono::seconds(lead_seconds));
        error = waveOutWrite(output, &out_header, sizeof(out_header));
        if (error != MMSYSERR_NOERROR) break;
        std::cout << "PLAYING DI NOW to Ampero One USB output; do not play the guitar.\n" << std::flush;
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::seconds(static_cast<int>(capture_seconds));
        while ((out_header.dwFlags & WHDR_DONE) == 0 && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if ((out_header.dwFlags & WHDR_DONE) == 0) {
            error = MMSYSERR_ERROR;
            std::cerr << "USB playback did not complete before the bounded timeout.\n";
            break;
        }
        std::this_thread::sleep_for(std::chrono::seconds(tail_seconds));
        error = waveInStop(input);
        if (error != MMSYSERR_NOERROR) break;
        recorded = true;
        std::cout << "Playback and recording stopped.\n" << std::flush;
    } while (false);

    const MMRESULT out_reset = waveOutReset(output);
    const MMRESULT in_reset = waveInReset(input);
    if (out_prepared) {
        const MMRESULT result = waveOutUnprepareHeader(output, &out_header, sizeof(out_header));
        if (error == MMSYSERR_NOERROR) error = result;
    }
    if (in_prepared) {
        const MMRESULT result = waveInUnprepareHeader(input, &in_header, sizeof(in_header));
        if (error == MMSYSERR_NOERROR) error = result;
    }
    const MMRESULT out_close = waveOutClose(output);
    const MMRESULT in_close = waveInClose(input);
    for (const MMRESULT result : {out_reset, in_reset, out_close, in_close}) {
        if (error == MMSYSERR_NOERROR) error = result;
    }
    if (canceled) return 2;
    if (error != MMSYSERR_NOERROR || !recorded) {
        std::cerr << "Audio route probe failed: WinMM " << error << ". No WAV saved.\n";
        return 1;
    }
    if (in_header.dwBytesRecorded == 0 || in_header.dwBytesRecorded % pcm.nBlockAlign != 0) {
        std::cerr << "No complete input frames recorded.\n";
        return 1;
    }
    if (!save_capture(out_path, capture, in_header.dwBytesRecorded)) return 1;
    std::cout << "Saved " << in_header.dwBytesRecorded / pcm.nBlockAlign << " stereo input frame(s).\n"
                 "This capture alone does not establish effects-chain reamping; inspect the "
                 "pre-playback and playback segments.\n";
    return 0;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--help") {
        std::cout << "Usage: reamp_probe --di <mono-48k-PCM16.wav> --out <new.wav> "
                     "--check|--arm [--tail-seconds 2..10]\n"
                     "--check validates DI, unique Ampero audio endpoints, and Windows mute/level "
                     "without opening streams.\n"
                     "--arm waits for local Enter, plays the DI to Ampero USB output at at most "
                     "-18 dBFS peak, and records stereo USB input with a configurable tail "
                     "(default 2 seconds).\n"
                     "No MIDI, preset save, or global setting change. Existing WAVs are never overwritten.\n";
        return 0;
    }
    if ((argc != 6 && argc != 8) || std::wstring_view(argv[1]) != L"--di" ||
        std::wstring_view(argv[3]) != L"--out" || std::wstring_view(argv[2]).empty() ||
        std::wstring_view(argv[4]).empty() ||
        (std::wstring_view(argv[5]) != L"--check" && std::wstring_view(argv[5]) != L"--arm") ||
        (argc == 8 && std::wstring_view(argv[6]) != L"--tail-seconds")) {
        std::cerr << "Usage: reamp_probe --di <mono-48k-PCM16.wav> --out <new.wav> "
                     "--check|--arm [--tail-seconds 2..10]\n";
        return 2;
    }
    int tail_seconds = default_tail_seconds;
    if (argc == 8) {
        const std::wstring_view value(argv[7]);
        bool matched = false;
        for (int candidate = 2; candidate <= 10; ++candidate) {
            if (value == std::to_wstring(candidate)) {
                tail_seconds = candidate;
                matched = true;
                break;
            }
        }
        if (!matched) {
            std::cerr << "--tail-seconds must be an integer from 2 through 10.\n";
            return 2;
        }
    }
    return run(argv[2], argv[4], std::wstring_view(argv[5]) == L"--check", tail_seconds);
}
