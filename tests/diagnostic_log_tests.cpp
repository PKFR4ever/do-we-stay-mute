#include "services/session/diagnostic_log.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <iostream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto path = QCoreApplication::applicationDirPath() + "/diagnostic-test-" +
                      QUuid::createUuid().toString(QUuid::WithoutBraces) + ".jsonl";
    dwsm::services::DiagnosticLog log(path, 150);
    const bool bad = log.append("Bad Code");
    const bool first = log.append("app_started");
    const bool second = log.append("endpoints_complete");
    const bool third = log.append("app_closed");
    if (bad || !first || !second || !third) {
        std::cerr << "append failed: " << bad << first << second << third << '\n';
        return 1;
    }
    QFile current(path), previous(path + ".1");
    if (!current.open(QIODevice::ReadOnly) || !previous.open(QIODevice::ReadOnly)) {
        std::cerr << "missing current or rotated file\n";
        return 1;
    }
    const auto current_lines = current.readAll().split('\n');
    const auto previous_lines = previous.readAll().split('\n');
    if (current_lines.size() != 2 || previous_lines.size() < 2) {
        std::cerr << "unexpected line counts " << current_lines.size() << " / "
                  << previous_lines.size() << '\n';
        return 1;
    }
    const auto event = QJsonDocument::fromJson(current_lines[0]).object();
    if (event.value("code") != "app_closed" ||
        event.value("time_utc").toString().isEmpty()) {
        std::cerr << "unexpected last event\n";
        return 1;
    }
    current.close();
    previous.close();
    QFile::remove(path);
    QFile::remove(path + ".1");
    return 0;
}
