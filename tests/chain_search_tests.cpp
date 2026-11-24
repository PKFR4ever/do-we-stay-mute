#include "dwsm/optimizer/chain_search.hpp"

#include <cstdint>
#include <iostream>
#include <variant>

int main() {
    dwsm::preset::EngineCapabilities caps;
    caps.engine_id = "synthetic";
    caps.firmware_version = "test";
    for (const auto* model : {"dark", "bright"})
        caps.slots["AMP"][model].parameters["gain"] =
            dwsm::preset::IntegerRange{0, 10, 1, ""};
    dwsm::preset::TonePreset initial;
    initial.id = "chain-test";
    initial.name = "synthetic";
    initial.engine_id = "synthetic";
    initial.firmware_version = "test";
    initial.modules.push_back({"AMP", "dark", true, {{"gain", std::int64_t{0}}}});
    const dwsm::optimizer::SearchStage stage{{{"AMP", "gain", false}}, {20, 8, 73}};
    auto bright = initial;
    bright.modules[0].model_id = "bright";
    std::vector<dwsm::optimizer::SearchChain> chains{{initial, {stage}},
                                                       {bright, {stage}}};
    auto evaluate = [](const dwsm::preset::TonePreset& tone) -> std::optional<double> {
        const auto gain = std::get<std::int64_t>(tone.modules[0].parameters.at("gain"));
        return static_cast<double>((gain - 7) * (gain - 7) +
                                   (tone.modules[0].model_id == "dark" ? 10 : 0));
    };
    std::size_t checkpoints[2]{};
    const auto searched = dwsm::optimizer::search_chains(chains, caps, evaluate,
        [&](std::size_t chain, std::size_t, const dwsm::optimizer::SearchRun&) {
            ++checkpoints[chain];
            return true;
        });
    const auto* result = std::get_if<dwsm::optimizer::ChainSearchRun>(&searched);
    if (!result || result->canceled || result->chains.size() != 2 ||
        !result->best_candidate || std::get<0>(*result->best_candidate) != 1 ||
        checkpoints[0] != result->chains[0].stages[0].history.size() ||
        checkpoints[1] != result->chains[1].stages[0].history.size()) return 1;
    chains[1].initial.modules[0].model_id = "unknown";
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_chains(chains, caps, evaluate))) return 1;
    chains[1].initial = bright;
    chains[1].stages[0].config.max_evaluations = 1000;
    if (!std::holds_alternative<dwsm::optimizer::SearchFailure>(
            dwsm::optimizer::search_chains(chains, caps, evaluate))) return 1;
    std::cout << "chain search tests passed\n";
    return 0;
}
