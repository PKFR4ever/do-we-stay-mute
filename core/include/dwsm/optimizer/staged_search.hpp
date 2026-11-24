#pragma once

#include "dwsm/optimizer/bounded_search.hpp"

#include <functional>
#include <optional>
#include <stop_token>
#include <variant>
#include <vector>

namespace dwsm::optimizer {

struct SearchStage {
    std::vector<SearchParameter> parameters;
    SearchConfig config;
};

struct StagedRun {
    std::vector<SearchRun> stages;
    std::optional<std::pair<std::size_t, std::size_t>> best_candidate;
    bool canceled{};
};

using StagedResult = std::variant<StagedRun, SearchFailure>;
using StageCheckpoint = std::function<bool(std::size_t stage_index, const SearchRun&)>;

// Fixed-chain engine-neutral stages. Each stage starts from the preceding best
// candidate and changes only its selected, unlocked parameters.
StagedResult search_staged(const preset::TonePreset& initial,
                           const preset::EngineCapabilities& capabilities,
                           const std::vector<SearchStage>& stages,
                           const Evaluator& evaluate,
                           const StageCheckpoint& checkpoint = {},
                           std::stop_token stop = {});

} // namespace dwsm::optimizer
