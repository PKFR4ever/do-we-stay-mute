#include "services/library/tone_library.hpp"

#include "services/preset_json/preset_json.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

#include <cmath>
#include <initializer_list>
#include <map>
#include <limits>
#include <set>

namespace dwsm::services {
namespace {

QString qtext(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}
std::string utf8(const QString& value) { return value.toUtf8().toStdString(); }

LibraryResult<QByteArray> archive_file(const QDir& root, const QString& relative,
                                       const QString& prefix, qint64 limit) {
    const QString extension = prefix == "audio" ? "wav" : "json";
    const QRegularExpression safe("^" + QRegularExpression::escape(prefix) +
                                  "/[0-9]{4}\\." + extension + "$");
    if (!safe.match(relative).hasMatch()) return LibraryError{"unsafe archive file path"};
    const QFileInfo info(root.filePath(relative));
    const QString base = QDir::fromNativeSeparators(
        QFileInfo(root.absolutePath()).canonicalFilePath());
    const QString path = QDir::fromNativeSeparators(info.canonicalFilePath());
    if (base.isEmpty() || path.isEmpty() ||
        !path.startsWith(base + "/", Qt::CaseInsensitive))
        return LibraryError{"archive file escapes its folder"};
    if (!info.isFile() || info.size() <= 0 || info.size() > limit)
        return LibraryError{"archive file is missing or exceeds its size limit"};
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) return LibraryError{"cannot open archive file"};
    const auto data = file.readAll();
    if (data.size() != info.size()) return LibraryError{"archive file read was incomplete"};
    return data;
}

struct PresetEntry {
    int revision{};
    preset::TonePreset tone;
    QString json;
};
struct SourceEntry {
    AudioSourceSummary summary;
    QByteArray data;
};

bool has_strings(const QJsonObject& row, std::initializer_list<const char*> keys) {
    for (const char* key : keys)
        if (!row.value(QLatin1String(key)).isString()) return false;
    return true;
}

} // namespace

