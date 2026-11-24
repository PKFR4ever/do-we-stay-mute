#include "dwsm/optimizer/bounded_search.hpp"

#include <cmath>
#include <iostream>
#include <stop_token>
#include <variant>

namespace {
dwsm::preset::TonePreset preset() {
    dwsm::preset::TonePreset tone;
    tone.id = "test-1";
    tone.name = "synthetic";
    tone.engine_id = "test-engine";
    tone.firmware_version = "test";
    tone.modules.push_back({"AMP", "test-model", true,
                            {{"gain", std::int64_t{0}}, {"tone", std::int64_t{0}},
                             {"volume", std::int64_t{5}}}});
    return tone;
}

dwsm::preset::EngineCapabilities capabilities() {
    dwsm::preset::EngineCapabilities caps;
    caps.engine_id = "test-engine";
    caps.firmware_version = "test";
    dwsm::preset::ModelCapabilities model;
    model.parameters["gain"] = dwsm::preset::IntegerRange{0, 10, 1, ""};
    model.parameters["tone"] = dwsm::preset::IntegerRange{0, 10, 1, ""};
    model.parameters["volume"] = dwsm::preset::IntegerRange{0, 10, 1, ""};
    caps.slots["AMP"]["test-model"] = model;
    return caps;
}
} // namespace

int main() {
    const auto base = preset();
    const auto caps = capabilities();
    const std::vector<dwsm::optimizer::SearchParameter> selected = {
        {"AMP", "gain", false}, {"AMP", "tone", false}, {"AMP", "volume", true}};
    const dwsm::optimizer::SearchConfig config{40, 12, 42};
    auto evaluator = [](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
        const auto& values = tone.modules.front().parameters;
        const auto gain = std::get<std::int64_t>(values.at("gain"));
        const auto color = std::get<std::int64_t>(values.at("tone"));
        return static_cast<double>((gain - 7) * (gain - 7) + (color - 3) * (color - 3));
    };
    std::size_t checkpoints = 0;
    const auto result = dwsm::optimizer::search_bounded(base, caps, selected, config, evaluator,
        [&](const dwsm::optimizer::SearchRun&) { ++checkpoints; return true; });
    const auto* run = std::get_if<dwsm::optimizer::SearchRun>(&result);
    if (!run || !run->best_index || run->history.empty() ||
        run->history.size() > config.max_evaluations || checkpoints != run->history.size() ||
        *run->history[*run->best_index].loss > 2.0) {
        std::cerr << "Bounded search did not improve the synthetic objective\n";
        return 1;
    }
    for (const auto& candidate : run->history) {
        if (!dwsm::preset::validate_for_engine(candidate.preset, caps).empty() ||
            std::get<std::int64_t>(candidate.preset.modules.front().parameters.at("volume")) != 5)
            return 1;
    }
    std::stop_source source;
    std::size_t evaluated = 0;
    const auto canceled = dwsm::optimizer::search_bounded(base, caps, selected, config,
        [&](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
            if (++evaluated == 5) source.request_stop();
            return evaluator(tone);
        }, {}, source.get_token());
    const auto* stopped = std::get_if<dwsm::optimizer::SearchRun>(&canceled);
    if (!stopped || !stopped->canceled || stopped->history.size() != 5) return 1;
    std::size_t resumed_evaluations = 0;
    std::size_t resumed_checkpoints = 0;
    const auto resumed = dwsm::optimizer::search_bounded(base, caps, selected, config,
        [&](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
            ++resumed_evaluations;
            return evaluator(tone);
        }, [&](const dwsm::optimizer::SearchRun&) {
            ++resumed_checkpoints;
            return true;
        },
        {}, stopped);
    const auto* continued = std::get_if<dwsm::optimizer::SearchRun>(&resumed);
    if (!continued || continued->canceled ||
        continued->history.size() != run->history.size() ||
        resumed_evaluations + stopped->history.size() != run->history.size() ||
        resumed_checkpoints != resumed_evaluations ||
        continued->best_index != run->best_index) return 1;
    for (std::size_t i = 0; i < run->history.size(); ++i) {
        if (continued->history[i].preset != run->history[i].preset ||
            continued->history[i].origin != run->history[i].origin ||
            continued->history[i].loss != run->history[i].loss) return 1;
    }
    auto invalid_resume = *stopped;
    invalid_resume.history[1].preset.name = "tampered";
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_bounded(base, caps, selected, config, evaluator,
                                             {}, {}, &invalid_resume))) return 1;
    std::size_t failed_evaluations = 0;
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_bounded(base, caps, selected, config,
                [&](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
                    ++failed_evaluations;
                    return evaluator(tone);
                }, [](const dwsm::optimizer::SearchRun&) { return false; })) ||
        failed_evaluations != 1) return 1;

    auto unknown = caps;
    unknown.slots.clear();
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_bounded(base, unknown, selected, config, evaluator))) return 1;
    std::cout << "bounded search tests passed\n";
    return 0;
}
