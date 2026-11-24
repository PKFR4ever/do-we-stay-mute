#include "services/session/search_checkpoint.hpp"

#include "services/preset_json/preset_json.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

#include <cmath>
#include <limits>

namespace dwsm::services {
namespace {

constexpr qint64 max_bytes = 16 * 1024 * 1024;

QString qtext(const std::string& text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

std::variant<QJsonObject, CheckpointError> encode_preset(const preset::TonePreset& tone) {
    const auto encoded = export_preset_json(tone);
    if (const auto* error = std::get_if<JsonError>(&encoded))
        return CheckpointError{"cannot encode checkpoint preset: " + error->message};
    const auto& bytes = std::get<std::string>(encoded);
    const auto document = QJsonDocument::fromJson(
        QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())));
    if (!document.isObject()) return CheckpointError{"checkpoint preset is not an object"};
    return document.object();
}

std::variant<preset::TonePreset, CheckpointError> decode_preset(const QJsonValue& value) {
    if (!value.isObject()) return CheckpointError{"checkpoint preset is missing"};
    const auto bytes = QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact);
    const auto decoded = import_preset_json(std::string_view(
        bytes.constData(), static_cast<std::size_t>(bytes.size())));
    if (const auto* error = std::get_if<JsonError>(&decoded))
        return CheckpointError{"invalid checkpoint preset: " + error->message};
    return std::get<preset::TonePreset>(decoded);
}

QString origin_name(optimizer::CandidateOrigin origin) {
    switch (origin) {
    case optimizer::CandidateOrigin::initial: return "initial";
    case optimizer::CandidateOrigin::random: return "random";
    case optimizer::CandidateOrigin::local: return "local";
    }
    return {};
}

std::optional<optimizer::CandidateOrigin> parse_origin(const QString& text) {
    if (text == "initial") return optimizer::CandidateOrigin::initial;
    if (text == "random") return optimizer::CandidateOrigin::random;
    if (text == "local") return optimizer::CandidateOrigin::local;
    return std::nullopt;
}

bool integer(const QJsonValue& value, int minimum, int maximum) {
    return value.isDouble() && std::isfinite(value.toDouble()) &&
           value.toDouble() >= minimum && value.toDouble() <= maximum &&
           std::floor(value.toDouble()) == value.toDouble();
}

} // namespace

std::optional<CheckpointError> save_search_checkpoint(const optimizer::SearchRun& run,
                                                       const QString& path) {
    if (path.isEmpty() || run.history.size() > 1000 || run.config.max_evaluations == 0 ||
        run.config.max_evaluations > 1000 ||
        run.config.random_evaluations >= run.config.max_evaluations ||
        run.history.size() > run.config.max_evaluations ||
        (run.best_index && *run.best_index >= run.history.size()))
        return CheckpointError{"checkpoint metadata is invalid"};
    const auto initial = encode_preset(run.initial);
    if (const auto* error = std::get_if<CheckpointError>(&initial)) return *error;
    QJsonArray parameters;
    for (const auto& selected : run.parameters)
        parameters.append(QJsonObject{{"slot_id", qtext(selected.slot_id)},
                                      {"parameter_id", qtext(selected.parameter_id)},
                                      {"locked", selected.locked}});
    QJsonArray history;
    for (const auto& candidate : run.history) {
        const auto encoded = encode_preset(candidate.preset);
        if (const auto* error = std::get_if<CheckpointError>(&encoded)) return *error;
        if (candidate.loss && !std::isfinite(*candidate.loss))
            return CheckpointError{"checkpoint contains a nonfinite score"};
        history.append(QJsonObject{{"preset", std::get<QJsonObject>(encoded)},
                                   {"origin", origin_name(candidate.origin)},
                                   {"loss", candidate.loss ? QJsonValue(*candidate.loss) :
                                                             QJsonValue(QJsonValue::Null)}});
    }
    const QJsonObject root{{"format", "do-we-stay-mute-search-checkpoint"},
                           {"version", 1},
                           {"initial", std::get<QJsonObject>(initial)},
                           {"max_evaluations", static_cast<int>(run.config.max_evaluations)},
                           {"random_evaluations", static_cast<int>(run.config.random_evaluations)},
                           {"seed", QString::number(run.config.seed)},
                           {"parameters", parameters}, {"history", history},
                           {"best_index", run.best_index ?
                               QJsonValue(static_cast<int>(*run.best_index)) :
                               QJsonValue(QJsonValue::Null)},
                           {"canceled", run.canceled}};
    const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (bytes.size() > max_bytes) return CheckpointError{"checkpoint exceeds 16 MiB"};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return CheckpointError{"cannot open checkpoint for atomic write: " +
                               utf8(file.errorString())};
    if (file.write(bytes) != bytes.size() || !file.commit())
        return CheckpointError{"cannot commit checkpoint: " + utf8(file.errorString())};
    return std::nullopt;
}

