#include "services/session/search_checkpoint.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QUuid>

#include <cstdint>
#include <iostream>
#include <stop_token>
#include <variant>

#ifdef slots
#undef slots
#endif

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const auto path = QCoreApplication::applicationDirPath() + "/search-" +
                      QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json";
    dwsm::preset::TonePreset initial;
    initial.id = "checkpoint-test";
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
    const dwsm::optimizer::SearchConfig config{20, 8, 1234567890123456789ULL};
    auto evaluate = [](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
        const auto gain = std::get<std::int64_t>(tone.modules[0].parameters.at("gain"));
        return static_cast<double>((gain - 13) * (gain - 13));
    };
    std::stop_source stop;
    std::size_t evaluated = 0;
    const auto interrupted = dwsm::optimizer::search_bounded(initial, caps, parameters, config,
        [&](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
            if (++evaluated == 5) stop.request_stop();
            return evaluate(tone);
        }, [&](const dwsm::optimizer::SearchRun& run) {
            return !dwsm::services::save_search_checkpoint(run, path);
        }, stop.get_token());
    const auto* partial = std::get_if<dwsm::optimizer::SearchRun>(&interrupted);
    if (!partial || !partial->canceled || partial->history.size() != 5) return 1;
    const auto loaded = dwsm::services::load_search_checkpoint(path);
    const auto* restored = std::get_if<dwsm::optimizer::SearchRun>(&loaded);
    if (!restored || restored->config != config || restored->initial != initial ||
        restored->history.size() != 5 || restored->best_index != partial->best_index) return 1;
    std::size_t new_evaluations = 0;
    const auto resumed = dwsm::optimizer::search_bounded(initial, caps, parameters, config,
        [&](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
            ++new_evaluations;
            return evaluate(tone);
        }, [&](const dwsm::optimizer::SearchRun& run) {
            return !dwsm::services::save_search_checkpoint(run, path);
        }, {}, restored);
    const auto* final = std::get_if<dwsm::optimizer::SearchRun>(&resumed);
    if (!final || final->canceled || final->history.size() <= 5 ||
        new_evaluations + 5 != final->history.size()) return 1;
    const auto persisted = dwsm::services::load_search_checkpoint(path);
    const auto* persisted_run = std::get_if<dwsm::optimizer::SearchRun>(&persisted);
    if (!persisted_run || persisted_run->history.size() != final->history.size() ||
        persisted_run->best_index != final->best_index) return 1;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write("{invalid", 8) != 8) return 1;
    file.close();
    if (!std::holds_alternative<dwsm::services::CheckpointError>(
            dwsm::services::load_search_checkpoint(path))) return 1;
    QFile::remove(path);
    std::cout << "search checkpoint tests passed\n";
    return 0;
}
