#include "services/library/tone_library.hpp"

#include "services/preset_json/preset_json.hpp"
#include "dwsm/audio/wav_info.hpp"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QUuid>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <sstream>

namespace dwsm::services {
namespace {

std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }
QString qtext(const std::string& text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}
LibraryError sql_error(const QSqlQuery& query) {
    return {utf8(query.lastError().text())};
}
LibraryError db_error(const QSqlDatabase& db) {
    return {utf8(db.lastError().text())};
}
LibraryResult<preset::TonePreset> decode(const QString& text) {
    const auto imported = import_preset_json(utf8(text));
    if (const auto* error = std::get_if<JsonError>(&imported)) {
        return LibraryError{"stored preset is invalid: " + error->message};
    }
    return std::get<preset::TonePreset>(imported);
}

std::optional<LibraryError> require_audio_role(const QSqlDatabase& db,
                                                const std::string& id,
                                                const char* role) {
    if (id.empty()) return std::nullopt;
    QSqlQuery query(db);
    query.prepare("SELECT role FROM audio_sources WHERE id=?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"referenced audio attachment does not exist"};
    if (query.value(0).toString() != QString::fromLatin1(role))
        return LibraryError{"audio attachment has the wrong role"};
    return std::nullopt;
}

std::optional<LibraryError> write_archive_file(const QString& path, const QByteArray& data) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return LibraryError{"cannot create archive file: " + utf8(path)};
    const bool written = file.write(data) == data.size();
    file.close();
    if (!written || file.error() != QFileDevice::NoError)
        return LibraryError{"cannot finish archive file: " + utf8(path)};
    return std::nullopt;
}

} // namespace

ToneLibrary::ToneLibrary()
    : connection_name_("dwsm-" + QUuid::createUuid().toString(QUuid::WithoutBraces)) {}

ToneLibrary::~ToneLibrary() {
    if (db_.isValid()) {
        db_.close();
        db_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(connection_name_);
    }
}

