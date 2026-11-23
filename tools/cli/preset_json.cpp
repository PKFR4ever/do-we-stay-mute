#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "services/preset_json/preset_json.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <variant>

namespace {

constexpr std::uintmax_t max_bytes = 1024 * 1024;

int run(std::wstring_view command, const wchar_t* input_path, const wchar_t* output_path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(input_path, error);
    if (error || size > max_bytes) {
        std::cerr << "Input JSON is missing, unreadable, or larger than 1 MiB.\n";
        return 1;
    }
    std::ifstream input(std::filesystem::path(input_path), std::ios::binary);
    if (!input) {
        std::cerr << "Cannot open input JSON.\n";
        return 1;
    }
    const std::string bytes(std::istreambuf_iterator<char>{input}, {});
    if (!input.eof() && input.fail()) {
        std::cerr << "Cannot read input JSON completely.\n";
        return 1;
    }
    const auto imported = dwsm::services::import_preset_json(bytes);
    if (const auto* failure = std::get_if<dwsm::services::JsonError>(&imported)) {
        std::cerr << "Preset JSON error: " << failure->message << '\n';
        return 1;
    }
    const auto& preset = std::get<dwsm::preset::TonePreset>(imported);
    if (command == L"validate") {
        std::cout << "Valid schema v1 preset: " << preset.id << ", engine "
                  << preset.engine_id << ", firmware " << preset.firmware_version
                  << ", modules " << preset.modules.size() << ".\n"
                     "This validates local data only; device write capability is not implied.\n";
        return 0;
    }
    const auto exported = dwsm::services::export_preset_json(preset);
    if (const auto* failure = std::get_if<dwsm::services::JsonError>(&exported)) {
        std::cerr << "Preset JSON error: " << failure->message << '\n';
        return 1;
    }
    const auto& text = std::get<std::string>(exported);
    HANDLE output = CreateFileW(output_path, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) {
        std::cerr << "Cannot create output (existing files are never overwritten): Windows "
                  << GetLastError() << '\n';
        return 1;
    }
    DWORD written = 0;
    const bool complete = WriteFile(output, text.data(), static_cast<DWORD>(text.size()),
                                    &written, nullptr) != 0 && written == text.size();
    const bool closed = CloseHandle(output) != 0;
    if (!complete || !closed) {
        DeleteFileW(output_path);
        std::cerr << "Could not write complete output JSON.\n";
        return 1;
    }
    std::cout << "Validated and saved schema v1 preset JSON. Device unchanged.\n";
    return 0;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--help") {
        std::cout << "Usage: preset_json validate <preset.json>\n"
                     "       preset_json format <preset.json> <new.json>\n"
                     "Validate or reformat a local schema v1 preset. No device access.\n";
        return 0;
    }
    if (argc == 3 && std::wstring_view(argv[1]) == L"validate") {
        return run(L"validate", argv[2], nullptr);
    }
    if (argc == 4 && std::wstring_view(argv[1]) == L"format") {
        return run(L"format", argv[2], argv[3]);
    }
    std::cerr << "Usage: preset_json validate <preset.json> | format <preset.json> <new.json>\n";
    return 2;
}
