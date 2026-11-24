#include "services/session/checkpointed_search.hpp"

#include "services/session/search_checkpoint.hpp"

#include <QFileInfo>

#include <optional>
#include <variant>

namespace dwsm::services {

optimizer::SearchResult run_checkpointed_search(
    const preset::TonePreset& initial,
    const preset::EngineCapabilities& capabilities,
    const std::vector<optimizer::SearchParameter>& parameters,
    const optimizer::SearchConfig& config,
    const optimizer::Evaluator& evaluate,
    const QString& path,
    std::stop_token stop) {
    if (path.isEmpty()) return optimizer::SearchFailure{"checkpoint path is empty"};
    std::optional<optimizer::SearchRun> previous;
    if (QFileInfo::exists(path)) {
        const auto loaded = load_search_checkpoint(path);
        if (const auto* error = std::get_if<CheckpointError>(&loaded))
            return optimizer::SearchFailure{"cannot resume checkpoint: " + error->message};
        previous = std::get<optimizer::SearchRun>(loaded);
    }
    std::optional<CheckpointError> write_error;
    auto result = optimizer::search_bounded(initial, capabilities, parameters,
        config, evaluate, [&](const optimizer::SearchRun& run) {
            write_error = save_search_checkpoint(run, path);
            return !write_error;
        }, stop, previous ? &*previous : nullptr);
    if (write_error)
        return optimizer::SearchFailure{"checkpoint write failed: " + write_error->message};
    return result;
}

} // namespace dwsm::services
