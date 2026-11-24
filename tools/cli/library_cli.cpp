#include "services/library/tone_library.hpp"
#include "services/preset_json/preset_json.hpp"

#include <QCoreApplication>
#include <QString>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <climits>
#include <cwchar>
#include <string>
#include <string_view>
#include <variant>

namespace {

std::string utf8(const wchar_t* text) { return QString::fromWCharArray(text).toUtf8().toStdString(); }

void usage() {
    std::cout << "Usage: library_cli <db.sqlite> import <preset.json>\n"
                 "       library_cli <db.sqlite> list [--query <text>] [--tag <tag>] [--favorites]\n"
                 "       library_cli <db.sqlite> show <id> [--revision <number>]\n"
                 "       library_cli <db.sqlite> duplicate <id> <new-id> <new-name>\n"
                 "       library_cli <db.sqlite> favorite <id> on|off\n"
                 "       library_cli <db.sqlite> restore <id> <revision>\n"
                 "       library_cli <db.sqlite> backup <new-backup.sqlite>\n"
                 "Local SQLite tone library only; no device access.\n";
}

int show_result(const dwsm::services::LibraryResult<int>& result) {
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        std::cerr << error->message << '\n';
        return 1;
    }
    std::cout << "Saved local revision " << std::get<int>(result) << ".\n";
    return 0;
}

int import_file(dwsm::services::ToneLibrary& library, const wchar_t* path) {
    std::error_code file_error;
    const auto size = std::filesystem::file_size(path, file_error);
    if (file_error || size > 1024 * 1024) {
        std::cerr << "Input JSON is missing, unreadable, or larger than 1 MiB.\n";
        return 1;
    }
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        std::cerr << "Cannot open input JSON.\n";
        return 1;
    }
    const std::string bytes(std::istreambuf_iterator<char>{file}, {});
    if (!file.eof() && file.fail()) {
        std::cerr << "Cannot read input JSON completely.\n";
        return 1;
    }
    const auto imported = dwsm::services::import_preset_json(bytes);
    if (const auto* error = std::get_if<dwsm::services::JsonError>(&imported)) {
        std::cerr << error->message << '\n';
        return 1;
    }
    return show_result(library.save(std::get<dwsm::preset::TonePreset>(imported)));
}

int list(dwsm::services::ToneLibrary& library, int argc, wchar_t* argv[]) {
    std::string query;
    std::string tag;
    bool favorites = false;
    for (int index = 3; index < argc; ++index) {
        const auto option = std::wstring_view(argv[index]);
        if (option == L"--query" && index + 1 < argc) query = utf8(argv[++index]);
        else if (option == L"--tag" && index + 1 < argc) tag = utf8(argv[++index]);
        else if (option == L"--favorites") favorites = true;
        else {
            usage();
            return 2;
        }
    }
    const auto result = library.search(query, tag, favorites);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        std::cerr << error->message << '\n';
        return 1;
    }
    const auto& rows = std::get<std::vector<dwsm::services::PresetSummary>>(result);
    std::cout << rows.size() << " local preset(s).\n";
    for (const auto& row : rows) {
        std::cout << row.id << " | " << row.name << " | revision " << row.current_revision;
        if (row.favorite) std::cout << " | favorite";
        if (!row.tags.empty()) {
            std::cout << " | tags:";
            for (const auto& item : row.tags) std::cout << ' ' << item;
        }
        std::cout << '\n';
    }
    return 0;
}

int show(dwsm::services::ToneLibrary& library, int argc, wchar_t* argv[]) {
    dwsm::services::LibraryResult<dwsm::preset::TonePreset> result =
        dwsm::services::LibraryError{"invalid revision"};
    if (argc == 4) {
        result = library.load(utf8(argv[3]));
    } else if (argc == 6 && std::wstring_view(argv[4]) == L"--revision") {
        wchar_t* end = nullptr;
        const auto revision = std::wcstol(argv[5], &end, 10);
        if (*end != L'\0' || revision < 1 || revision > INT_MAX) {
            std::cerr << "Revision must be a positive integer.\n";
            return 2;
        }
        result = library.load_revision(utf8(argv[3]), static_cast<int>(revision));
    } else {
        usage();
        return 2;
    }
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        std::cerr << error->message << '\n';
        return 1;
    }
    const auto encoded = dwsm::services::export_preset_json(
        std::get<dwsm::preset::TonePreset>(result));
    if (const auto* error = std::get_if<dwsm::services::JsonError>(&encoded)) {
        std::cerr << error->message << '\n';
        return 1;
    }
    std::cout << std::get<std::string>(encoded);
    return 0;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--help") {
        usage();
        return 0;
    }
    if (argc < 3) {
        usage();
        return 2;
    }
    const auto command = std::wstring_view(argv[2]);
    if (!((command == L"import" && argc == 4) ||
          (command == L"list") ||
          (command == L"show" && (argc == 4 || argc == 6)) ||
          (command == L"duplicate" && argc == 6) ||
          (command == L"favorite" && argc == 5) ||
          (command == L"backup" && argc == 4) ||
          (command == L"restore" && argc == 5))) {
        usage();
        return 2;
    }
    int qt_argc = 1;
    char app_name[] = "library_cli";
    char* qt_argv[] = {app_name, nullptr};
    QCoreApplication app(qt_argc, qt_argv);
    dwsm::services::ToneLibrary library;
    if (const auto error = library.open(QString::fromWCharArray(argv[1]))) {
        std::cerr << error->message << '\n';
        return 1;
    }
    if (command == L"import") return import_file(library, argv[3]);
    if (command == L"list") return list(library, argc, argv);
    if (command == L"show") return show(library, argc, argv);
    if (command == L"backup") {
        if (const auto error = library.export_backup(QString::fromWCharArray(argv[3]))) {
            std::cerr << error->message << '\n';
            return 1;
        }
        std::cout << "Portable local library backup created.\n";
        return 0;
    }
    if (command == L"duplicate") {
        return show_result(library.duplicate(utf8(argv[3]), utf8(argv[4]), utf8(argv[5])));
    }
    if (command == L"favorite") {
        const auto value = std::wstring_view(argv[4]);
        if (value != L"on" && value != L"off") {
            usage();
            return 2;
        }
        if (const auto error = library.set_favorite(utf8(argv[3]), value == L"on")) {
            std::cerr << error->message << '\n';
            return 1;
        }
        std::cout << "Favorite updated locally.\n";
        return 0;
    }
    wchar_t* end = nullptr;
    const auto revision = std::wcstol(argv[4], &end, 10);
    if (*end != L'\0' || revision < 1 || revision > INT_MAX) {
        std::cerr << "Revision must be a positive integer.\n";
        return 2;
    }
    return show_result(library.restore_revision(utf8(argv[3]), static_cast<int>(revision)));
}
