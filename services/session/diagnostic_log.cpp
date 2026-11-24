#include "services/session/diagnostic_log.hpp"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <utility>

namespace dwsm::services {

DiagnosticLog::DiagnosticLog(QString path, std::size_t max_bytes)
    : path_(std::move(path)), max_bytes_(max_bytes) {}

bool DiagnosticLog::append(const QString& code) {
    if (path_.isEmpty() || code.isEmpty() || code.size() > 48 || max_bytes_ == 0)
        return false;
    for (const QChar character : code) {
        const auto value = character.unicode();
        if (!((value >= 'a' && value <= 'z') ||
              (value >= '0' && value <= '9') || value == '_'))
            return false;
    }
    const auto line = QJsonDocument(QJsonObject{
        {"time_utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {"code", code},
    }).toJson(QJsonDocument::Compact) + '\n';
    if (static_cast<std::size_t>(line.size()) > max_bytes_) return false;
    QFile current(path_);
    if (current.exists() && current.size() + line.size() > static_cast<qint64>(max_bytes_)) {
        const QString previous = path_ + ".1";
        if (QFile::exists(previous) && !QFile::remove(previous)) return false;
        if (!current.rename(previous)) return false;
    }
    QFile output(path_);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Append)) return false;
    return output.write(line) == line.size() && output.flush();
}

} // namespace dwsm::services
