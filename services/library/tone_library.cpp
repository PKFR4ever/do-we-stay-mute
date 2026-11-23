#include "services/library/tone_library.hpp"

#include "services/preset_json/preset_json.hpp"

#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <algorithm>
#include <limits>
#include <utility>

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
    if (schema_version > 1) return LibraryError{"library schema is newer than this application"};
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
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    QSqlQuery query(db_);
    query.prepare("SELECT 1 FROM presets WHERE id = ?");
    query.addBindValue(qtext(new_id));
    if (!query.exec()) return sql_error(query);
    if (query.next()) return LibraryError{"new preset ID already exists"};
    query.finish();
    const auto source = load(id);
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

} // namespace dwsm::services
