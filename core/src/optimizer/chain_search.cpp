#include "dwsm/optimizer/chain_search.hpp"

#include <string>

namespace dwsm::optimizer {

ChainSearchResult search_chains(const std::vector<SearchChain>& chains,
                                const preset::EngineCapabilities& capabilities,
                                const Evaluator& evaluate,
                                const ChainCheckpoint& checkpoint,
                                std::stop_token stop) {
    if (chains.empty() || chains.size() > 8)
        return SearchFailure{"select 1..8 candidate effect chains"};
    std::size_t total_budget = 0;
    for (const auto& chain : chains) {
        if (chain.stages.empty() || chain.stages.size() > 4)
            return SearchFailure{"each chain needs 1..4 stages"};
        if (!preset::validate_for_engine(chain.initial, capabilities).empty())
            return SearchFailure{"candidate chain is not valid for this engine registry"};
        for (const auto& stage : chain.stages) {
            if (stage.config.max_evaluations == 0 ||
                stage.config.max_evaluations > 1000 ||
                total_budget > 1000 - stage.config.max_evaluations)
                return SearchFailure{"combined chain search budget exceeds 1000"};
            total_budget += stage.config.max_evaluations;
        }
    }
    ChainSearchRun result;
    std::optional<double> best_loss;
    for (std::size_t index = 0; index < chains.size(); ++index) {
        if (stop.stop_requested()) {
            result.canceled = true;
            break;
        }
        const auto& chain = chains[index];
        const auto searched = search_staged(chain.initial, capabilities, chain.stages,
            evaluate, checkpoint ? StageCheckpoint{[&](std::size_t stage,
                                                       const SearchRun& run) {
                return checkpoint(index, stage, run);
            }} : StageCheckpoint{}, stop);
        if (const auto* error = std::get_if<SearchFailure>(&searched))
            return SearchFailure{"chain " + std::to_string(index + 1) + ": " +
                                 error->message};
        result.chains.push_back(std::get<StagedRun>(searched));
        const auto& run = result.chains.back();
        if (run.best_candidate) {
            const auto [stage, candidate] = *run.best_candidate;
            const double loss = *run.stages[stage].history[candidate].loss;
            if (!best_loss || loss < *best_loss) {
                best_loss = loss;
                result.best_candidate = {{index, stage, candidate}};
            }
        }
        if (run.canceled) {
            result.canceled = true;
            break;
        }
    }
    return result;
}

} // namespace dwsm::optimizer
