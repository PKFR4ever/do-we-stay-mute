#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace dwsm::preset {

using ParameterValue = std::variant<std::int64_t, double, bool>;

struct EffectModuleState {
    std::string slot_id;
    std::string model_id;
    bool enabled{true};
    std::map<std::string, ParameterValue> parameters;
    bool operator==(const EffectModuleState&) const = default;
};

struct TonePreset {
    std::string id;
    std::string name;
    std::string engine_id;
    std::string firmware_version;
    std::vector<EffectModuleState> modules;
    std::vector<std::string> tags;
    std::string notes;
    bool operator==(const TonePreset&) const = default;
};

// Location is deliberately separate from the preset contents. A local revision,
// a live edit buffer, and a read-back device slot are not interchangeable.
struct LocalState { std::uint64_t revision{}; };
struct EditBufferState { bool unsaved{}; };
struct DeviceStoredState {
    std::string slot_id;
    bool read_back_verified{};
};
using PresetLocation = std::variant<LocalState, EditBufferState, DeviceStoredState>;

struct IntegerRange {
    std::int64_t minimum{};
    std::int64_t maximum{};
    std::int64_t step{1};
    std::string unit;
};
struct FloatRange {
    double minimum{};
    double maximum{};
    double step{};
    std::string unit;
};
struct BooleanParameter {};
using ParameterConstraint = std::variant<IntegerRange, FloatRange, BooleanParameter>;

struct ModelCapabilities {
    std::map<std::string, ParameterConstraint> parameters;
};
struct EngineCapabilities {
    std::string engine_id;
    std::string firmware_version;
    // slot ID -> model ID -> validated parameter definitions
    std::map<std::string, std::map<std::string, ModelCapabilities>> slots;
    bool edit_buffer_write_verified{};
    bool stored_slot_write_verified{};
};

struct ValidationIssue {
    std::string path;
    std::string message;
};

std::vector<ValidationIssue> validate_local(const TonePreset& preset);
std::vector<ValidationIssue> validate_for_engine(const TonePreset& preset,
                                                 const EngineCapabilities& capabilities);
enum class DeviceWriteTarget { edit_buffer, stored_slot };
std::vector<ValidationIssue> validate_device_write(const TonePreset& preset,
                                                   const EngineCapabilities& capabilities,
                                                   DeviceWriteTarget target);

} // namespace dwsm::preset