std::optional<LibraryError> ToneLibrary::open(const QString& path) {
    if (db_.isValid()) return LibraryError{"library is already open"};
    db_ = QSqlDatabase::addDatabase("QSQLITE", connection_name_);
    db_.setDatabaseName(path);
    if (!db_.open()) return db_error(db_);
    QSqlQuery query(db_);
    for (const char* statement : {
             "PRAGMA foreign_keys = ON",
             "PRAGMA journal_mode = WAL",
             "PRAGMA busy_timeout = 5000"}) {
        if (!query.exec(QString::fromLatin1(statement))) return sql_error(query);
    }
    if (!query.exec("PRAGMA user_version") || !query.next()) return sql_error(query);
    const int schema_version = query.value(0).toInt();
    query.finish();
    if (schema_version > 5) return LibraryError{"library schema is newer than this application"};
    for (const char* statement : {
             "CREATE TABLE IF NOT EXISTS presets ("
             "id TEXT PRIMARY KEY, name TEXT NOT NULL, engine_id TEXT NOT NULL, "
             "firmware_version TEXT NOT NULL, notes TEXT NOT NULL, json TEXT NOT NULL, "
             "favorite INTEGER NOT NULL DEFAULT 0, current_revision INTEGER NOT NULL)",
             "CREATE TABLE IF NOT EXISTS revisions ("
             "preset_id TEXT NOT NULL REFERENCES presets(id) ON DELETE CASCADE, "
             "revision INTEGER NOT NULL, json TEXT NOT NULL, "
             "created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')), "
             "PRIMARY KEY(preset_id, revision))",
             "CREATE TABLE IF NOT EXISTS tags ("
             "preset_id TEXT NOT NULL REFERENCES presets(id) ON DELETE CASCADE, "
             "tag TEXT NOT NULL, PRIMARY KEY(preset_id, tag))"}) {
        if (!query.exec(QString::fromLatin1(statement))) return sql_error(query);
    }
    if (schema_version == 0 && !query.exec("PRAGMA user_version = 1")) {
        return sql_error(query);
    }
    if (schema_version < 2) {
        if (!db_.transaction()) return db_error(db_);
        for (const char* statement : {
                 "CREATE TABLE IF NOT EXISTS setlists ("
                 "id TEXT PRIMARY KEY, name TEXT NOT NULL)",
                 "CREATE TABLE IF NOT EXISTS setlist_entries ("
                 "setlist_id TEXT NOT NULL REFERENCES setlists(id) ON DELETE CASCADE, "
                 "position INTEGER NOT NULL, song TEXT NOT NULL, section TEXT NOT NULL, "
                 "preset_id TEXT NOT NULL REFERENCES presets(id), target_slot TEXT NOT NULL, "
                 "notes TEXT NOT NULL, PRIMARY KEY(setlist_id, position))",
                 "PRAGMA user_version = 2"}) {
            if (!query.exec(QString::fromLatin1(statement))) {
                const auto error = sql_error(query);
                db_.rollback();
                return error;
            }
        }
        if (!db_.commit()) return db_error(db_);
    }
    if (schema_version < 3) {
        if (!db_.transaction()) return db_error(db_);
        for (const char* statement : {
                 "CREATE TABLE IF NOT EXISTS audio_sources ("
                 "id TEXT PRIMARY KEY, preset_id TEXT NOT NULL REFERENCES presets(id) ON DELETE CASCADE, "
                 "role TEXT NOT NULL CHECK(role IN ('reference','di','candidate')), "
                 "filename TEXT NOT NULL, notes TEXT NOT NULL, sha256 TEXT NOT NULL, "
                 "byte_size INTEGER NOT NULL, data BLOB NOT NULL)",
                 "CREATE INDEX IF NOT EXISTS idx_audio_sources_preset ON audio_sources(preset_id)",
                 "PRAGMA user_version = 3"}) {
            if (!query.exec(QString::fromLatin1(statement))) {
                const auto error = sql_error(query);
                db_.rollback();
                return error;
            }
        }
        if (!db_.commit()) return db_error(db_);
    }
    if (schema_version < 4) {
        if (!db_.transaction()) return db_error(db_);
        for (const char* statement : {
                 "CREATE TABLE IF NOT EXISTS tone_projects ("
                 "id TEXT PRIMARY KEY, name TEXT NOT NULL, notes TEXT NOT NULL, "
                 "reference_audio_id TEXT REFERENCES audio_sources(id) ON DELETE SET NULL, "
                 "di_audio_id TEXT REFERENCES audio_sources(id) ON DELETE SET NULL)",
                 "CREATE TABLE IF NOT EXISTS project_candidates ("
                 "id TEXT PRIMARY KEY, project_id TEXT NOT NULL REFERENCES tone_projects(id) ON DELETE CASCADE, "
                 "preset_id TEXT NOT NULL, revision INTEGER NOT NULL, "
                 "audio_source_id TEXT REFERENCES audio_sources(id) ON DELETE SET NULL, "
                 "metric_profile TEXT NOT NULL CHECK(metric_profile IN ('aligned','reference')), "
                 "spectral_distance REAL NOT NULL, dynamics_distance REAL NOT NULL, "
                 "level_difference_db REAL NOT NULL, "
                 "decision TEXT NOT NULL CHECK(decision IN ('undecided','keep','retry')), "
                 "created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')), "
                 "FOREIGN KEY(preset_id,revision) REFERENCES revisions(preset_id,revision))",
                 "CREATE INDEX IF NOT EXISTS idx_project_candidates_project ON "
                 "project_candidates(project_id,created_at,id)",
                 "PRAGMA user_version = 4"}) {
            if (!query.exec(QString::fromLatin1(statement))) {
                const auto error = sql_error(query);
                db_.rollback();
                return error;
            }
        }
        if (!db_.commit()) return db_error(db_);
    }
    if (schema_version < 5) {
        if (!db_.transaction()) return db_error(db_);
        for (const char* statement : {
                 "ALTER TABLE project_candidates ADD COLUMN attack_distance REAL",
                 "PRAGMA user_version = 5"}) {
            if (!query.exec(QString::fromLatin1(statement))) {
                const auto error = sql_error(query);
                db_.rollback();
                return error;
            }
        }
        if (!db_.commit()) return db_error(db_);
    }
    return std::nullopt;
}