CheckpointLoad load_search_checkpoint(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > max_bytes)
        return CheckpointError{"checkpoint is missing or exceeds 16 MiB"};
    QJsonParseError parse_error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject())
        return CheckpointError{"checkpoint JSON is invalid"};
    const auto root = document.object();
    if (root.value("format").toString() != "do-we-stay-mute-search-checkpoint" ||
        !integer(root.value("version"), 1, 1) ||
        !integer(root.value("max_evaluations"), 1, 1000) ||
        !integer(root.value("random_evaluations"), 0, 999) ||
        !root.value("seed").isString() || !root.value("parameters").isArray() ||
        !root.value("history").isArray() || !root.value("canceled").isBool())
        return CheckpointError{"checkpoint metadata is invalid"};
    optimizer::SearchRun run;
    const auto initial = decode_preset(root.value("initial"));
    if (const auto* error = std::get_if<CheckpointError>(&initial)) return *error;
    run.initial = std::get<preset::TonePreset>(initial);
    run.config.max_evaluations = static_cast<std::size_t>(root.value("max_evaluations").toInt());
    run.config.random_evaluations = static_cast<std::size_t>(root.value("random_evaluations").toInt());
    bool seed_valid = false;
    run.config.seed = root.value("seed").toString().toULongLong(&seed_valid);
    if (!seed_valid || run.config.random_evaluations >= run.config.max_evaluations)
        return CheckpointError{"checkpoint search configuration is invalid"};
    const auto selected = root.value("parameters").toArray();
    if (selected.isEmpty() || selected.size() > 8)
        return CheckpointError{"checkpoint parameter count is invalid"};
    for (const auto& value : selected) {
        if (!value.isObject()) return CheckpointError{"checkpoint parameter is invalid"};
        const auto row = value.toObject();
        if (!row.value("slot_id").isString() || !row.value("parameter_id").isString() ||
            !row.value("locked").isBool())
            return CheckpointError{"checkpoint parameter fields are invalid"};
        run.parameters.push_back({utf8(row.value("slot_id").toString()),
                                  utf8(row.value("parameter_id").toString()),
                                  row.value("locked").toBool()});
    }
    const auto candidates = root.value("history").toArray();
    if (candidates.size() > static_cast<int>(run.config.max_evaluations))
        return CheckpointError{"checkpoint candidate count exceeds budget"};
    for (const auto& value : candidates) {
        if (!value.isObject()) return CheckpointError{"checkpoint candidate is invalid"};
        const auto row = value.toObject();
        const auto preset = decode_preset(row.value("preset"));
        if (const auto* error = std::get_if<CheckpointError>(&preset)) return *error;
        if (!row.value("origin").isString())
            return CheckpointError{"checkpoint candidate origin is missing"};
        const auto origin = parse_origin(row.value("origin").toString());
        if (!origin || (!row.value("loss").isNull() &&
                        (!row.value("loss").isDouble() ||
                         !std::isfinite(row.value("loss").toDouble()))))
            return CheckpointError{"checkpoint candidate origin or score is invalid"};
        run.history.push_back({std::get<preset::TonePreset>(preset), *origin,
                               row.value("loss").isNull() ? std::optional<double>{} :
                                   std::optional<double>{row.value("loss").toDouble()}});
    }
    const auto best = root.value("best_index");
    if (!best.isNull()) {
        if (!integer(best, 0, static_cast<int>(run.history.size()) - 1))
            return CheckpointError{"checkpoint best index is invalid"};
        run.best_index = static_cast<std::size_t>(best.toInt());
    }
    run.canceled = root.value("canceled").toBool();
    return run;
}

} // namespace dwsm::services
