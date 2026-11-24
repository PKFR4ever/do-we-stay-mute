#pragma once

#include "dwsm/optimizer/bounded_search.hpp"

#include <QString>

namespace dwsm::services {

// Starts a fixed-chain search, or resumes the exact existing checkpoint at
// path. Every new candidate is durably saved before the next evaluation.
// A corrupt or mismatched checkpoint is reported, never overwritten.
optimizer::SearchResult run_checkpointed_search(
    const preset::TonePreset& initial,
    const preset::EngineCapabilities& capabilities,
    const std::vector<optimizer::SearchParameter>& parameters,
    const optimizer::SearchConfig& config,
    const optimizer::Evaluator& evaluate,
    const QString& path,
    std::stop_token stop = {});

} // namespace dwsm::services
