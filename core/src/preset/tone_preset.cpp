#include "dwsm/preset/tone_preset.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace dwsm::preset {
namespace {

void issue(std::vector<ValidationIssue>& issues, std::string path, std::string message) {
    issues.push_back({std::move(path), std::move(message)});
}

void validate_value(const ParameterValue& value, const ParameterConstraint& constraint,
                    const std::string& path, std::vector<ValidationIssue>& issues) {
    if (const auto* bounds = std::get_if<IntegerRange>(&constraint)) {
        const auto* raw = std::get_if<std::int64_t>(&value);
        if (!raw) {
            issue(issues, path, "expected integer raw value");
        } else if (bounds->step <= 0 || bounds->minimum > bounds->maximum) {
            issue(issues, path, "invalid integer capability bounds");
        } else if (*raw < bounds->minimum || *raw > bounds->maximum ||
                   (static_cast<std::uint64_t>(*raw) -
                    static_cast<std::uint64_t>(bounds->minimum)) %
                       static_cast<std::uint64_t>(bounds->step) != 0) {
            issue(issues, path, "integer value is outside legal range or step");
        }
    } else if (const auto* float_bounds = std::get_if<FloatRange>(&constraint)) {
        const auto* raw = std::get_if<double>(&value);
        if (!raw) {
            issue(issues, path, "expected floating-point value");
        } else if (!std::isfinite(float_bounds->minimum) || !std::isfinite(float_bounds->maximum) ||
                   !std::isfinite(float_bounds->step) || float_bounds->step <= 0.0 ||
                   float_bounds->minimum > float_bounds->maximum) {
            issue(issues, path, "invalid floating-point capability bounds");
        } else if (!std::isfinite(*raw) || *raw < float_bounds->minimum - 1e-9 ||
                   *raw > float_bounds->maximum + 1e-9) {
            issue(issues, path, "floating-point value is outside legal range");
        } else {
            const double steps = (*raw - float_bounds->minimum) / float_bounds->step;
            if (!std::isfinite(steps) ||
                std::abs(steps - std::round(steps)) > 1e-6) {
                issue(issues, path, "floating-point value is off legal step");
            }
        }
    } else if (!std::holds_alternative<bool>(value)) {
        issue(issues, path, "expected boolean value");
    }
}

} // namespace

std::vector<ValidationIssue> validate_local(const TonePreset& preset) {
    std::vector<ValidationIssue> issues;
    if (preset.id.empty()) issue(issues, "id", "preset ID is required");
    if (preset.name.empty()) issue(issues, "name", "preset name is required");
    if (preset.engine_id.empty()) issue(issues, "engine_id", "engine ID is required");
    if (preset.firmware_version.empty()) {
        issue(issues, "firmware_version", "firmware version is required");
    }
    std::set<std::string> seen_slots;
    std::set<std::string> seen_tags;
    for (const auto& tag : preset.tags) {
        if (tag.empty()) issue(issues, "tags", "tag cannot be empty");
        if (!seen_tags.insert(tag).second) issue(issues, "tags", "duplicate tag");
    }
    for (std::size_t index = 0; index < preset.modules.size(); ++index) {
        const auto& module = preset.modules[index];
        const auto path = "modules[" + std::to_string(index) + "]";
        if (module.slot_id.empty()) issue(issues, path + ".slot_id", "slot ID is required");
        if (module.model_id.empty()) issue(issues, path + ".model_id", "model ID is required");
        if (!module.slot_id.empty() && !seen_slots.insert(module.slot_id).second) {
            issue(issues, path + ".slot_id", "duplicate slot ID");
        }
        for (const auto& [id, value] : module.parameters) {
            if (id.empty()) issue(issues, path + ".parameters", "parameter ID is required");
            if (const auto* floating = std::get_if<double>(&value);
                floating && !std::isfinite(*floating)) {
                issue(issues, path + ".parameters." + id, "value must be finite");
            }
        }
    }
    return issues;
}

std::vector<ValidationIssue> validate_for_engine(const TonePreset& preset,
                                                 const EngineCapabilities& capabilities) {
    auto issues = validate_local(preset);
    if (preset.engine_id != capabilities.engine_id ||
        preset.firmware_version != capabilities.firmware_version) {
        issue(issues, "engine", "engine or firmware does not match verified capabilities");
    }
    if (capabilities.slots.empty()) {
        issue(issues, "engine", "no verified slot/model registry is available");
    }
    for (std::size_t index = 0; index < preset.modules.size(); ++index) {
        const auto& module = preset.modules[index];
        const auto path = "modules[" + std::to_string(index) + "]";
        const auto slot = capabilities.slots.find(module.slot_id);
        if (slot == capabilities.slots.end()) {
            issue(issues, path + ".slot_id", "slot is not verified for this engine");
            continue;
        }
        const auto model = slot->second.find(module.model_id);
        if (model == slot->second.end()) {
            issue(issues, path + ".model_id", "model is not verified for this slot");
            continue;
        }
        for (const auto& [id, value] : module.parameters) {
            const auto parameter = model->second.parameters.find(id);
            if (parameter == model->second.parameters.end()) {
                issue(issues, path + ".parameters." + id, "parameter is not verified");
                continue;
            }
            validate_value(value, parameter->second, path + ".parameters." + id, issues);
        }
        for (const auto& [required_id, constraint] : model->second.parameters) {
            (void)constraint;
            if (!module.parameters.contains(required_id)) {
                issue(issues, path + ".parameters." + required_id,
                      "verified parameter is missing from preset snapshot");
            }
        }
    }
    return issues;
}

std::vector<ValidationIssue> validate_device_write(const TonePreset& preset,
                                                   const EngineCapabilities& capabilities,
                                                   DeviceWriteTarget target) {
    auto issues = validate_for_engine(preset, capabilities);
    const bool verified = target == DeviceWriteTarget::edit_buffer
                              ? capabilities.edit_buffer_write_verified
                              : capabilities.stored_slot_write_verified;
    if (!verified) {
        issue(issues, "engine", "device write capability is not verified");
    }
    return issues;
}

} // namespace dwsm::preset
