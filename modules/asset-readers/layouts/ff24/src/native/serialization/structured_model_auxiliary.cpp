#include "structured_model_auxiliary.hpp"
#include <algorithm>
#include <array>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        constexpr std::string_view parameter_records[] = {"ProceduralPositionMix",
            "ProceduralRotationMix",
            "ProceduralAim",
            "ProceduralDistancePosition",
            "ProceduralDistanceRotation",
            "ProceduralResponse"};
    }

    ProceduralParameter procedural_parameter(const StructuredRecord *record) {
        const auto kind = record ? std::ranges::find(parameter_records, record->name) : std::end(parameter_records);
        return static_cast<ProceduralParameter>(kind - std::begin(parameter_records));
    }

    namespace {
        bool width(const StructuredRecord &record, std::string_view name, std::size_t bytes) {
            const auto field = record.layout.fields.find(name);
            return field != record.layout.fields.end() && !field->second.padding && field->second.width == bytes;
        }

        bool valid_parameters(const StructuredRecord &record, ProceduralParameter kind) {
            const auto fields = [&](std::initializer_list<std::pair<std::string_view, std::size_t>> expected) {
                return std::ranges::all_of(expected, [&](const auto &field) {
                    return width(record, field.first, field.second);
                });
            };
            const auto distance = [&]() {
                return fields({{"point_a", 12}, {"point_b", 12}, {"scale", 4}, {"bias", 4}, {"smoothing", 1}});
            };
            switch (kind) {
            case ProceduralParameter::position_mix:
                return fields(
                    {{"weight", 4}, {"reference_addend", 12}, {"point_a", 12}, {"point_b", 12}, {"preserve", 12}});
            case ProceduralParameter::rotation_mix:
                return fields({{"post_rotation", 16}, {"preserve", 12}, {"weight", 4}});
            case ProceduralParameter::aim:
                return fields({{"point", 12},
                    {"alignment_axis", 12},
                    {"reference_axis", 12},
                    {"preserve", 12},
                    {"auxiliary_direction", 12},
                    {"direction_mode", 4}});
            case ProceduralParameter::distance_position:
                return fields({{"offset_a", 12}, {"offset_b", 12}}) && distance();
            case ProceduralParameter::distance_rotation:
                return fields({{"rotation_a", 16}, {"rotation_b", 16}}) && distance();
            case ProceduralParameter::response:
                return std::ranges::all_of(procedural_response_slots, [&](auto name) {
                    const auto *field = record.child(name);
                    return field && field->action == StructuredAction::array && field->eager_count &&
                        field->count_width == 8 && !field->element;
                });
            case ProceduralParameter::opaque:
                return true;
            }
            return false;
        }

        bool valid_procedural(const StructuredRecord &root) {
            for (const auto name : procedural_bone_arrays) {
                const auto *field = root.child(name);
                const auto expected = name == "rules" ? StructuredAction::array : StructuredAction::payload;
                if (!field || field->action != expected || field->signed_count) {
                    return false;
                }
            }
            const auto *rules = root.child("rules")->element;
            const auto *identifiers = root.child("identifiers")->element;
            if (!identifiers || !width(*identifiers, "value", 4) || !rules || !width(*rules, "target", 2) ||
                !width(*rules, "source_flag5", 1) || !width(*rules, "input_identifiers", 24)) {
                return false;
            }
            const auto *parameters = rules->child("parameters");
            if (!parameters || parameters->action != StructuredAction::variant || parameters->selector_width != 1) {
                return false;
            }
            std::array<bool, std::size(parameter_records)> known{};
            for (const auto &[tag, branch] : parameters->alternatives) {
                const auto kind = procedural_parameter(branch);
                if (kind != ProceduralParameter::opaque) {
                    if (!valid_parameters(*branch, kind)) {
                        return false;
                    }
                    known[static_cast<std::size_t>(kind)] = true;
                }
            }
            return std::ranges::all_of(known, [](bool present) {
                return present;
            });
        }

        bool valid_cloth(const StructuredRecord &root) {
            for (const auto name : cloth_arrays) {
                const auto *field = root.child(name);
                const auto action = name == "tag0" ? StructuredAction::payload : StructuredAction::array;
                if (!field || field->action != action || field->signed_count) {
                    return false;
                }
            }
            const auto *name = root.child("root_text");
            const auto *text_rows = root.child("text_rows")->element;
            const auto *binding_sets = root.child("binding_sets")->element;
            const auto *text = text_rows ? text_rows->child("text") : nullptr;
            const auto *bindings = binding_sets ? binding_sets->child("bindings") : nullptr;
            const auto *values = bindings && bindings->element ? bindings->element->child("values") : nullptr;
            return name && name->action == StructuredAction::cstring && text &&
                text->action == StructuredAction::cstring && bindings && bindings->action == StructuredAction::array &&
                !bindings->signed_count && values && values->action == StructuredAction::array && !values->signed_count;
        }
    }

    bool validate_model_auxiliary_layouts(const StructuredRecord *procedural,
        const StructuredRecord *bones,
        const StructuredRecord *curve,
        const StructuredRecord *cloth,
        diagnostics::Failure &failure) {
        const auto invalid = [&]() {
            failure = {"invalid_ff24_structured_layout", "FF24 model auxiliary or curve fields are incomplete"};
            return false;
        };
        if (!procedural || !bones || !curve || !cloth || !valid_procedural(*procedural) || !valid_cloth(*cloth)) {
            return invalid();
        }
        for (const auto name : dynamic_bone_arrays) {
            const auto *field = bones->child(name);
            const auto action = name == "rows" ? StructuredAction::array : StructuredAction::payload;
            if (!field || field->action != action || field->signed_count) {
                return invalid();
            }
        }
        const auto *rows = bones->child("rows")->element;
        if (!rows || !width(*rows, "bone_identifier", 4)) {
            return invalid();
        }
        for (const auto name : dynamic_bone_curve_slots) {
            const auto *field = rows->child(name);
            if (!field || field->action != StructuredAction::asset || field->kind != 106) {
                return invalid();
            }
        }
        for (const auto &[name, field] : rows->layout.fields) {
            if (name.starts_with("source_byte_") && (field.width != 1 || field.padding)) {
                return invalid();
            }
        }
        const auto *points = curve->child("points");
        if (!points || points->action != StructuredAction::payload || points->count_width != 4 ||
            !points->signed_count || !points->element || !width(*curve, "interpolation", 1)) {
            return invalid();
        }
        for (const auto name : {"x", "y", "factor"}) {
            if (!width(*points->element, name, 4)) {
                return invalid();
            }
        }
        return true;
    }
}
