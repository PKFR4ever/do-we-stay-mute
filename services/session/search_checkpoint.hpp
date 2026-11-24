#pragma once

#include "dwsm/optimizer/bounded_search.hpp"

#include <QString>

#include <optional>
#include <string>
#include <variant>

namespace dwsm::services {

struct CheckpointError { std::string message; };
using CheckpointLoad = std::variant<optimizer::SearchRun, CheckpointError>;

// Saves a local, engine-neutral search run by atomically replacing the file.
std::optional<CheckpointError> save_search_checkpoint(const optimizer::SearchRun& run,
                                                       const QString& path);
CheckpointLoad load_search_checkpoint(const QString& path);

} // namespace dwsm::services
