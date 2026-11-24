#include "services/preset_json/preset_json.hpp"
#include "services/preset_json/preset_diff.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <variant>

namespace {

bool expect(bool condition, const char* label) {
    if (!condition) std::cerr << "Failed: " << label << '\n';
    return condition;
}

} // namespace

int main() {
    using namespace dwsm;
    bool ok = true;
    preset::TonePreset tone{"id-1", "低声 / quiet", "local-fixture", "schema-test",
                            {{"AMP", "test-model", true,
                              {{"large_raw", std::numeric_limits<std::int64_t>::max()},
                               {"mix", 0.25}, {"enabled", false}}}},
                            {"测试", "clean"}, "original note"};
    const auto exported = services::export_preset_json(tone);
    const auto* json = std::get_if<std::string>(&exported);
    ok &= expect(json != nullptr, "valid preset exports");
    if (json) {
        const auto imported = services::import_preset_json(*json);
        const auto* restored = std::get_if<preset::TonePreset>(&imported);
        ok &= expect(restored && restored->name == tone.name &&
                         restored->tags == tone.tags &&
                         std::get<std::int64_t>(restored->modules[0].parameters.at("large_raw")) ==
                             std::numeric_limits<std::int64_t>::max() &&
                         std::get<bool>(restored->modules[0].parameters.at("enabled")) == false,
                     "UTF-8 and exact integer survive round trip");
        auto future = *json;
        const auto version = future.find("\"schema_version\": 1");
        if (version != std::string::npos) future.replace(version, 19, "\"schema_version\": 2");
        ok &= expect(std::holds_alternative<services::JsonError>(
                         services::import_preset_json(future)),
                     "future schema version rejected");
        auto mistyped = *json;
        const auto raw = mistyped.find("\"9223372036854775807\"");
        if (raw != std::string::npos) mistyped.replace(raw, 21, "9223372036854775807");
        ok &= expect(std::holds_alternative<services::JsonError>(
                         services::import_preset_json(mistyped)),
                     "integer raw value must remain a decimal string");
    }
    auto newer = tone;
    newer.name = "changed";
    newer.modules[0].enabled = false;
    newer.modules[0].parameters["large_raw"] = std::int64_t{42};
    const auto diff = services::diff_presets(tone, newer);
    const auto* changes = std::get_if<std::vector<services::PresetChange>>(&diff);
    auto has_change = [changes](const std::string& path, const std::string& before,
                                const std::string& after) {
        return changes && std::any_of(changes->begin(), changes->end(), [&](const auto& item) {
            return item.path == path && item.before == before && item.after == after;
        });
    };
    ok &= expect(changes && changes->size() == 3 &&
                     has_change("/modules/0/enabled", "true", "false") &&
                     has_change("/modules/0/parameters/large_raw/raw", "\"9223372036854775807\"", "\"42\"") &&
                     std::any_of(changes->begin(), changes->end(), [](const auto& item) {
                         return item.path == "/name" && item.after == "\"changed\"";
                     }),
                 "structured diff reports exact changed paths and raw values");
    tone.name.clear();
    ok &= expect(std::holds_alternative<services::JsonError>(
                     services::export_preset_json(tone)),
                 "invalid local preset cannot export");
    ok &= expect(std::holds_alternative<services::JsonError>(
                     services::import_preset_json("not json")),
                 "malformed JSON rejected");
    return ok ? 0 : 1;
}
