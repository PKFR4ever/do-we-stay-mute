#include "dwsm/optimizer/staged_search.hpp"

#include <cstdint>
#include <iostream>
#include <variant>

int main() {
    dwsm::preset::TonePreset initial;
    initial.id = "stage-test";
    initial.name = "synthetic";
    initial.engine_id = "synthetic";
    initial.firmware_version = "test";
    initial.modules.push_back({"AMP", "model", true,
                               {{"gain", std::int64_t{0}}, {"tone", std::int64_t{0}}}});
    dwsm::preset::EngineCapabilities caps;
    caps.engine_id = "synthetic";
    caps.firmware_version = "test";
    caps.slots["AMP"]["model"].parameters["gain"] =
        dwsm::preset::IntegerRange{0, 10, 1, ""};
    caps.slots["AMP"]["model"].parameters["tone"] =
        dwsm::preset::IntegerRange{0, 10, 1, ""};
    const std::vector<dwsm::optimizer::SearchStage> stages{
        {{{"AMP", "gain", false}}, {25, 10, 41}},
        {{{"AMP", "tone", false}}, {25, 10, 42}}};
    auto evaluate = [](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
        const auto& values = tone.modules[0].parameters;
        const auto gain = std::get<std::int64_t>(values.at("gain"));
        const auto color = std::get<std::int64_t>(values.at("tone"));
        return static_cast<double>((gain - 7) * (gain - 7) +
                                   (color - 3) * (color - 3));
    };
    std::size_t checkpoints[2]{};
    const auto searched = dwsm::optimizer::search_staged(initial, caps, stages, evaluate,
        [&](std::size_t index, const dwsm::optimizer::SearchRun&) {
            ++checkpoints[index];
            return true;
        });
    const auto* run = std::get_if<dwsm::optimizer::StagedRun>(&searched);
    if (!run || run->canceled || run->stages.size() != 2 || !run->best_candidate ||
        run->best_candidate->first != 1) return 1;
    const auto& first = run->stages[0];
    const auto& second = run->stages[1];
    if (checkpoints[0] != first.history.size() ||
        checkpoints[1] != second.history.size() ||
        second.initial != first.history[*first.best_index].preset) return 1;
    const auto fixed_gain = std::get<std::int64_t>(second.initial.modules[0].parameters.at("gain"));
    for (const auto& candidate : first.history)
        if (std::get<std::int64_t>(candidate.preset.modules[0].parameters.at("tone")) != 0)
            return 1;
    for (const auto& candidate : second.history)
        if (std::get<std::int64_t>(candidate.preset.modules[0].parameters.at("gain")) != fixed_gain)
            return 1;
    if (*second.history[*second.best_index].loss >= *first.history[*first.best_index].loss)
        return 1;
    auto invalid_stages = stages;
    invalid_stages[1].config.max_evaluations = 1000;
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_staged(initial, caps, invalid_stages, evaluate))) return 1;
    std::cout << "staged search tests passed\n";
    return 0;
}
