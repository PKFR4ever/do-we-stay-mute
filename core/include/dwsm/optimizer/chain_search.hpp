#pragma once

#include "dwsm/optimizer/staged_search.hpp"

#include <functional>
#include <optional>
#include <stop_token>
#include <tuple>
#include <variant>
#include <vector>

namespace dwsm::optimizer {

struct SearchChain {
    preset::TonePreset initial;
    std::vector<SearchStage> stages;
};

struct ChainSearchRun {
    std::vector<StagedRun> chains;
    std::optional<std::tuple<std::size_t, std::size_t, std::size_t>> best_candidate;
    bool canceled{};
};

using ChainSearchResult = std::variant<ChainSearchRun, SearchFailure>;
using ChainCheckpoint =
    std::function<bool(std::size_t chain_index, std::size_t stage_index,
                       const SearchRun&)>;

// Evaluates 1..8 capability-validated chain plans with a shared evaluator.
// This remains engine-neutral and makes no device writes.
ChainSearchResult search_chains(const std::vector<SearchChain>& chains,
                                const preset::EngineCapabilities& capabilities,
                                const Evaluator& evaluate,
                                const ChainCheckpoint& checkpoint = {},
                                std::stop_token stop = {});

} // namespace dwsm::optimizer
