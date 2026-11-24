#include "services/library/tone_library.hpp"
#include "dwsm/audio/ab_playback.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>

#include <iostream>
#include <variant>
#include <sstream>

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
    const auto backup_path = path + ".backup.sqlite";
    const auto archive_path = path + ".project";
    const auto import_path = path + ".import.sqlite";
    const auto corrupt_import_path = path + ".corrupt.sqlite";
    const auto conflict_import_path = path + ".conflict.sqlite";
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
        ok &= expect(!library.set_favorite("tone-1", true), "favorite can be set");
        const auto selected = library.search("edited", "clean", true);
        const auto* found = std::get_if<std::vector<dwsm::services::PresetSummary>>(&selected);
        ok &= expect(found && found->size() == 1 && (*found)[0].favorite &&
                         (*found)[0].current_revision == 2,
                     "search combines notes, tags, and favorite filter");
        const auto copy = library.duplicate("tone-1", "tone-2", "Copy name");
        ok &= expect(std::get_if<int>(&copy) && std::get<int>(copy) == 1,
                     "duplicate creates a new first revision");
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(
                         library.duplicate("tone-1", "tone-2", "Overwrite attempt")),
                     "duplicate refuses an existing destination ID");
        const auto restored = library.restore_revision("tone-1", 1);
        ok &= expect(std::get_if<int>(&restored) && std::get<int>(restored) == 3,
                     "restoring an older snapshot creates a new revision");
        dwsm::services::Setlist setlist{"set-1", "Rehearsal", {{"Song A", "Verse", "tone-1", "P01-1", "quiet intro"},
                                                                  {"Song A", "Chorus", "tone-2", "P01-2", "louder"}}};
        ok &= expect(!library.save_setlist(setlist), "setlist saves ordered song sections");
        const auto listed = library.list_setlists();
        const auto* setlists = std::get_if<std::vector<dwsm::services::SetlistSummary>>(&listed);
        ok &= expect(setlists && setlists->size() == 1 && (*setlists)[0].entry_count == 2,
                     "setlist list counts entries");
        auto invalid_setlist = setlist;
        invalid_setlist.entries[1].target_slot = "P01-1";
        ok &= expect(library.save_setlist(invalid_setlist).has_value(),
                     "conflicting target slot mapping is rejected");
        invalid_setlist = setlist;
        invalid_setlist.entries[1].preset_id = "missing-preset";
        ok &= expect(library.save_setlist(invalid_setlist).has_value(),
                     "missing preset rolls back setlist save");
        std::stringstream wav(std::ios::in | std::ios::out | std::ios::binary);
        ok &= expect(dwsm::audio::write_mono_pcm16_wav(wav, 48000,
                      std::vector<std::int16_t>(100, 1234)), "attachment WAV fixture writes");
        const auto wav_bytes = wav.str();
        const QByteArray audio_data(wav_bytes.data(), static_cast<qsizetype>(wav_bytes.size()));
        dwsm::services::AudioSourceSummary source{"audio-1", "tone-1", "reference",
                                                   "reference.wav", "practice target"};
        ok &= expect(!library.attach_audio(source, audio_data), "reference WAV attaches to preset");
        source.id = "audio-invalid";
        source.role = "unknown";
        ok &= expect(library.attach_audio(source, audio_data).has_value(),
                     "unknown attachment role is rejected");
        source.role = "reference";
        ok &= expect(library.attach_audio(source, QByteArray("bad wav")).has_value(),
                     "invalid WAV attachment is rejected");
        source.id = "audio-di";
        source.role = "di";
        source.filename = "di.wav";
        ok &= expect(!library.attach_audio(source, audio_data), "DI WAV attaches");
        source.id = "audio-candidate";
        source.role = "candidate";
        source.filename = "candidate.wav";
        ok &= expect(!library.attach_audio(source, audio_data), "candidate WAV attaches");
        source.id = "audio-reference-2";
        source.preset_id = "tone-2";
        source.role = "reference";
        source.filename = "other-reference.wav";
        ok &= expect(!library.attach_audio(source, audio_data),
                     "reference WAV may belong to another local preset");
        dwsm::services::ToneProject project{"project-1", "First match", "test notes",
                                             "audio-reference-2", "audio-di", {}};
        ok &= expect(!library.save_project(project), "tone project references typed audio");
        project.reference_audio_id = "audio-di";
        ok &= expect(library.save_project(project).has_value(),
                     "project rejects a DI in the reference role");
        dwsm::services::CandidateRecord candidate{"candidate-1", "project-1", "tone-1", 2,
            "audio-candidate", "aligned", 0.25, 0.12, -1.5, "undecided"};
        candidate.attack_distance = 0.75;
        ok &= expect(!library.append_candidate(candidate), "scored preset revision is recorded");
        candidate.id = "candidate-bad";
        candidate.revision = 99;
        ok &= expect(library.append_candidate(candidate).has_value(),
                     "candidate cannot reference an unsaved revision");
        candidate.revision = 2;
        candidate.spectral_distance = -1;
        ok &= expect(library.append_candidate(candidate).has_value(),
                     "candidate rejects invalid score components");
        candidate.spectral_distance = 0.25;
        candidate.attack_distance = -0.5;
        ok &= expect(library.append_candidate(candidate).has_value(),
                     "candidate rejects negative attack distance");
        const auto branched = library.branch_revision("tone-1", 2, "branch-1",
                                                      "From candidate");
        ok &= expect(std::get_if<int>(&branched) && std::get<int>(branched) == 1,
                     "exact candidate revision starts an independent local branch");
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(
                         library.branch_revision("tone-1", 2, "branch-1", "Overwrite")),
                     "branch refuses an existing destination ID");
        ok &= expect(!library.decide_candidate("candidate-1", "keep"),
                     "user decision updates candidate without changing score");
    }
    {
        dwsm::services::ToneLibrary reopened;
        const auto open_error = reopened.open(path);
        if (open_error) std::cerr << open_error->message << '\n';
        ok &= expect(!open_error, "library reopens after process-style close");
        if (open_error) return 1;
        const auto latest = reopened.load("tone-1");
        const auto older = reopened.load_revision("tone-1", 2);
        const auto copied = reopened.load("tone-2");
        const auto branch = reopened.load("branch-1");
        const auto* current = std::get_if<dwsm::preset::TonePreset>(&latest);
        const auto* snapshot = std::get_if<dwsm::preset::TonePreset>(&older);
        const auto* duplicate = std::get_if<dwsm::preset::TonePreset>(&copied);
        const auto* branch_preset = std::get_if<dwsm::preset::TonePreset>(&branch);
        ok &= expect(current && current->name == "First name" &&
                         current->notes == "original", "restored revision survives reopen");
        ok &= expect(snapshot && snapshot->name == "Second name" &&
                         snapshot->notes == "edited", "intermediate snapshot survives restore");
        ok &= expect(duplicate && duplicate->name == "Copy name" &&
                         duplicate->notes == "edited", "duplicate survives reopen");
        ok &= expect(branch_preset && branch_preset->name == "From candidate" &&
                         branch_preset->notes == "edited",
                     "branch retains historical revision content after reopen");
        const auto favorites = reopened.search({}, {}, true);
        const auto* favorite_rows =
            std::get_if<std::vector<dwsm::services::PresetSummary>>(&favorites);
        ok &= expect(favorite_rows && favorite_rows->size() == 1 &&
                         (*favorite_rows)[0].id == "tone-1",
                     "favorite metadata persists and is not copied");
        const auto loaded_setlist = reopened.load_setlist("set-1");
        const auto* setlist = std::get_if<dwsm::services::Setlist>(&loaded_setlist);
        ok &= expect(setlist && setlist->name == "Rehearsal" && setlist->entries.size() == 2 &&
                         setlist->entries[0].song == "Song A" &&
                         setlist->entries[1].target_slot == "P01-2" &&
                         setlist->entries[1].preset_id == "tone-2",
                     "ordered setlist survives reopen and failed save");
        const auto sources = reopened.audio_sources("tone-1");
        const auto* source_rows = std::get_if<std::vector<dwsm::services::AudioSourceSummary>>(&sources);
        const auto attachment = reopened.load_audio("audio-1");
        const auto* audio = std::get_if<dwsm::services::AudioAttachment>(&attachment);
        ok &= expect(source_rows && source_rows->size() == 3 &&
                         audio && audio->data.size() == 244,
                     "attached source metadata and checked WAV survive reopen");
        const auto project = reopened.load_project("project-1");
        const auto* history = std::get_if<dwsm::services::ToneProject>(&project);
        ok &= expect(history && history->reference_audio_id == "audio-reference-2" &&
                         history->di_audio_id == "audio-di" && history->candidates.size() == 1 &&
                         history->candidates[0].revision == 2 &&
                         history->candidates[0].decision == "keep" &&
                         history->candidates[0].spectral_distance == 0.25 &&
                         history->candidates[0].attack_distance == 0.75,
                     "tone project, exact revision, score, and decision survive reopen");
        const auto archive_error = reopened.export_project_archive("project-1", archive_path);
        if (archive_error) std::cerr << archive_error->message << '\n';
        ok &= expect(!archive_error,
                     "project archive exports into a new folder");
        QFile manifest_file(archive_path + "/project.json");
        const bool manifest_open = manifest_file.open(QIODevice::ReadOnly);
        const auto manifest = QJsonDocument::fromJson(manifest_open ? manifest_file.readAll() : QByteArray{});
        const auto root = manifest.object();
        const auto archived_sources = root.value("audio_sources").toArray();
        const auto archived_snapshots = root.value("preset_revisions").toArray();
        bool complete_files = manifest_open && root.value("candidates").toArray().size() == 1 &&
                              archived_sources.size() == 3 && archived_snapshots.size() == 3;
        for (const auto& source : archived_sources)
            complete_files &= QFile::exists(archive_path + "/" +
                                            source.toObject().value("path").toString());
        for (const auto& snapshot : archived_snapshots)
            complete_files &= QFile::exists(archive_path + "/" +
                                            snapshot.toObject().value("path").toString());
        ok &= expect(complete_files, "archive contains manifest, exact revision, and WAV files");
        ok &= expect(reopened.export_project_archive("project-1", archive_path).has_value(),
                     "project archive refuses to overwrite its destination");
        ok &= expect(!reopened.export_backup(backup_path), "consistent SQLite backup is created");
        ok &= expect(reopened.export_backup(backup_path).has_value(),
                     "backup refuses to overwrite existing file");
    }
    {
        dwsm::services::ToneLibrary backup;
        ok &= expect(!backup.open(backup_path), "portable backup reopens independently");
        const auto preset = backup.load_revision("tone-1", 2);
        const auto setlist = backup.load_setlist("set-1");
        const auto attachment = backup.load_audio("audio-1");
        const auto project = backup.load_project("project-1");
        ok &= expect(std::get_if<dwsm::preset::TonePreset>(&preset) &&
                         std::get_if<dwsm::services::Setlist>(&setlist) &&
                         std::get_if<dwsm::services::AudioAttachment>(&attachment) &&
                         std::get_if<dwsm::services::ToneProject>(&project),
                     "backup includes preset revisions, setlists, audio, and project history");
    }
    {
        dwsm::services::ToneLibrary imported;
        ok &= expect(!imported.open(import_path), "new library opens for project restoration");
        const auto restored = imported.import_project_archive(archive_path);
        if (const auto* error = std::get_if<dwsm::services::LibraryError>(&restored))
            std::cerr << error->message << '\n';
        ok &= expect(std::get_if<std::string>(&restored) &&
                         std::get<std::string>(restored) == "project-1",
                     "standalone project archive imports into a fresh library");
        const auto project = imported.load_project("project-1");
        const auto revision = imported.load_revision("tone-1", 2);
        const auto supporting_preset = imported.load("tone-2");
        const auto attachment = imported.load_audio("audio-candidate");
        const auto* history = std::get_if<dwsm::services::ToneProject>(&project);
        ok &= expect(history && history->candidates.size() == 1 &&
                         history->candidates[0].decision == "keep" &&
                         history->candidates[0].attack_distance == 0.75 &&
                         std::get_if<dwsm::preset::TonePreset>(&revision) &&
                         std::get_if<dwsm::preset::TonePreset>(&supporting_preset) &&
                         std::get_if<dwsm::services::AudioAttachment>(&attachment),
                     "import restores history, revisions, support preset, and WAV bytes");
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(
                         imported.import_project_archive(archive_path)),
                     "import refuses existing IDs without changing the library");
    }
    {
        const auto manifest_sources = QJsonDocument::fromJson([&] {
            QFile file(archive_path + "/project.json");
            if (!file.open(QIODevice::ReadOnly)) return QByteArray{};
            return file.readAll();
        }()).object().value("audio_sources").toArray();
        if (!manifest_sources.isEmpty()) {
            QFile file(archive_path + "/" +
                       manifest_sources[0].toObject().value("path").toString());
            ok &= expect(file.open(QIODevice::Append) && file.write("x", 1) == 1,
                         "test archive WAV can be corrupted");
            file.close();
        }
        dwsm::services::ToneLibrary rejected;
        ok &= expect(!rejected.open(corrupt_import_path), "second fresh library opens");
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(
                         rejected.import_project_archive(archive_path)),
                     "corrupted archive WAV is rejected");
        const auto projects = rejected.list_projects();
        const auto* empty = std::get_if<std::vector<std::pair<std::string, std::string>>>(&projects);
        ok &= expect(empty && empty->empty(), "failed import leaves no partial project");
    }
    {
        dwsm::services::ToneLibrary conflict;
        ok &= expect(!conflict.open(conflict_import_path), "conflict test library opens");
        dwsm::preset::TonePreset other{"other", "Other", "local-plan", "V1.2", {}, {}, ""};
        const auto other_saved = conflict.save(other);
        ok &= expect(std::get_if<int>(&other_saved),
                     "unrelated preset is saved before conflict test");
        std::stringstream wav(std::ios::in | std::ios::out | std::ios::binary);
        ok &= expect(dwsm::audio::write_mono_pcm16_wav(wav, 48000,
                      std::vector<std::int16_t>(100, 1234)), "conflict WAV fixture writes");
        const auto bytes = wav.str();
        dwsm::services::AudioSourceSummary existing{"audio-reference-2", "other", "reference",
                                                     "existing.wav", ""};
        ok &= expect(!conflict.attach_audio(existing,
                     QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size()))),
                     "conflicting audio ID exists before import");
        // The archive was intentionally corrupted above, so restore its WAV byte count first.
        const auto manifest_sources = QJsonDocument::fromJson([&] {
            QFile file(archive_path + "/project.json");
            if (!file.open(QIODevice::ReadOnly)) return QByteArray{};
            return file.readAll();
        }()).object().value("audio_sources").toArray();
        if (!manifest_sources.isEmpty()) {
            QFile file(archive_path + "/" +
                       manifest_sources[0].toObject().value("path").toString());
            const bool opened = file.open(QIODevice::ReadWrite);
            const bool restored = opened && file.resize(file.size() - 1);
            ok &= expect(restored, "corrupted archive WAV is restored for conflict test");
        }
        const auto collided = conflict.import_project_archive(archive_path);
        const auto* collision_error = std::get_if<dwsm::services::LibraryError>(&collided);
        ok &= expect(collision_error &&
                         collision_error->message.find("audio_sources") != std::string::npos,
                     "late audio ID conflict rejects archive import");
        const auto absent = conflict.load("tone-1");
        const auto projects = conflict.list_projects();
        const auto* empty = std::get_if<std::vector<std::pair<std::string, std::string>>>(&projects);
        ok &= expect(std::holds_alternative<dwsm::services::LibraryError>(absent) &&
                         empty && empty->empty(),
                     "late conflict rolls back inserted presets and project");
    }
    QFile::remove(path);
    QFile::remove(path + "-wal");
    QFile::remove(path + "-shm");
    QFile::remove(backup_path);
    QFile::remove(backup_path + "-wal");
    QFile::remove(backup_path + "-shm");
    for (const auto& imported_db : {import_path, corrupt_import_path, conflict_import_path}) {
        QFile::remove(imported_db);
        QFile::remove(imported_db + "-wal");
        QFile::remove(imported_db + "-shm");
    }
    QDir(archive_path).removeRecursively();
    const auto legacy_path = QCoreApplication::applicationDirPath() + "/tone-library-legacy-" +
                             QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite";
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "legacy-setup");
        db.setDatabaseName(legacy_path);
        ok &= expect(db.open(), "legacy fixture database opens");
        QSqlQuery query(db);
        ok &= expect(query.exec("PRAGMA user_version = 1"), "legacy schema version is created");
        query.finish();
        db.close();
    }
    QSqlDatabase::removeDatabase("legacy-setup");
    {
        dwsm::services::ToneLibrary migrated;
        ok &= expect(!migrated.open(legacy_path), "version 1 library migrates to current schema");
        const auto empty = migrated.list_setlists();
        ok &= expect(std::get_if<std::vector<dwsm::services::SetlistSummary>>(&empty),
                     "migrated library can list setlists");
        const auto projects = migrated.list_projects();
        ok &= expect(std::get_if<std::vector<std::pair<std::string, std::string>>>(&projects),
                     "migrated library can list projects");
    }
    QFile::remove(legacy_path);
    QFile::remove(legacy_path + "-wal");
    QFile::remove(legacy_path + "-shm");
    return ok ? 0 : 1;
}
