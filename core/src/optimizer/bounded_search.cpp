#include "dwsm/optimizer/bounded_search.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <random>
#include <set>
#include <utility>

namespace dwsm::optimizer {
namespace {

struct Dimension {
    std::size_t module_index{};
    std::string parameter_id;
    std::uint64_t last_step{};
    bool integer{};
    std::int64_t integer_minimum{};
    std::uint64_t integer_step{};
    double minimum{};
    double step{};
};

std::optional<Dimension> dimension_for(const preset::TonePreset& tone,
                                       const preset::EngineCapabilities& capabilities,
                                       const SearchParameter& selected) {
    for (std::size_t i = 0; i < tone.modules.size(); ++i) {
        const auto& module = tone.modules[i];
        if (module.slot_id != selected.slot_id) continue;
        const auto slot = capabilities.slots.find(module.slot_id);
        if (slot == capabilities.slots.end()) return std::nullopt;
        const auto model = slot->second.find(module.model_id);
        if (model == slot->second.end()) return std::nullopt;
        const auto constraint = model->second.parameters.find(selected.parameter_id);
        if (constraint == model->second.parameters.end()) return std::nullopt;
        if (const auto* bounds = std::get_if<preset::IntegerRange>(&constraint->second)) {
            if (bounds->step <= 0 || bounds->minimum > bounds->maximum) return std::nullopt;
            const auto span = static_cast<std::uint64_t>(bounds->maximum) -
                              static_cast<std::uint64_t>(bounds->minimum);
            const auto count = span / static_cast<std::uint64_t>(bounds->step);
            if (count > 1'000'000) return std::nullopt;
            return Dimension{i, selected.parameter_id, count, true, bounds->minimum,
                             static_cast<std::uint64_t>(bounds->step), 0.0, 0.0};
        }
        if (const auto* bounds = std::get_if<preset::FloatRange>(&constraint->second)) {
            if (!std::isfinite(bounds->minimum) || !std::isfinite(bounds->maximum) ||
                !std::isfinite(bounds->step) || bounds->step <= 0 ||
                bounds->minimum > bounds->maximum) return std::nullopt;
            const double count = std::floor((bounds->maximum - bounds->minimum) / bounds->step + 1e-8);
            if (!std::isfinite(count) || count > 1'000'000) return std::nullopt;
            return Dimension{i, selected.parameter_id, static_cast<std::uint64_t>(count),
                             false, 0, 0, bounds->minimum, bounds->step};
        }
    }
    return std::nullopt;
}

std::uint64_t current_step(const preset::TonePreset& tone, const Dimension& dimension) {
    const auto& value = tone.modules[dimension.module_index].parameters.at(dimension.parameter_id);
    if (dimension.integer)
        return (static_cast<std::uint64_t>(std::get<std::int64_t>(value)) -
                static_cast<std::uint64_t>(dimension.integer_minimum)) / dimension.integer_step;
    return static_cast<std::uint64_t>(std::llround((std::get<double>(value) -
                                                    dimension.minimum) / dimension.step));
}

void set_step(preset::TonePreset& tone, const Dimension& dimension, std::uint64_t index) {
    auto& value = tone.modules[dimension.module_index].parameters.at(dimension.parameter_id);
    if (dimension.integer) {
        const auto raw = static_cast<std::uint64_t>(dimension.integer_minimum) +
                         index * dimension.integer_step;
        value = std::bit_cast<std::int64_t>(raw);
    } else {
        value = dimension.minimum + static_cast<double>(index) * dimension.step;
    }
}

std::string signature(const preset::TonePreset& tone, const std::vector<Dimension>& dimensions) {
    std::string key;
    for (const auto& dimension : dimensions) {
        key += std::to_string(current_step(tone, dimension));
        key.push_back('/');
    }
    return key;
}

} // namespace

SearchResult search_bounded(const preset::TonePreset& initial,
                            const preset::EngineCapabilities& capabilities,
                            const std::vector<SearchParameter>& parameters,
                            const SearchConfig& config, const Evaluator& evaluate,
                            const RunCheckpoint& checkpoint, std::stop_token stop,
                            const SearchRun* previous) {
    if (!evaluate) return SearchFailure{"an evaluator is required"};
    if (config.max_evaluations == 0 || config.max_evaluations > 1000 ||
        config.random_evaluations >= config.max_evaluations)
        return SearchFailure{"search budget must be 1..1000 and random evaluations below the total"};
    if (parameters.empty() || parameters.size() > 8)
        return SearchFailure{"select 1..8 numeric parameters"};
    const auto issues = preset::validate_for_engine(initial, capabilities);
    if (!issues.empty()) return SearchFailure{"initial preset or capability registry is not valid: " +
                                               issues.front().message};
    std::set<std::pair<std::string, std::string>> unique;
    std::vector<Dimension> dimensions;
    for (const auto& selected : parameters) {
        if (!unique.insert({selected.slot_id, selected.parameter_id}).second)
            return SearchFailure{"duplicate search parameter"};
        const auto dimension = dimension_for(initial, capabilities, selected);
        if (!dimension) return SearchFailure{"search parameter has no usable verified numeric range"};
        if (!selected.locked && dimension->last_step > 0) dimensions.push_back(*dimension);
    }
    if (dimensions.empty()) return SearchFailure{"all selected parameters are locked or fixed"};
    if (previous && (previous->initial != initial || previous->config != config ||
                     previous->parameters != parameters ||
                     previous->history.size() > config.max_evaluations ||
                     (previous->best_index &&
                      *previous->best_index >= previous->history.size())))
        return SearchFailure{"resume checkpoint does not match this search"};
    if (previous) {
        std::optional<std::size_t> expected_best;
        for (std::size_t i = 0; i < previous->history.size(); ++i) {
            const auto loss = previous->history[i].loss;
            if (loss && !std::isfinite(*loss))
                return SearchFailure{"resume checkpoint contains a nonfinite score"};
            if (loss && (!expected_best ||
                         *loss < *previous->history[*expected_best].loss)) expected_best = i;
        }
        if (expected_best != previous->best_index)
            return SearchFailure{"resume checkpoint has an invalid best candidate"};
    }

    SearchRun run;
    run.initial = initial;
    run.config = config;
    run.parameters = parameters;
    std::set<std::string> seen;
    std::mt19937_64 rng(config.seed);
    bool invalid_checkpoint = false;
    bool checkpoint_failed = false;
    auto submit = [&](preset::TonePreset tone, CandidateOrigin origin) {
        if (stop.stop_requested() || checkpoint_failed ||
            run.history.size() >= config.max_evaluations) return false;
        if (!preset::validate_for_engine(tone, capabilities).empty()) return false;
        if (!seen.insert(signature(tone, dimensions)).second) return false;
        std::optional<double> loss;
        const bool replay = previous && run.history.size() < previous->history.size();
        if (replay) {
            const auto& saved = previous->history[run.history.size()];
            if (saved.preset != tone || saved.origin != origin ||
                (saved.loss && !std::isfinite(*saved.loss))) {
                invalid_checkpoint = true;
                return false;
            }
            loss = saved.loss;
        } else {
            try { loss = evaluate(tone); } catch (...) { loss = std::nullopt; }
        }
        if (loss && !std::isfinite(*loss)) loss.reset();
        const auto index = run.history.size();
        run.history.push_back({std::move(tone), origin, loss});
        if (loss && (!run.best_index || *loss < *run.history[*run.best_index].loss))
            run.best_index = index;
        if (!replay && checkpoint) {
            try { checkpoint_failed = !checkpoint(run); }
            catch (...) { checkpoint_failed = true; }
        }
        return true;
    };

    submit(initial, CandidateOrigin::initial);
    for (std::size_t attempt = 0; attempt < config.random_evaluations * 20 &&
                                  run.history.size() < config.random_evaluations + 1 &&
                                  run.history.size() < config.max_evaluations &&
                                  !stop.stop_requested() && !invalid_checkpoint &&
                                  !checkpoint_failed; ++attempt) {
        auto tone = initial;
        for (const auto& dimension : dimensions) {
            const auto index = std::uniform_int_distribution<std::uint64_t>(0, dimension.last_step)(rng);
            set_step(tone, dimension, index);
        }
        submit(std::move(tone), CandidateOrigin::random);
    }
    // Coordinate descent from the current best; one legal step in each direction.
    // A full pass with no improvement terminates the local stage.
    while (run.best_index && run.history.size() < config.max_evaluations &&
           !stop.stop_requested() && !invalid_checkpoint && !checkpoint_failed) {
        const auto before = *run.best_index;
        bool proposed = false;
        for (const auto& dimension : dimensions) {
            if (stop.stop_requested() || invalid_checkpoint || checkpoint_failed ||
                run.history.size() >= config.max_evaluations) break;
            for (const int direction : {-1, 1}) {
                if (stop.stop_requested() || invalid_checkpoint || checkpoint_failed ||
                    run.history.size() >= config.max_evaluations) break;
                auto tone = run.history[*run.best_index].preset;
                const auto at = current_step(tone, dimension);
                if ((direction < 0 && at == 0) ||
                    (direction > 0 && at == dimension.last_step)) continue;
                set_step(tone, dimension, direction < 0 ? at - 1 : at + 1);
                proposed |= submit(std::move(tone), CandidateOrigin::local);
            }
        }
        if (!proposed || *run.best_index == before) break;
    }
    if (invalid_checkpoint || (previous && run.history.size() < previous->history.size()))
        return SearchFailure{"resume checkpoint has a different candidate sequence"};
    if (checkpoint_failed) return SearchFailure{"candidate checkpoint failed"};
    run.canceled = stop.stop_requested();
    return run;
}

} // namespace dwsm::optimizer
