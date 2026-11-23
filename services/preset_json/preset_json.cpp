#include "services/preset_json/preset_json.hpp"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QString>

#include <cmath>
#include <limits>
#include <utility>

namespace dwsm::services {
namespace {

std::string utf8(const QString& value) { return value.toUtf8().toStdString(); }
QString qt_string(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

bool string_field(const QJsonObject& object, const char* key, std::string& out) {
    const auto value = object.value(QLatin1String(key));
    if (!value.isString()) return false;
    out = utf8(value.toString());
    return true;
}

JsonError bad(const std::string& path) { return {"invalid or missing field: " + path}; }

} // namespace

PresetImport import_preset_json(std::string_view bytes) {
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return JsonError{"JSON input is too large"};
    }
    QJsonParseError parse_error{};
    const auto document = QJsonDocument::fromJson(
        QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !document.isObject()) {
        return JsonError{"invalid JSON object: " + utf8(parse_error.errorString())};
    }
    const auto root = document.object();
    if (!root.value("schema_version").isDouble() ||
        root.value("schema_version").toInt() != 1) {
        return JsonError{"unsupported preset schema version"};
    }
    preset::TonePreset tone;
    if (!string_field(root, "id", tone.id)) return bad("id");
    if (!string_field(root, "name", tone.name)) return bad("name");
    if (!string_field(root, "engine_id", tone.engine_id)) return bad("engine_id");
    if (!string_field(root, "firmware_version", tone.firmware_version)) {
        return bad("firmware_version");
    }
    if (!string_field(root, "notes", tone.notes)) return bad("notes");
    if (!root.value("tags").isArray()) return bad("tags");
    for (const auto& tag : root.value("tags").toArray()) {
        if (!tag.isString()) return bad("tags[]");
        tone.tags.push_back(utf8(tag.toString()));
    }
    if (!root.value("modules").isArray()) return bad("modules");
    for (const auto& value : root.value("modules").toArray()) {
        if (!value.isObject()) return bad("modules[]");
        const auto object = value.toObject();
        preset::EffectModuleState module;
        if (!string_field(object, "slot_id", module.slot_id)) return bad("modules[].slot_id");
        if (!string_field(object, "model_id", module.model_id)) return bad("modules[].model_id");
        if (!object.value("enabled").isBool()) return bad("modules[].enabled");
        module.enabled = object.value("enabled").toBool();
        if (!object.value("parameters").isObject()) return bad("modules[].parameters");
        const auto parameters = object.value("parameters").toObject();
        for (auto it = parameters.begin(); it != parameters.end(); ++it) {
            if (!it.value().isObject()) return bad("modules[].parameters." + utf8(it.key()));
            const auto parameter = it.value().toObject();
            const auto type = parameter.value("type");
            const auto raw = parameter.value("raw");
            if (!type.isString()) return bad("modules[].parameters.type");
            if (type.toString() == "integer" && raw.isString()) {
                bool ok = false;
                const auto integer = raw.toString().toLongLong(&ok, 10);
                if (!ok) return bad("modules[].parameters.integer raw");
                module.parameters.emplace(utf8(it.key()), static_cast<std::int64_t>(integer));
            } else if (type.toString() == "float" && raw.isDouble() &&
                       std::isfinite(raw.toDouble())) {
                module.parameters.emplace(utf8(it.key()), raw.toDouble());
            } else if (type.toString() == "boolean" && raw.isBool()) {
                module.parameters.emplace(utf8(it.key()), raw.toBool());
            } else {
                return bad("modules[].parameters.raw");
            }
        }
        tone.modules.push_back(std::move(module));
    }
    const auto issues = preset::validate_local(tone);
    if (!issues.empty()) return JsonError{issues.front().path + ": " + issues.front().message};
    return tone;
}

PresetExport export_preset_json(const preset::TonePreset& tone) {
    const auto issues = preset::validate_local(tone);
    if (!issues.empty()) return JsonError{issues.front().path + ": " + issues.front().message};
    QJsonObject root;
    root.insert("schema_version", 1);
    root.insert("id", qt_string(tone.id));
    root.insert("name", qt_string(tone.name));
    root.insert("engine_id", qt_string(tone.engine_id));
    root.insert("firmware_version", qt_string(tone.firmware_version));
    root.insert("notes", qt_string(tone.notes));
    QJsonArray tags;
    for (const auto& tag : tone.tags) tags.append(qt_string(tag));
    root.insert("tags", tags);
    QJsonArray modules;
    for (const auto& module : tone.modules) {
        QJsonObject object;
        object.insert("slot_id", qt_string(module.slot_id));
        object.insert("model_id", qt_string(module.model_id));
        object.insert("enabled", module.enabled);
        QJsonObject parameters;
        for (const auto& [id, value] : module.parameters) {
            QJsonObject item;
            if (const auto* integer = std::get_if<std::int64_t>(&value)) {
                item.insert("type", "integer");
                item.insert("raw", QString::number(static_cast<qlonglong>(*integer)));
            } else if (const auto* floating = std::get_if<double>(&value)) {
                item.insert("type", "float");
                item.insert("raw", *floating);
            } else {
                item.insert("type", "boolean");
                item.insert("raw", std::get<bool>(value));
            }
            parameters.insert(qt_string(id), item);
        }
        object.insert("parameters", parameters);
        modules.append(object);
    }
    root.insert("modules", modules);
    return QJsonDocument(root).toJson(QJsonDocument::Indented).toStdString();
}

} // namespace dwsm::services
