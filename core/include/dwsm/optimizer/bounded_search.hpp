#pragma once

#include "dwsm/preset/tone_preset.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <variant>
#include <vector>

namespace dwsm::optimizer {

struct SearchParameter {
    std::string slot_id;
    std::string parameter_id;
    bool locked{};
};

struct SearchConfig {
    std::size_t max_evaluations{40};
    std::size_t random_evaluations{16};
    std::uint64_t seed{1};
};

enum class CandidateOrigin { initial, random, local };

struct Candidate {
    preset::TonePreset preset;
    CandidateOrigin origin{};
    std::optional<double> loss; // absent when render/evaluation failed
};

struct SearchRun {
    std::vector<Candidate> history;
    std::optional<std::size_t> best_index;
    bool canceled{};
};

struct SearchFailure { std::string message; };
using SearchResult = std::variant<SearchRun, SearchFailure>;
using Evaluator = std::function<std::optional<double>(const preset::TonePreset&)>;
using CandidateCheckpoint = std::function<void(const Candidate&)>;

// Engine-neutral fixed-chain baseline. The caller supplies a validated renderer/evaluator;
// this function never talks to MIDI or assumes a hardware mapping exists.
SearchResult search_bounded(const preset::TonePreset& initial,
                            const preset::EngineCapabilities& capabilities,
                            const std::vector<SearchParameter>& parameters,
                            const SearchConfig& config, const Evaluator& evaluate,
                            const CandidateCheckpoint& checkpoint = {},
                            std::stop_token stop = {});

} // namespace dwsm::optimizer
