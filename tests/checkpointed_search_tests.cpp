#include "services/session/checkpointed_search.hpp"
#include "services/session/search_checkpoint.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

#include <cstdint>
#include <iostream>
#include <stop_token>
#include <string>
#include <variant>

#ifdef slots
#undef slots
#endif

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto path = QCoreApplication::applicationDirPath() + "/checkpointed-" +
                      QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json";
    dwsm::preset::TonePreset initial;
    initial.id = "session-test";
    initial.name = "test";
    initial.engine_id = "synthetic";
    initial.firmware_version = "test";
    initial.modules.push_back({"AMP", "model", true, {{"gain", std::int64_t{0}}}});
    dwsm::preset::EngineCapabilities caps;
    caps.engine_id = "synthetic";
    caps.firmware_version = "test";
    caps.slots["AMP"]["model"].parameters["gain"] =
        dwsm::preset::IntegerRange{0, 20, 1, ""};
    const std::vector<dwsm::optimizer::SearchParameter> parameters{{"AMP", "gain", false}};
    const dwsm::optimizer::SearchConfig config{20, 8, 85};
    auto evaluate = [](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
        const auto gain = std::get<std::int64_t>(tone.modules[0].parameters.at("gain"));
        return static_cast<double>((gain - 13) * (gain - 13));
    };
    std::stop_source stop;
    std::size_t first_calls = 0;
    const auto interrupted = dwsm::services::run_checkpointed_search(initial, caps, parameters,
        config, [&](const auto& tone) {
            if (++first_calls == 5) stop.request_stop();
            return evaluate(tone);
        }, path, stop.get_token());
    const auto* partial = std::get_if<dwsm::optimizer::SearchRun>(&interrupted);
    if (!partial || !partial->canceled || partial->history.size() != 5) return 1;
    std::size_t resumed_calls = 0;
    const auto resumed = dwsm::services::run_checkpointed_search(initial, caps, parameters,
        config, [&](const auto& tone) {
            ++resumed_calls;
            return evaluate(tone);
        }, path);
    const auto* completed = std::get_if<dwsm::optimizer::SearchRun>(&resumed);
    if (!completed || completed->canceled || completed->history.size() <= 5 ||
        resumed_calls + first_calls != completed->history.size()) return 1;
    std::size_t repeated_calls = 0;
    const auto repeated = dwsm::services::run_checkpointed_search(initial, caps, parameters,
        config, [&](const auto& tone) {
            ++repeated_calls;
            return evaluate(tone);
        }, path);
    const auto* same = std::get_if<dwsm::optimizer::SearchRun>(&repeated);
    if (!same || repeated_calls != 0 ||
        same->history.size() != completed->history.size()) return 1;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return 1;
    const auto original = file.readAll();
    file.close();
    auto different = config;
    different.seed = 86;
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::services::run_checkpointed_search(initial, caps, parameters,
                                                     different, evaluate, path))) return 1;
    if (!file.open(QIODevice::ReadOnly) || file.readAll() != original) return 1;
    file.close();
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write("{invalid", 8) != 8) return 1;
    file.close();
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::services::run_checkpointed_search(initial, caps, parameters,
                                                     config, evaluate, path))) return 1;
    const auto unwritable = QCoreApplication::applicationDirPath() + "/missing-" +
                            QUuid::createUuid().toString(QUuid::WithoutBraces) +
                            "/checkpoint.json";
    const auto failed_write = dwsm::services::run_checkpointed_search(
        initial, caps, parameters, config, evaluate, unwritable);
    const auto* failure = std::get_if<dwsm::optimizer::SearchFailure>(&failed_write);
    if (!failure || failure->message.find("checkpoint write failed") == std::string::npos ||
        QFileInfo::exists(unwritable)) return 1;
    QFile::remove(path);
    std::cout << "checkpointed search tests passed\n";
    return 0;
}