LibraryResult<int> ToneLibrary::save(const preset::TonePreset& tone) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    const auto encoded = export_preset_json(tone);
    if (const auto* error = std::get_if<JsonError>(&encoded)) {
        return LibraryError{"invalid preset: " + error->message};
    }
    const auto json = qtext(std::get<std::string>(encoded));
    const auto id = qtext(tone.id);
    if (!db_.transaction()) return db_error(db_);
    auto fail = [&](LibraryError error) -> LibraryResult<int> {
        db_.rollback();
        return error;
    };
    QSqlQuery query(db_);
    query.prepare("SELECT current_revision FROM presets WHERE id = ?");
    query.addBindValue(id);
    if (!query.exec()) return fail(sql_error(query));
    const auto previous = query.next() ? query.value(0).toLongLong() : 0;
    if (previous >= std::numeric_limits<int>::max()) {
        return fail(LibraryError{"revision limit reached"});
    }
    const int revision = static_cast<int>(previous + 1);
    query.finish();
    query.prepare("INSERT INTO presets(id,name,engine_id,firmware_version,notes,json,current_revision) "
                  "VALUES(?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET "
                  "name=excluded.name,engine_id=excluded.engine_id,"
                  "firmware_version=excluded.firmware_version,notes=excluded.notes,"
                  "json=excluded.json,current_revision=excluded.current_revision");
    query.addBindValue(id);
    query.addBindValue(qtext(tone.name));
    query.addBindValue(qtext(tone.engine_id));
    query.addBindValue(qtext(tone.firmware_version));
    query.addBindValue(qtext(tone.notes));
    query.addBindValue(json);
    query.addBindValue(revision);
    if (!query.exec()) return fail(sql_error(query));
    query.prepare("INSERT INTO revisions(preset_id,revision,json) VALUES(?,?,?)");
    query.addBindValue(id);
    query.addBindValue(revision);
    query.addBindValue(json);
    if (!query.exec()) return fail(sql_error(query));
    query.prepare("DELETE FROM tags WHERE preset_id = ?");
    query.addBindValue(id);
    if (!query.exec()) return fail(sql_error(query));
    for (const auto& tag : tone.tags) {
        query.prepare("INSERT INTO tags(preset_id,tag) VALUES(?,?)");
        query.addBindValue(id);
        query.addBindValue(qtext(tag));
        if (!query.exec()) return fail(sql_error(query));
    }
    if (!db_.commit()) return fail(db_error(db_));
    return revision;
}

LibraryResult<preset::TonePreset> ToneLibrary::load(const std::string& id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT json FROM presets WHERE id = ?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"preset not found"};
    return decode(query.value(0).toString());
}

LibraryResult<preset::TonePreset> ToneLibrary::load_revision(const std::string& id,
                                                              int revision) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT json FROM revisions WHERE preset_id = ? AND revision = ?");
    query.addBindValue(qtext(id));
    query.addBindValue(revision);
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"revision not found"};
    return decode(query.value(0).toString());
}

LibraryResult<std::vector<int>> ToneLibrary::revision_numbers(const std::string& id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT revision FROM revisions WHERE preset_id = ? ORDER BY revision DESC");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    std::vector<int> numbers;
    while (query.next()) numbers.push_back(query.value(0).toInt());
    return numbers;
}

LibraryResult<int> ToneLibrary::restore_revision(const std::string& id, int revision) {
    const auto old = load_revision(id, revision);
    if (const auto* error = std::get_if<LibraryError>(&old)) return *error;
    return save(std::get<preset::TonePreset>(old));
}

LibraryResult<int> ToneLibrary::duplicate(const std::string& id, const std::string& new_id,
                                         const std::string& new_name) {
    const auto revisions = revision_numbers(id);
    if (const auto* error = std::get_if<LibraryError>(&revisions)) return *error;
    const auto* numbers = std::get_if<std::vector<int>>(&revisions);
    if (!numbers || numbers->empty()) return LibraryError{"source preset has no saved revision"};
    return branch_revision(id, numbers->front(), new_id, new_name);
}

LibraryResult<int> ToneLibrary::branch_revision(const std::string& id, int revision,
                                               const std::string& new_id,
                                               const std::string& new_name) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (new_id.empty() || new_name.empty()) return LibraryError{"branch ID and name are required"};
    QSqlQuery query(db_);
    query.prepare("SELECT 1 FROM presets WHERE id = ?");
    query.addBindValue(qtext(new_id));
    if (!query.exec()) return sql_error(query);
    if (query.next()) return LibraryError{"new preset ID already exists"};
    query.finish();
    const auto source = load_revision(id, revision);
    if (const auto* error = std::get_if<LibraryError>(&source)) return *error;
    auto copy = std::get<preset::TonePreset>(source);
    copy.id = new_id;
    copy.name = new_name;
    return save(copy);
}

