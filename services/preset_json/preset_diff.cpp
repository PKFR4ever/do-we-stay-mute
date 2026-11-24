#include "services/preset_json/preset_diff.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>

#include <algorithm>

namespace dwsm::services {
namespace {

std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

QString pointer_part(QString name) {
    name.replace('~', "~0");
    name.replace('/', "~1");
    return name;
}

std::string display(const QJsonValue& value) {
    if (value.isUndefined()) return "<missing>";
    const QJsonArray wrapper{value};
    const auto bytes = QJsonDocument(wrapper).toJson(QJsonDocument::Compact);
    return std::string(bytes.constData() + 1, static_cast<std::size_t>(bytes.size() - 2));
}

void compare(const QJsonValue& before, const QJsonValue& after, const QString& path,
             std::vector<PresetChange>& changes) {
    if (before == after) return;
    if (before.isObject() && after.isObject()) {
        const auto left = before.toObject();
        const auto right = after.toObject();
        QSet<QString> keys;
        for (auto it = left.begin(); it != left.end(); ++it) keys.insert(it.key());
        for (auto it = right.begin(); it != right.end(); ++it) keys.insert(it.key());
        auto sorted = keys.values();
        std::sort(sorted.begin(), sorted.end());
        for (const auto& key : sorted)
            compare(left.value(key), right.value(key), path + '/' + pointer_part(key), changes);
        return;
    }
    if (before.isArray() && after.isArray()) {
        const auto left = before.toArray();
        const auto right = after.toArray();
        for (qsizetype index = 0; index < std::max(left.size(), right.size()); ++index)
            compare(index < left.size() ? left.at(index) : QJsonValue(QJsonValue::Undefined),
                    index < right.size() ? right.at(index) : QJsonValue(QJsonValue::Undefined),
                    path + '/' + QString::number(index), changes);
        return;
    }
    changes.push_back({utf8(path), display(before), display(after)});
}

} // namespace

PresetDiffResult diff_presets(const preset::TonePreset& before,
                              const preset::TonePreset& after) {
    const auto left = export_preset_json(before);
    if (const auto* error = std::get_if<JsonError>(&left)) return *error;
    const auto right = export_preset_json(after);
    if (const auto* error = std::get_if<JsonError>(&right)) return *error;
    const auto a = QJsonDocument::fromJson(QByteArray::fromStdString(std::get<std::string>(left)));
    const auto b = QJsonDocument::fromJson(QByteArray::fromStdString(std::get<std::string>(right)));
    std::vector<PresetChange> changes;
    compare(a.object(), b.object(), {}, changes);
    return changes;
}

} // namespace dwsm::services
