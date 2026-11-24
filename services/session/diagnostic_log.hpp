#pragma once

#include <QString>

#include <cstddef>

namespace dwsm::services {

// Append-only JSON lines for coarse application events. Callers supply fixed
// codes, not preset names, paths, audio data, or MIDI payloads.
class DiagnosticLog {
public:
    explicit DiagnosticLog(QString path, std::size_t max_bytes = 1024 * 1024);

    bool append(const QString& code);

private:
    QString path_;
    std::size_t max_bytes_;
};

} // namespace dwsm::services