std::optional<LibraryError> ToneLibrary::set_favorite(const std::string& id, bool favorite) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("UPDATE presets SET favorite = ? WHERE id = ?");
    query.addBindValue(favorite ? 1 : 0);
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (query.numRowsAffected() != 1) return LibraryError{"preset not found"};
    return std::nullopt;
}

LibraryResult<std::vector<PresetSummary>> ToneLibrary::search(const std::string& text,
                                                               const std::string& tag,
                                                               bool favorites_only) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    if (!query.exec("SELECT id,name,engine_id,firmware_version,notes,favorite,current_revision "
                    "FROM presets ORDER BY name COLLATE NOCASE, id")) {
        return sql_error(query);
    }
    const auto needle = qtext(text);
    const auto wanted_tag = qtext(tag);
    std::vector<PresetSummary> matches;
    while (query.next()) {
        PresetSummary summary{utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                              utf8(query.value(2).toString()), utf8(query.value(3).toString()),
                              utf8(query.value(4).toString()), {}, query.value(5).toBool(),
                              query.value(6).toInt()};
        QSqlQuery tags_query(db_);
        tags_query.prepare("SELECT tag FROM tags WHERE preset_id = ? ORDER BY tag");
        tags_query.addBindValue(qtext(summary.id));
        if (!tags_query.exec()) return sql_error(tags_query);
        while (tags_query.next()) summary.tags.push_back(utf8(tags_query.value(0).toString()));
        if (favorites_only && !summary.favorite) continue;
        if (!wanted_tag.isEmpty() &&
            !std::any_of(summary.tags.begin(), summary.tags.end(), [&](const auto& item) {
                return qtext(item).compare(wanted_tag, Qt::CaseInsensitive) == 0;
            })) continue;
        bool text_matches = needle.isEmpty() ||
                            qtext(summary.name).contains(needle, Qt::CaseInsensitive) ||
                            qtext(summary.notes).contains(needle, Qt::CaseInsensitive);
        for (const auto& item : summary.tags) {
            if (qtext(item).contains(needle, Qt::CaseInsensitive)) text_matches = true;
        }
        if (text_matches) matches.push_back(std::move(summary));
    }
    return matches;
}

std::optional<LibraryError> ToneLibrary::save_setlist(const Setlist& setlist) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (setlist.id.empty() || setlist.name.empty())
        return LibraryError{"setlist ID and name must not be empty"};
    std::map<std::string, std::string> target_slots;
    for (const auto& entry : setlist.entries) {
        if (entry.song.empty() || entry.section.empty() || entry.preset_id.empty())
            return LibraryError{"each entry needs a song, section, and local preset ID"};
        if (!entry.target_slot.empty()) {
            const auto [iterator, inserted] = target_slots.emplace(entry.target_slot, entry.preset_id);
            if (!inserted && iterator->second != entry.preset_id)
                return LibraryError{"one target slot maps to different presets in this setlist"};
        }
    }
    if (!db_.transaction()) return db_error(db_);
    auto fail = [&](LibraryError error) -> std::optional<LibraryError> {
        db_.rollback();
        return error;
    };
    QSqlQuery query(db_);
    query.prepare("INSERT INTO setlists(id,name) VALUES(?,?) "
                  "ON CONFLICT(id) DO UPDATE SET name=excluded.name");
    query.addBindValue(qtext(setlist.id));
    query.addBindValue(qtext(setlist.name));
    if (!query.exec()) return fail(sql_error(query));
    query.prepare("DELETE FROM setlist_entries WHERE setlist_id = ?");
    query.addBindValue(qtext(setlist.id));
    if (!query.exec()) return fail(sql_error(query));
    for (std::size_t index = 0; index < setlist.entries.size(); ++index) {
        const auto& entry = setlist.entries[index];
        query.prepare("INSERT INTO setlist_entries(setlist_id,position,song,section,preset_id,"
                      "target_slot,notes) VALUES(?,?,?,?,?,?,?)");
        query.addBindValue(qtext(setlist.id));
        query.addBindValue(static_cast<qlonglong>(index));
        query.addBindValue(qtext(entry.song));
        query.addBindValue(qtext(entry.section));
        query.addBindValue(qtext(entry.preset_id));
        query.addBindValue(qtext(entry.target_slot));
        query.addBindValue(qtext(entry.notes));
        if (!query.exec()) return fail(sql_error(query));
    }
    if (!db_.commit()) return fail(db_error(db_));
    return std::nullopt;
}

