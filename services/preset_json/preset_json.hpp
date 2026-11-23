#pragma once

#include "dwsm/preset/tone_preset.hpp"

#include <string>
#include <string_view>
#include <variant>

namespace dwsm::services {

struct JsonError { std::string message; };
using PresetImport = std::variant<preset::TonePreset, JsonError>;
using PresetExport = std::variant<std::string, JsonError>;

// UTF-8, schema version 1. Integer raw values are decimal strings for exactness.
PresetImport import_preset_json(std::string_view bytes);
PresetExport export_preset_json(const preset::TonePreset& tone);

} // namespace dwsm::services
