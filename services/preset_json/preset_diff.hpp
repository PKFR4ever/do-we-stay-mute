#pragma once

#include "services/preset_json/preset_json.hpp"

#include <string>
#include <variant>
#include <vector>

namespace dwsm::services {

struct PresetChange {
    std::string path;   // JSON Pointer path
    std::string before; // Compact JSON value, or <missing>
    std::string after;
};

using PresetDiffResult = std::variant<std::vector<PresetChange>, JsonError>;

PresetDiffResult diff_presets(const preset::TonePreset& before,
                              const preset::TonePreset& after);

} // namespace dwsm::services