LibraryResult<Setlist> ToneLibrary::load_setlist(const std::string& id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT name FROM setlists WHERE id = ?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"setlist not found"};
    Setlist result{id, utf8(query.value(0).toString()), {}};
    query.finish();
    query.prepare("SELECT song,section,preset_id,target_slot,notes FROM setlist_entries "
                  "WHERE setlist_id = ? ORDER BY position");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    while (query.next()) {
        result.entries.push_back({utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                                  utf8(query.value(2).toString()), utf8(query.value(3).toString()),
                                  utf8(query.value(4).toString())});
    }
    return result;
}

LibraryResult<std::vector<SetlistSummary>> ToneLibrary::list_setlists() const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    if (!query.exec("SELECT s.id,s.name,COUNT(e.position) FROM setlists s "
                    "LEFT JOIN setlist_entries e ON e.setlist_id=s.id "
                    "GROUP BY s.id,s.name ORDER BY s.name COLLATE NOCASE,s.id"))
        return sql_error(query);
    std::vector<SetlistSummary> result;
    while (query.next()) {
        result.push_back({utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                          query.value(2).toInt()});
    }
    return result;
}

std::optional<LibraryError> ToneLibrary::export_backup(const QString& path) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (path.isEmpty()) return LibraryError{"backup destination is empty"};
    const QFileInfo destination(path);
    if (!destination.dir().exists()) return LibraryError{"backup destination directory does not exist"};
    if (destination.exists()) return LibraryError{"backup destination already exists"};
    const QFileInfo source(db_.databaseName());
    if (destination.absoluteFilePath().compare(source.absoluteFilePath(), Qt::CaseInsensitive) == 0)
        return LibraryError{"cannot back up over the open library"};
    QSqlQuery query(db_);
    query.prepare("VACUUM INTO ?");
    query.addBindValue(destination.absoluteFilePath());
    if (!query.exec()) return sql_error(query);
    return std::nullopt;
}

std::optional<LibraryError> ToneLibrary::attach_audio(const AudioSourceSummary& source,
                                                       const QByteArray& wav_data) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (source.id.empty() || source.preset_id.empty() || source.filename.empty() ||
        source.filename.find_first_of("/\\") != std::string::npos)
        return LibraryError{"audio source needs an ID, preset ID, and filename without path separators"};
    if (source.role != "reference" && source.role != "di" && source.role != "candidate")
        return LibraryError{"audio role must be reference, di, or candidate"};
    constexpr qsizetype limit = 64 * 1024 * 1024;
    if (wav_data.isEmpty() || wav_data.size() > limit)
        return LibraryError{"WAV attachment must be between 1 byte and 64 MiB"};
    const std::string bytes(wav_data.constData(), static_cast<std::size_t>(wav_data.size()));
    std::istringstream stream(bytes, std::ios::binary);
    if (!std::holds_alternative<audio::WavInfo>(audio::inspect_wav(stream)))
        return LibraryError{"audio attachment is not a valid supported WAV"};
    const auto hash = QCryptographicHash::hash(wav_data, QCryptographicHash::Sha256).toHex();
    QSqlQuery query(db_);
    query.prepare("INSERT INTO audio_sources(id,preset_id,role,filename,notes,sha256,byte_size,data) "
                  "VALUES(?,?,?,?,?,?,?,?)");
    query.addBindValue(qtext(source.id));
    query.addBindValue(qtext(source.preset_id));
    query.addBindValue(qtext(source.role));
    query.addBindValue(qtext(source.filename));
    query.addBindValue(qtext(source.notes));
    query.addBindValue(QString::fromLatin1(hash));
    query.addBindValue(static_cast<qlonglong>(wav_data.size()));
    query.addBindValue(wav_data);
    if (!query.exec()) return sql_error(query);
    return std::nullopt;
}

