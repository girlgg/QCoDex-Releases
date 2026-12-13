#include <qcodex/asset_readers/iw_fastfile/physics_event_layout.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <bit>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    bool read_physics_event_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        PhysicsEventLayouts &layouts,
        diagnostics::Failure &failure) {
        using Value = glz::generic_sorted_u64;
        constexpr auto code = "invalid_physics_event_layout";
        Value document;
        if (!read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        const auto member = [&](std::string_view name) -> const Value * {
            return document.is_object() && document.contains(name) ? &document.at(name) : nullptr;
        };
        const auto number = [&](std::string_view name, auto &out) {
            const auto *value = member(name);
            return value && serialization::read_integer_value(*value, out);
        };
        unsigned schema = 0;
        const auto *structures = member("struct");
        const auto *label = member("sound_elapsed_label");
        if (!structures || !label || !label->is_string() || label->get_string().empty() ||
            !number("schema_version", schema) || schema != 1 || !number("alignment", layouts.alignment) ||
            !std::has_single_bit(layouts.alignment) || !number("sound_target_kind", layouts.sound_target) ||
            !number("visual_target_kind", layouts.visual_target)) {
            failure = {code, std::format("{} has an invalid schema or event source declaration", filename)};
            return false;
        }
        layouts.sound_elapsed_label = label->get_string();
        constexpr std::string_view root_children[] = {"event_rules"};
        constexpr std::string_view row_children[] = {"records"};
        constexpr std::string_view target_child[] = {"target"};
        constexpr std::string_view string_child[] = {"value"};
        const RecordLayoutReader reader{*structures, filename, code};
        return reader.record("EventAsset", true, root_children, {{"registered_asset_key", 8}}, layouts.root, failure) &&
            reader.record("EventGraph", false, event_graph_children, {}, layouts.graph, failure) &&
            reader.record("PrimaryRules",
                false,
                row_children,
                {{"per_body_quota", 4}, {"elapsed_threshold_ms", 4}},
                layouts.primary,
                failure) &&
            reader.record("SecondaryRules", false, row_children, {}, layouts.secondary, failure) &&
            reader.array_count("PrimaryRules", "records", 4, layouts.primary, failure) &&
            reader.array_count("SecondaryRules", "records", 4, layouts.secondary, failure) &&
            reader.record("SoundPrimaryRow", false, target_child, {}, layouts.sound_primary, failure) &&
            reader.record("SoundSecondaryRow", false, {}, {}, layouts.sound_secondary, failure) &&
            reader.record("VisualPrimaryRow", false, target_child, {}, layouts.visual_primary, failure) &&
            reader.record("VisualSecondaryRow", false, string_child, {}, layouts.visual_secondary, failure);
    }
}
