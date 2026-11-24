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
    bool operator==(const SearchParameter&) const = default;
};

struct SearchConfig {
    std::size_t max_evaluations{40};
    std::size_t random_evaluations{16};
    std::uint64_t seed{1};
    bool operator==(const SearchConfig&) const = default;
};

enum class CandidateOrigin { initial, random, local };

struct Candidate {
    preset::TonePreset preset;
    CandidateOrigin origin{};
    std::optional<double> loss; // absent when render/evaluation failed
};

struct SearchRun {
    preset::TonePreset initial;
    SearchConfig config;
    std::vector<SearchParameter> parameters;
    std::vector<Candidate> history;
    std::optional<std::size_t> best_index;
    bool canceled{};
};

struct SearchFailure { std::string message; };
using SearchResult = std::variant<SearchRun, SearchFailure>;
using Evaluator = std::function<std::optional<double>(const preset::TonePreset&)>;
using RunCheckpoint = std::function<bool(const SearchRun&)>;

// Engine-neutral fixed-chain baseline. The caller supplies a validated renderer/evaluator;
// this function never talks to MIDI or assumes a hardware mapping exists.
// A previous canceled run can be replayed deterministically with the same inputs.
// Previously evaluated candidates are reused without invoking evaluate/checkpoint.
// The run checkpoint receives the complete history after every new candidate;
// returning false stops search so a failed durable write is visible.
SearchResult search_bounded(const preset::TonePreset& initial,
                            const preset::EngineCapabilities& capabilities,
                            const std::vector<SearchParameter>& parameters,
                            const SearchConfig& config, const Evaluator& evaluate,
                            const RunCheckpoint& checkpoint = {},
                            std::stop_token stop = {},
                            const SearchRun* previous = nullptr);

} // namespace dwsm::optimizer