LibraryResult<std::string> ToneLibrary::import_project_archive(const QString& directory) {
    if (!db_.isOpen()) return LibraryError{"library is not open"};
    const QDir root(directory);
    if (!root.exists()) return LibraryError{"project archive folder does not exist"};
    QFile manifest_file(root.filePath("project.json"));
    if (!manifest_file.open(QIODevice::ReadOnly) || manifest_file.size() <= 0 ||
        manifest_file.size() > 2 * 1024 * 1024)
        return LibraryError{"project.json is missing or exceeds 2 MiB"};
    QJsonParseError parse_error;
    const auto document = QJsonDocument::fromJson(manifest_file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        return LibraryError{"project.json is invalid JSON"};
    const auto manifest = document.object();
    if (manifest.value("format").toString() != "do-we-stay-mute-tone-project" ||
        manifest.value("version").toInt() != 1)
        return LibraryError{"unsupported project archive format or version"};
    if (!has_strings(manifest, {"id", "name", "notes", "reference_audio_id",
                                "di_audio_id"}) ||
        !manifest.value("candidates").isArray() ||
        !manifest.value("audio_sources").isArray() ||
        !manifest.value("preset_revisions").isArray())
        return LibraryError{"project archive is missing required fields"};
    ToneProject project;
    project.id = utf8(manifest.value("id").toString());
    project.name = utf8(manifest.value("name").toString());
    project.notes = utf8(manifest.value("notes").toString());
    project.reference_audio_id = utf8(manifest.value("reference_audio_id").toString());
    project.di_audio_id = utf8(manifest.value("di_audio_id").toString());
    if (project.id.empty() || project.name.empty())
        return LibraryError{"archive project ID and name are required"};

    const auto snapshot_rows = manifest.value("preset_revisions").toArray();
    const auto source_rows = manifest.value("audio_sources").toArray();
    const auto candidate_rows = manifest.value("candidates").toArray();
    if (snapshot_rows.size() > 1000 || source_rows.size() > 1000 || candidate_rows.size() > 1000)
        return LibraryError{"project archive has too many records"};
    std::map<std::string, std::map<int, PresetEntry>> presets;
    std::set<QString> paths;
    qint64 total_bytes = 0;
    constexpr qint64 total_limit = 256 * 1024 * 1024;
    for (const auto& row_value : snapshot_rows) {
        if (!row_value.isObject()) return LibraryError{"invalid preset snapshot entry"};
        const auto row = row_value.toObject();
        if (!has_strings(row, {"preset_id", "path"}) ||
            !row.value("revision").isDouble())
            return LibraryError{"invalid preset snapshot fields"};
        const auto id = utf8(row.value("preset_id").toString());
        const int revision = row.value("revision").toInt();
        const auto relative = row.value("path").toString();
        if (id.empty() || revision <= 0 || !paths.insert(relative).second)
            return LibraryError{"invalid or duplicate preset snapshot"};
        const auto data = archive_file(root, relative, "presets", 1024 * 1024);
        if (const auto* error = std::get_if<LibraryError>(&data)) return *error;
        const auto& bytes = std::get<QByteArray>(data);
        total_bytes += bytes.size();
        if (total_bytes > total_limit) return LibraryError{"archive exceeds 256 MiB import limit"};
        const auto decoded = import_preset_json(std::string_view(
            bytes.constData(), static_cast<std::size_t>(bytes.size())));
        if (const auto* error = std::get_if<JsonError>(&decoded))
            return LibraryError{"invalid archived preset: " + error->message};
        auto tone = std::get<preset::TonePreset>(decoded);
        if (tone.id != id || presets[id].contains(revision))
            return LibraryError{"preset snapshot ID or revision does not match manifest"};
        presets[id].emplace(revision, PresetEntry{revision, std::move(tone),
                                                QString::fromUtf8(bytes)});
    }

    std::vector<SourceEntry> sources;
    std::map<std::string, AudioSourceSummary> source_index;
    for (const auto& row_value : source_rows) {
        if (!row_value.isObject()) return LibraryError{"invalid audio source entry"};
        const auto row = row_value.toObject();
        if (!has_strings(row, {"id", "preset_id", "role", "filename", "notes",
                               "sha256", "path"}) || !row.value("byte_size").isDouble())
            return LibraryError{"invalid audio source fields"};
        AudioSourceSummary source;
        source.id = utf8(row.value("id").toString());
        source.preset_id = utf8(row.value("preset_id").toString());
        source.role = utf8(row.value("role").toString());
        source.filename = utf8(row.value("filename").toString());
        source.notes = utf8(row.value("notes").toString());
        source.sha256 = utf8(row.value("sha256").toString());
        const auto relative = row.value("path").toString();
        if (source.id.empty() || !presets.contains(source.preset_id) ||
            !paths.insert(relative).second || source_index.contains(source.id))
            return LibraryError{"audio source has missing preset or duplicate ID/path"};
        const auto data = archive_file(root, relative, "audio", 64 * 1024 * 1024);
        if (const auto* error = std::get_if<LibraryError>(&data)) return *error;
        auto bytes = std::get<QByteArray>(data);
        total_bytes += bytes.size();
        if (total_bytes > total_limit) return LibraryError{"archive exceeds 256 MiB import limit"};
        if (!row.value("byte_size").isDouble() ||
            row.value("byte_size").toDouble() != bytes.size() ||
            qtext(source.sha256).compare(QString::fromLatin1(
                QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()),
                Qt::CaseInsensitive) != 0)
            return LibraryError{"archived WAV failed size or SHA-256 verification"};
        source_index.emplace(source.id, source);
        sources.push_back({std::move(source), std::move(bytes)});
    }
    auto has_role = [&](const std::string& id, const std::string& role) {
        return id.empty() || (source_index.contains(id) && source_index.at(id).role == role);
    };
    if (!has_role(project.reference_audio_id, "reference") ||
        !has_role(project.di_audio_id, "di"))
        return LibraryError{"project reference or DI attachment is missing or has wrong role"};

    std::set<std::string> candidate_ids;
    for (const auto& row_value : candidate_rows) {
        if (!row_value.isObject()) return LibraryError{"invalid candidate entry"};
        const auto row = row_value.toObject();
        if (!has_strings(row, {"id", "preset_id", "audio_source_id", "metric_profile",
                               "decision"}) || !row.value("revision").isDouble() ||
            !row.value("spectral_distance").isDouble() ||
            !row.value("dynamics_distance").isDouble() ||
            !row.value("level_difference_db").isDouble() ||
            (row.contains("attack_distance") && !row.value("attack_distance").isDouble()))
            return LibraryError{"invalid candidate fields"};
        CandidateRecord record;
        record.id = utf8(row.value("id").toString());
        record.project_id = project.id;
        record.preset_id = utf8(row.value("preset_id").toString());
        record.revision = row.value("revision").toInt();
        record.audio_source_id = utf8(row.value("audio_source_id").toString());
        record.metric_profile = utf8(row.value("metric_profile").toString());
        record.spectral_distance = row.value("spectral_distance").toDouble(-1);
        record.dynamics_distance = row.value("dynamics_distance").toDouble(-1);
        record.level_difference_db = row.value("level_difference_db").toDouble(
            std::numeric_limits<double>::quiet_NaN());
        record.decision = utf8(row.value("decision").toString());
        if (row.contains("attack_distance"))
            record.attack_distance = row.value("attack_distance").toDouble(-1);
        if (record.id.empty() || !candidate_ids.insert(record.id).second ||
            !presets.contains(record.preset_id) ||
            !presets.at(record.preset_id).contains(record.revision) ||
            !has_role(record.audio_source_id, "candidate") ||
            (!record.audio_source_id.empty() &&
             source_index.at(record.audio_source_id).preset_id != record.preset_id))
            return LibraryError{"candidate references a missing or mismatched archived record"};
        project.candidates.push_back(std::move(record));
    }

    if (!db_.transaction()) return LibraryError{utf8(db_.lastError().text())};
    auto fail = [&](LibraryError error) -> LibraryResult<std::string> {
        db_.rollback();
        return error;
    };
    QSqlQuery query(db_);
    query.prepare("SELECT 1 FROM tone_projects WHERE id=?");
    query.addBindValue(qtext(project.id));
    if (!query.exec()) return fail(LibraryError{utf8(query.lastError().text())});
    if (query.next()) return fail(LibraryError{"archive project ID already exists"});
    query.finish();
    query.prepare("INSERT INTO presets(id,name,engine_id,firmware_version,notes,json,"
                  "favorite,current_revision) VALUES(?,?,?,?,?,?,0,?)");
    for (const auto& [id, revisions] : presets) {
        const auto& latest = revisions.rbegin()->second;
        query.bindValue(0, qtext(id));
        query.bindValue(1, qtext(latest.tone.name));
        query.bindValue(2, qtext(latest.tone.engine_id));
        query.bindValue(3, qtext(latest.tone.firmware_version));
        query.bindValue(4, qtext(latest.tone.notes));
        query.bindValue(5, latest.json);
        query.bindValue(6, latest.revision);
        if (!query.exec()) return fail(LibraryError{"archive preset ID conflicts or cannot be saved: " +
                                                    utf8(query.lastError().text())});
    }
    query.finish();
    query.prepare("INSERT INTO revisions(preset_id,revision,json) VALUES(?,?,?)");
    for (const auto& [id, revisions] : presets) {
        for (const auto& [revision, entry] : revisions) {
            query.bindValue(0, qtext(id));
            query.bindValue(1, revision);
            query.bindValue(2, entry.json);
            if (!query.exec()) return fail(LibraryError{utf8(query.lastError().text())});
        }
    }
    query.finish();
    query.prepare("INSERT INTO tags(preset_id,tag) VALUES(?,?)");
    for (const auto& [id, revisions] : presets) {
        for (const auto& tag : revisions.rbegin()->second.tone.tags) {
            query.bindValue(0, qtext(id));
            query.bindValue(1, qtext(tag));
            if (!query.exec()) return fail(LibraryError{utf8(query.lastError().text())});
        }
    }
    query.finish();
    for (const auto& source : sources)
        if (const auto error = attach_audio(source.summary, source.data)) return fail(*error);
    if (const auto error = save_project(project)) return fail(*error);
    for (const auto& candidate : project.candidates)
        if (const auto error = append_candidate(candidate)) return fail(*error);
    if (!db_.commit()) return fail(LibraryError{utf8(db_.lastError().text())});
    return project.id;
}

} // namespace dwsm::services