LibraryResult<std::vector<AudioSourceSummary>> ToneLibrary::audio_sources(
    const std::string& preset_id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT id,preset_id,role,filename,notes,sha256,byte_size "
                  "FROM audio_sources WHERE preset_id=? ORDER BY role,filename,id");
    query.addBindValue(qtext(preset_id));
    if (!query.exec()) return sql_error(query);
    std::vector<AudioSourceSummary> rows;
    while (query.next()) {
        rows.push_back({utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                        utf8(query.value(2).toString()), utf8(query.value(3).toString()),
                        utf8(query.value(4).toString()), utf8(query.value(5).toString()),
                        query.value(6).toLongLong()});
    }
    return rows;
}

LibraryResult<AudioAttachment> ToneLibrary::load_audio(const std::string& id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT id,preset_id,role,filename,notes,sha256,byte_size,data "
                  "FROM audio_sources WHERE id=?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"audio attachment not found"};
    AudioAttachment result{{utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                            utf8(query.value(2).toString()), utf8(query.value(3).toString()),
                            utf8(query.value(4).toString()), utf8(query.value(5).toString()),
                            query.value(6).toLongLong()}, query.value(7).toByteArray()};
    const auto hash = QCryptographicHash::hash(result.data, QCryptographicHash::Sha256).toHex();
    if (result.data.size() != result.summary.byte_size ||
        QString::fromLatin1(hash) != qtext(result.summary.sha256))
        return LibraryError{"audio attachment failed size or SHA-256 verification"};
    return result;
}

std::optional<LibraryError> ToneLibrary::remove_audio(const std::string& id) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("DELETE FROM audio_sources WHERE id=?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (query.numRowsAffected() != 1) return LibraryError{"audio attachment not found"};
    return std::nullopt;
}

std::optional<LibraryError> ToneLibrary::save_project(const ToneProject& project) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (project.id.empty() || project.name.empty())
        return LibraryError{"project ID and name are required"};
    if (const auto error = require_audio_role(db_, project.reference_audio_id, "reference"))
        return error;
    if (const auto error = require_audio_role(db_, project.di_audio_id, "di")) return error;
    QSqlQuery query(db_);
    query.prepare("INSERT INTO tone_projects(id,name,notes,reference_audio_id,di_audio_id) "
                  "VALUES(?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET "
                  "name=excluded.name,notes=excluded.notes,"
                  "reference_audio_id=excluded.reference_audio_id,di_audio_id=excluded.di_audio_id");
    query.addBindValue(qtext(project.id));
    query.addBindValue(qtext(project.name));
    query.addBindValue(qtext(project.notes));
    query.addBindValue(project.reference_audio_id.empty()
                           ? QVariant{} : QVariant{qtext(project.reference_audio_id)});
    query.addBindValue(project.di_audio_id.empty()
                           ? QVariant{} : QVariant{qtext(project.di_audio_id)});
    if (!query.exec()) return sql_error(query);
    return std::nullopt;
}

LibraryResult<ToneProject> ToneLibrary::load_project(const std::string& id) const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT name,notes,reference_audio_id,di_audio_id FROM tone_projects WHERE id=?");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (!query.next()) return LibraryError{"tone project not found"};
    ToneProject project{id, utf8(query.value(0).toString()), utf8(query.value(1).toString()),
                        utf8(query.value(2).toString()), utf8(query.value(3).toString()), {}};
    query.finish();
    query.prepare("SELECT id,preset_id,revision,audio_source_id,metric_profile,spectral_distance,"
                  "dynamics_distance,level_difference_db,decision,attack_distance FROM project_candidates "
                  "WHERE project_id=? ORDER BY created_at,id");
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    while (query.next()) {
        project.candidates.push_back({utf8(query.value(0).toString()), id,
            utf8(query.value(1).toString()), query.value(2).toInt(),
            utf8(query.value(3).toString()), utf8(query.value(4).toString()),
            query.value(5).toDouble(), query.value(6).toDouble(),
            query.value(7).toDouble(), utf8(query.value(8).toString()),
            query.isNull(9) ? std::optional<double>{} :
                              std::optional<double>{query.value(9).toDouble()}});
    }
    return project;
}

LibraryResult<std::vector<std::pair<std::string, std::string>>> ToneLibrary::list_projects() const {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    if (!query.exec("SELECT id,name FROM tone_projects ORDER BY name COLLATE NOCASE,id"))
        return sql_error(query);
    std::vector<std::pair<std::string, std::string>> result;
    while (query.next()) result.emplace_back(utf8(query.value(0).toString()),
                                             utf8(query.value(1).toString()));
    return result;
}

