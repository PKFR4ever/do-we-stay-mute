#include "dwsm/optimizer/staged_search.hpp"

#include <utility>

namespace dwsm::optimizer {

StagedResult search_staged(const preset::TonePreset& initial,
                           const preset::EngineCapabilities& capabilities,
                           const std::vector<SearchStage>& stages,
                           const Evaluator& evaluate,
                           const StageCheckpoint& checkpoint,
                           std::stop_token stop) {
    if (stages.empty() || stages.size() > 4)
        return SearchFailure{"select 1..4 optimization stages"};
    std::size_t total_budget = 0;
    for (const auto& stage : stages) {
        if (stage.config.max_evaluations == 0 || stage.config.max_evaluations > 1000 ||
            total_budget > 1000 - stage.config.max_evaluations)
            return SearchFailure{"staged search budget exceeds 1000 evaluations"};
        total_budget += stage.config.max_evaluations;
    }
    StagedRun result;
    auto starting = initial;
    std::optional<double> best_loss;
    for (std::size_t index = 0; index < stages.size(); ++index) {
        if (stop.stop_requested()) {
            result.canceled = true;
            break;
        }
        const auto& stage = stages[index];
        const auto searched = search_bounded(starting, capabilities, stage.parameters,
            stage.config, evaluate,
            checkpoint ? RunCheckpoint{[&](const SearchRun& run) {
                return checkpoint(index, run);
            }} : RunCheckpoint{}, stop);
        if (const auto* error = std::get_if<SearchFailure>(&searched))
            return SearchFailure{"stage " + std::to_string(index + 1) + ": " + error->message};
        result.stages.push_back(std::get<SearchRun>(searched));
        const auto& run = result.stages.back();
        if (run.best_index) {
            const auto& candidate = run.history[*run.best_index];
            starting = candidate.preset;
            if (!best_loss || *candidate.loss < *best_loss) {
                best_loss = *candidate.loss;
                result.best_candidate = {{index, *run.best_index}};
            }
        } else if (!run.canceled) {
            return SearchFailure{"stage " + std::to_string(index + 1) +
                                 " produced no valid score"};
        }
        if (run.canceled) {
            result.canceled = true;
            break;
        }
    }
    return result;
}

} // namespace dwsm::optimizer
