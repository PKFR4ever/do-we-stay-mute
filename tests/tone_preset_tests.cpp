#include "dwsm/preset/tone_preset.hpp"

#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

bool expect(bool condition, const char* scenario) {
    if (!condition) std::cerr << "Failed: " << scenario << '\n';
    return condition;
}

bool has_issue(const std::vector<dwsm::preset::ValidationIssue>& issues,
               const std::string& fragment) {
    for (const auto& item : issues) {
        if (item.message.find(fragment) != std::string::npos) return true;
    }
    return false;
}

} // namespace

int main() {
    using namespace dwsm::preset;
    bool ok = true;
    TonePreset preset{"fixture-01", "Test tone", "fixture-engine", "test-fw",
                      {{"AMP", "fixture-model", true,
                        {{"gain", std::int64_t{50}}, {"mix", 0.5}, {"bright", true}}}},
                      {"clean"}, "Local test fixture"};
    EngineCapabilities capabilities{"fixture-engine", "test-fw",
        {{"AMP", {{"fixture-model", {{{"gain", IntegerRange{0, 100, 5, "raw"}},
                                      {"mix", FloatRange{0.0, 1.0, 0.1, ""}},
                                      {"bright", BooleanParameter{}}}}}}}},
        false, false};

    ok &= expect(validate_local(preset).empty(), "well-formed local preset");
    ok &= expect(validate_for_engine(preset, capabilities).empty(),
                 "typed values within fixture capabilities");
    ok &= expect(has_issue(validate_device_write(preset, capabilities,
                                                DeviceWriteTarget::edit_buffer),
                           "not verified"),
                 "unverified device write stays disabled");
    capabilities.edit_buffer_write_verified = true;
    ok &= expect(validate_device_write(preset, capabilities,
                                       DeviceWriteTarget::edit_buffer).empty(),
                 "verified fixture edit-buffer write may pass validation");
    ok &= expect(has_issue(validate_device_write(preset, capabilities,
                                                DeviceWriteTarget::stored_slot),
                           "not verified"),
                 "persistent slot write needs separate verification");

    auto changed = preset;
    changed.modules[0].parameters["gain"] = std::int64_t{53};
    ok &= expect(has_issue(validate_for_engine(changed, capabilities), "step"),
                 "integer raw step is enforced");
    changed = preset;
    changed.modules[0].parameters["mix"] = 0.55;
    ok &= expect(has_issue(validate_for_engine(changed, capabilities), "step"),
                 "floating-point step is enforced");
    changed = preset;
    changed.modules[0].model_id = "unknown";
    ok &= expect(has_issue(validate_for_engine(changed, capabilities), "model is not verified"),
                 "unknown model is rejected");
    changed = preset;
    changed.modules[0].parameters.erase("gain");
    ok &= expect(has_issue(validate_for_engine(changed, capabilities), "missing"),
                 "incomplete device snapshot is rejected");
    changed = preset;
    changed.firmware_version = "other-fw";
    ok &= expect(has_issue(validate_for_engine(changed, capabilities), "firmware"),
                 "firmware mismatch is rejected");
    changed = preset;
    changed.modules[0].parameters["mix"] = std::numeric_limits<double>::infinity();
    ok &= expect(has_issue(validate_local(changed), "finite"),
                 "non-finite values are rejected locally");
    changed = preset;
    changed.modules.push_back(changed.modules[0]);
    ok &= expect(has_issue(validate_local(changed), "duplicate slot"),
                 "duplicate chain slots are rejected");
    changed = preset;
    changed.tags = {"same", "same"};
    ok &= expect(has_issue(validate_local(changed), "duplicate tag"),
                 "duplicate tags are rejected before persistence");
    return ok ? 0 : 1;
}