std::optional<LibraryError> ToneLibrary::append_candidate(const CandidateRecord& candidate) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (candidate.id.empty() || candidate.project_id.empty() || candidate.preset_id.empty() ||
        candidate.revision <= 0)
        return LibraryError{"candidate needs ID, project, preset, and saved revision"};
    if (candidate.metric_profile != "aligned" && candidate.metric_profile != "reference")
        return LibraryError{"candidate metric profile must be aligned or reference"};
    if (!std::isfinite(candidate.spectral_distance) || candidate.spectral_distance < 0 ||
        !std::isfinite(candidate.dynamics_distance) || candidate.dynamics_distance < 0 ||
        !std::isfinite(candidate.level_difference_db) ||
        (candidate.attack_distance &&
         (!std::isfinite(*candidate.attack_distance) || *candidate.attack_distance < 0)))
        return LibraryError{"candidate measurements must be finite and distances nonnegative"};
    if (candidate.decision != "undecided" && candidate.decision != "keep" &&
        candidate.decision != "retry")
        return LibraryError{"candidate decision must be undecided, keep, or retry"};
    if (const auto error = require_audio_role(db_, candidate.audio_source_id, "candidate"))
        return error;
    QSqlQuery query(db_);
    query.prepare("INSERT INTO project_candidates(id,project_id,preset_id,revision,"
                  "audio_source_id,metric_profile,spectral_distance,dynamics_distance,"
                  "level_difference_db,decision,attack_distance) VALUES(?,?,?,?,?,?,?,?,?,?,?)");
    query.addBindValue(qtext(candidate.id));
    query.addBindValue(qtext(candidate.project_id));
    query.addBindValue(qtext(candidate.preset_id));
    query.addBindValue(candidate.revision);
    query.addBindValue(candidate.audio_source_id.empty()
                           ? QVariant{} : QVariant{qtext(candidate.audio_source_id)});
    query.addBindValue(qtext(candidate.metric_profile));
    query.addBindValue(candidate.spectral_distance);
    query.addBindValue(candidate.dynamics_distance);
    query.addBindValue(candidate.level_difference_db);
    query.addBindValue(qtext(candidate.decision));
    query.addBindValue(candidate.attack_distance ? QVariant{*candidate.attack_distance} : QVariant{});
    if (!query.exec()) return sql_error(query);
    return std::nullopt;
}

std::optional<LibraryError> ToneLibrary::decide_candidate(const std::string& id,
                                                           const std::string& decision) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    if (decision != "undecided" && decision != "keep" && decision != "retry")
        return LibraryError{"candidate decision must be undecided, keep, or retry"};
    QSqlQuery query(db_);
    query.prepare("UPDATE project_candidates SET decision=? WHERE id=?");
    query.addBindValue(qtext(decision));
    query.addBindValue(qtext(id));
    if (!query.exec()) return sql_error(query);
    if (query.numRowsAffected() != 1) return LibraryError{"candidate not found"};
    return std::nullopt;
}

