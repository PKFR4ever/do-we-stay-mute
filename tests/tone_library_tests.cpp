#include "services/library/tone_library.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QUuid>

#include <iostream>
#include <variant>

namespace {

bool expect(bool condition, const char* label) {
    if (!condition) std::cerr << "Failed: " << label << '\n';
    return condition;
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const auto path = QCoreApplication::applicationDirPath() + "/tone-library-" +
                      QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite";
    dwsm::preset::TonePreset tone{"tone-1", "First name", "local-plan", "V1.2", {},
                                  {"clean"}, "original"};
    bool ok = true;
    {
        dwsm::services::ToneLibrary library;
        const auto open_error = library.open(path);
        if (open_error) std::cerr << open_error->message << '\n';
        ok &= expect(!open_error, "SQLite library opens");
        if (open_error) return 1;
        const auto first = library.save(tone);
        ok &= expect(std::get_if<int>(&first) && std::get<int>(first) == 1,
                     "first save creates revision 1");
        tone.name = "Second name";
        tone.notes = "edited";
        tone.tags = {"clean", "favorite later"};
        const auto second = library.save(tone);
        ok &= expect(std::get_if<int>(&second) && std::get<int>(second) == 2,
                     "second save creates revision 2");
        auto invalid = tone;
        invalid.tags = {"same", "same"};
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(
                         library.save(invalid)),
                     "invalid tags reject save");
        const auto numbers = library.revision_numbers(tone.id);
        const auto* revisions = std::get_if<std::vector<int>>(&numbers);
        ok &= expect(revisions && *revisions == std::vector<int>({2, 1}),
                     "invalid save leaves revision history unchanged");
    }
    {
        dwsm::services::ToneLibrary reopened;
        const auto open_error = reopened.open(path);
        if (open_error) std::cerr << open_error->message << '\n';
        ok &= expect(!open_error, "library reopens after process-style close");
        if (open_error) return 1;
        const auto latest = reopened.load("tone-1");
        const auto older = reopened.load_revision("tone-1", 1);
        const auto* current = std::get_if<dwsm::preset::TonePreset>(&latest);
        const auto* snapshot = std::get_if<dwsm::preset::TonePreset>(&older);
        ok &= expect(current && current->name == "Second name" &&
                         current->notes == "edited", "latest persisted after reopen");
        ok &= expect(snapshot && snapshot->name == "First name" &&
                         snapshot->notes == "original", "original snapshot survives edit");
    }
    QFile::remove(path);
    QFile::remove(path + "-wal");
    QFile::remove(path + "-shm");
    return ok ? 0 : 1;
}