std::optional<LibraryError> ToneLibrary::export_project_archive(
    const std::string& id, const QString& destination) const {
    const auto loaded = load_project(id);
    if (const auto* error = std::get_if<LibraryError>(&loaded)) return *error;
    const auto& project = std::get<ToneProject>(loaded);
    const QFileInfo target(destination);
    if (destination.isEmpty() || !target.isAbsolute())
        return LibraryError{"archive destination must be an absolute folder path"};
    if (target.exists()) return LibraryError{"archive destination already exists"};
    const auto parent = target.absoluteDir();
    if (!parent.exists()) return LibraryError{"archive parent folder does not exist"};
    const QString stage_path = parent.absoluteFilePath(
        ".dwsm-project-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    if (!QDir().mkdir(stage_path)) return LibraryError{"cannot create temporary archive folder"};
    struct StageCleanup {
        QString path;
        bool committed{};
        ~StageCleanup() { if (!committed) QDir(path).removeRecursively(); }
    } staging{stage_path};
    QDir staging_dir(stage_path);
    if (!staging_dir.mkdir("audio") || !staging_dir.mkdir("presets"))
        return LibraryError{"cannot create archive subfolders"};

    QJsonObject manifest{{"format", "do-we-stay-mute-tone-project"},
                         {"version", 1}, {"id", qtext(project.id)},
                         {"name", qtext(project.name)}, {"notes", qtext(project.notes)},
                         {"reference_audio_id", qtext(project.reference_audio_id)},
                         {"di_audio_id", qtext(project.di_audio_id)},
                         {"provenance", "Local metadata; candidate hardware origin is not verified."}};
    std::set<std::string> source_ids;
    if (!project.reference_audio_id.empty()) source_ids.insert(project.reference_audio_id);
    if (!project.di_audio_id.empty()) source_ids.insert(project.di_audio_id);
    std::set<std::pair<std::string, int>> revisions;
    QJsonArray candidates;
    for (const auto& candidate : project.candidates) {
        if (!candidate.audio_source_id.empty()) source_ids.insert(candidate.audio_source_id);
        revisions.insert({candidate.preset_id, candidate.revision});
        QJsonObject row{{"id", qtext(candidate.id)},
                        {"preset_id", qtext(candidate.preset_id)},
                        {"revision", candidate.revision},
                        {"audio_source_id", qtext(candidate.audio_source_id)},
                        {"metric_profile", qtext(candidate.metric_profile)},
                        {"spectral_distance", candidate.spectral_distance},
                        {"dynamics_distance", candidate.dynamics_distance},
                        {"level_difference_db", candidate.level_difference_db},
                        {"decision", qtext(candidate.decision)}};
        if (candidate.attack_distance) row.insert("attack_distance", *candidate.attack_distance);
        candidates.append(row);
    }
    manifest.insert("candidates", candidates);

    QJsonArray sources;
    for (const auto& source_id : source_ids) {
        const auto attachment = load_audio(source_id);
        if (const auto* error = std::get_if<LibraryError>(&attachment)) return *error;
        const auto& audio = std::get<AudioAttachment>(attachment);
        const auto source_revisions = revision_numbers(audio.summary.preset_id);
        const auto* numbers = std::get_if<std::vector<int>>(&source_revisions);
        if (!numbers || numbers->empty())
            return LibraryError{"audio source preset has no saved revision"};
        revisions.insert({audio.summary.preset_id, numbers->front()});
        const QString relative = QString("audio/%1.wav").arg(sources.size() + 1, 4, 10, QChar('0'));
        if (const auto error = write_archive_file(staging_dir.filePath(relative), audio.data))
            return error;
        sources.append(QJsonObject{{"id", qtext(audio.summary.id)},
            {"preset_id", qtext(audio.summary.preset_id)},
            {"role", qtext(audio.summary.role)},
            {"filename", qtext(audio.summary.filename)},
            {"notes", qtext(audio.summary.notes)},
            {"sha256", qtext(audio.summary.sha256)},
            {"byte_size", static_cast<double>(audio.summary.byte_size)},
            {"path", relative}});
    }
    manifest.insert("audio_sources", sources);

    QJsonArray snapshots;
    for (const auto& [preset_id, revision] : revisions) {
        const auto preset = load_revision(preset_id, revision);
        if (const auto* error = std::get_if<LibraryError>(&preset)) return *error;
        const auto encoded = export_preset_json(std::get<preset::TonePreset>(preset));
        if (const auto* error = std::get_if<JsonError>(&encoded))
            return LibraryError{"cannot encode archive preset: " + error->message};
        const QString relative = QString("presets/%1.json").arg(
            snapshots.size() + 1, 4, 10, QChar('0'));
        const auto& json = std::get<std::string>(encoded);
        if (const auto error = write_archive_file(staging_dir.filePath(relative),
                QByteArray(json.data(), static_cast<qsizetype>(json.size())))) return error;
        snapshots.append(QJsonObject{{"preset_id", qtext(preset_id)},
                                     {"revision", revision}, {"path", relative}});
    }
    manifest.insert("preset_revisions", snapshots);
    if (const auto error = write_archive_file(staging_dir.filePath("project.json"),
            QJsonDocument(manifest).toJson(QJsonDocument::Indented))) return error;
    if (target.exists()) return LibraryError{"archive destination appeared during export"};
    if (!QDir().rename(stage_path, destination))
        return LibraryError{"cannot finalize archive folder"};
    staging.committed = true;
    return std::nullopt;
}

} // namespace dwsm::services
