#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_passes.hpp"
#include "material_parameters.hpp"
#include <algorithm>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure config(localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", "native_pass: " + detail};
        }
        MaterialInputError unresolved(std::string operation, localization::Text detail) {
            return MaterialInputError(MaterialFailure::unresolved_source, std::move(operation), std::move(detail));
        }
        MaterialInputError unsupported(localization::Text detail) {
            return MaterialInputError(MaterialFailure::unsupported_output_scope, "native_input", std::move(detail));
        }
        MaterialInputError mismatch(std::string operation, localization::Text detail) {
            return MaterialInputError(MaterialFailure::interface_mismatch, std::move(operation), std::move(detail));
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }

        /** @brief 以实际原 VS 字节身份核验已知完整顶点来源序列。 */
        bool vertex_sources_match(const materials::Declaration &contract,
            const material_evidence::Technique &pass,
            const char *default_key,
            bool &matches,
            MaterialError &failure) {
            const auto &profiles = table_object(contract, "vertex_source_requirements");
            if (!profiles.is_object()) {
                failure = config("Vertex source requirements must be keyed by original vertex shader identity");
                return false;
            }
            if (!profiles.empty()) {
                std::optional<std::string> shader;
                if (!material_shader_identity(&pass, "vs", shader, failure)) {
                    return false;
                }
                if (shader && profiles.contains(*shader)) {
                    std::vector<std::vector<std::uint8_t>> alternatives;
                    if (diagnostics::Failure declaration_failure;
                        !materials::declarations::scalar(profiles.at(*shader), alternatives, declaration_failure)) {
                        failure = declaration_failure;
                        return false;
                    }
                    matches = false;
                    for (const auto &sources : alternatives) {
                        if (!material_vertex_bindings(pass, sources, matches, failure)) {
                            return false;
                        }
                        if (matches) {
                            break;
                        }
                    }
                    return true;
                }
            }
            std::vector<std::uint8_t> sources;
            if (diagnostics::Failure declaration_failure; !materials::declarations::scalar(
                    materials::Declaration(table_rows(contract, default_key)), sources, declaration_failure)) {
                failure = declaration_failure;
                return false;
            }
            if (sources.empty()) {
                matches = true;
                return true;
            }
            return material_vertex_bindings(pass, sources, matches, failure);
        }

        bool has(const materials::Declaration &j,
            const char *key,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool condition_read_2 = static_cast<bool>(j.contains(key));
            if (condition_read_2) {
                const materials::Declaration *read_1;
                if (diagnostics::Failure read_1_failure;
                    !materials::declarations::field(j, key, read_1, read_1_failure)) {
                    operation_failure = read_1_failure;
                    return false;
                }
                condition_read_2 = static_cast<bool>(!(*read_1).is_null());
            }
            operation_output = std::move(condition_read_2);
            return true;
        }
        bool hash(const materials::Declaration &value, bool &operation_output, MaterialError &operation_failure) {
            if (!value.is_string()) {
                operation_output = bool(false);
                return true;
            }
            std::string read_1;
            if (diagnostics::Failure read_1_failure; !materials::declarations::scalar(value, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            const auto &text = std::move(read_1);
            operation_output = text.size() == 64 && std::ranges::all_of(text, [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
            return true;
        }
        bool unavailable(const materials::Declaration &contract,
            const char *key,
            bool &operation_output,
            MaterialError &operation_failure) {
            bool read_1;
            if (!has(contract, key, read_1, operation_failure)) {
                return false;
            }
            bool condition_read_3 = static_cast<bool>(read_1);
            if (condition_read_3) {
                const materials::Declaration *read_2;
                if (diagnostics::Failure read_2_failure;
                    !materials::declarations::field(contract, key, read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                condition_read_3 =
                    static_cast<bool>(serialization::equal_values((*read_2), materials::Declaration(false)));
            }
            operation_output = std::move(condition_read_3);
            return true;
        }
        bool state(const materials::Declaration &declaration,
            const material_evidence::Technique &technique,
            MaterialError &failure) {
            NativePassState actual;
            if (!material_pass_state(technique, actual, failure)) {
                return false;
            }
            for (const auto *key : {"blend", "two_sided", "depth_test", "depth_write"}) {
                bool present;
                if (!has(declaration, key, present, failure)) {
                    return false;
                }
                if (!present) {
                    continue;
                }
                const materials::Declaration *expected;
                if (diagnostics::Failure field_failure;
                    !materials::declarations::field(declaration, key, expected, field_failure)) {
                    failure = field_failure;
                    return false;
                }
                bool differs;
                if (std::string_view(key) == "blend") {
                    differs = !expected->is_string() || !actual.blend || expected->get_string() != *actual.blend;
                } else {
                    const std::optional<bool> value = std::string_view(key) == "two_sided"
                        ? actual.two_sided
                        : std::optional{std::string_view(key) == "depth_test" ? actual.depth_test : actual.depth_write};
                    differs = !expected->is_boolean() || !value || expected->get_boolean() != *value;
                }
                if (differs) {
                    failure = unsupported(localization::message(
                        "message.material-passes.native_raster_depth_or_blend_cannot_satisfy_implemented_pass"));
                    return false;
                }
            }
            bool shared;
            if (diagnostics::Failure field_failure;
                !materials::declarations::optional(declaration, "shared_blend", false, shared, field_failure)) {
                failure = field_failure;
                return false;
            }
            if (shared &&
                (actual.rt0.independent || actual.rt0.color != actual.rt0.alpha || actual.rt0.write_mask != 15)) {
                failure = unsupported(localization::message(
                    "message.material-passes.native_targets_cannot_satisfy_shared_colour_alpha_accumulation"));
                return false;
            }
            return true;
        }
        bool main_pass(const material_evidence::MaterialSnapshot &raw,
            std::optional<std::uint32_t> selected,
            const material_evidence::Technique *&operation_output,
            MaterialError &operation_failure) {
            const material_evidence::Technique *read_1;
            if (!material_technique(raw, selected, read_1, operation_failure)) {
                return false;
            }

            const auto *result = std::move(read_1);
            if (!result) {
                operation_failure = unresolved("native_input",
                    qcodex::localization::message("message.material-passes.native_colour_technique_absent"));
                return false;
            }
            operation_output = result;
            return true;
        }
    } // namespace
    bool validate_material_pass_plan(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {
        std::set<std::uint32_t> passes;
        std::set<std::string> shaders;
        for (const auto &pass : table_rows(contract, "passes")) {
            const materials::Declaration *technique_field;
            if (diagnostics::Failure technique_field_failure;
                !materials::declarations::field(pass, "technique", technique_field, technique_field_failure)) {
                operation_failure = technique_field_failure;
                return false;
            }
            std::uint32_t read_2;
            if (diagnostics::Failure read_2_failure;
                !materials::declarations::scalar((*technique_field), read_2, read_2_failure)) {
                operation_failure = read_2_failure;
                return false;
            }
            bool condition_read_3 = static_cast<bool>(!passes.insert(read_2).second);
            if (!condition_read_3) {
                condition_read_3 = static_cast<bool>(
                    (table_object(pass, "shaders").empty() && table_rows(pass, "alternatives").empty()));
            }
            if (condition_read_3) {
                operation_failure = config(
                    qcodex::localization::message("message.material-passes.invalid_native_companion_pass_declaration"));
                return false;
            }

            const auto pair = [](const materials::Declaration &stages, MaterialError &operation_failure) -> bool {
                for (const auto &[stage, shader] : stages.get_object()) {
                    bool condition_read_2 = static_cast<bool>((stage != "ps" && stage != "vs"));
                    if (!condition_read_2) {
                        bool read_1;
                        if (!hash(shader, read_1, operation_failure)) {
                            return false;
                        }
                        condition_read_2 = static_cast<bool>(!read_1);
                    }
                    if (condition_read_2) {
                        operation_failure = config(qcodex::localization::message(
                            "message.material-passes.invalid_companion_shader_declaration"));
                        return false;
                    }
                }
                return true;
            };
            if (!pair(table_object(pass, "shaders"), operation_failure)) {
                return false;
            }

            for (const auto &alternative : table_rows(pass, "alternatives")) {
                if (alternative.empty()) {
                    operation_failure =
                        config(qcodex::localization::message("message.material-passes.empty_companion_alternative"));
                    return false;
                }
                if (!pair(alternative, operation_failure)) {
                    return false;
                }
            }
        }
        for (const auto &coverage : table_rows(contract, "coverage")) {
            const materials::Declaration *shader_field;
            diagnostics::Failure shader_field_failure;
            if (!materials::declarations::field(coverage, "shader", shader_field, shader_field_failure)) {
                operation_failure = shader_field_failure;
                return false;
            }
            bool read_5;
            if (!hash((*shader_field), read_5, operation_failure)) {
                return false;
            }
            bool condition_read_16 = static_cast<bool>(!read_5);
            if (!condition_read_16) {
                bool read_6;
                if (!has(coverage, "vertex", read_6, operation_failure)) {
                    return false;
                }
                bool condition_read_9 = static_cast<bool>(read_6);
                if (condition_read_9) {
                    const materials::Declaration *vertex_field;
                    if (diagnostics::Failure vertex_field_failure;
                        !materials::declarations::field(coverage, "vertex", vertex_field, vertex_field_failure)) {
                        operation_failure = vertex_field_failure;
                        return false;
                    }
                    bool read_8;
                    if (!hash((*vertex_field), read_8, operation_failure)) {
                        return false;
                    }
                    condition_read_9 = static_cast<bool>(!read_8);
                }
                bool condition_read_15 = static_cast<bool>(condition_read_9);
                if (!condition_read_15) {
                    const materials::Declaration *kind_field;
                    if (diagnostics::Failure kind_field_failure;
                        !materials::declarations::field(coverage, "kind", kind_field, kind_field_failure)) {
                        operation_failure = kind_field_failure;
                        return false;
                    }
                    std::uint32_t read_11;
                    if (diagnostics::Failure read_11_failure;
                        !materials::declarations::scalar((*kind_field), read_11, read_11_failure)) {
                        operation_failure = read_11_failure;
                        return false;
                    }
                    bool condition_read_14 = static_cast<bool>(!read_11);
                    if (!condition_read_14) {
                        const materials::Declaration *shader_field;
                        if (diagnostics::Failure shader_field_failure;
                            !materials::declarations::field(coverage, "shader", shader_field, shader_field_failure)) {
                            operation_failure = shader_field_failure;
                            return false;
                        }
                        std::string read_13;
                        if (diagnostics::Failure read_13_failure;
                            !materials::declarations::scalar((*shader_field), read_13, read_13_failure)) {
                            operation_failure = read_13_failure;
                            return false;
                        }
                        condition_read_14 = static_cast<bool>(!shaders.insert(std::move(read_13)).second);
                    }
                    condition_read_15 = static_cast<bool>(condition_read_14);
                }
                condition_read_16 = static_cast<bool>(condition_read_15);
            }
            if (condition_read_16) {
                operation_failure = config(
                    qcodex::localization::message("message.material-passes.invalid_coverage_program_declaration"));
                return false;
            }
        }
        bool read_20;
        if (!has(contract, "coverage_param", read_20, operation_failure)) {
            return false;
        }
        if (read_20) {
            const materials::Declaration *coverage_param_field;
            if (diagnostics::Failure coverage_param_field_failure; !materials::declarations::field(
                    contract, "coverage_param", coverage_param_field, coverage_param_field_failure)) {
                operation_failure = coverage_param_field_failure;
                return false;
            }
            std::string name;
            if (diagnostics::Failure name_failure;
                !materials::declarations::scalar((*coverage_param_field), name, name_failure)) {
                operation_failure = name_failure;
                return false;
            }
            const auto &fields = materials::declarations::items(schema, "param");
            auto field = fields.end();
            for (auto at = fields.begin(); at != fields.end(); ++at) {
                const materials::Declaration *name_field;
                if (diagnostics::Failure name_field_failure;
                    !materials::declarations::field((*at), "name", name_field, name_field_failure)) {
                    operation_failure = name_field_failure;
                    return false;
                }
                if (name_field->is_string() && name_field->get_string() == name) {
                    field = at;
                    break;
                }
            }
            if (field == fields.end()) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-passes.coverage_kind_is_absent_from_shader_interface"));
                return false;
            }
            const materials::Declaration *type_field;
            if (diagnostics::Failure type_field_failure;
                !materials::declarations::field((*field), "type", type_field, type_field_failure)) {
                operation_failure = type_field_failure;
                return false;
            }
            MaterialParameterShape shape;
            if (!material_parameter_shape((*type_field), name, shape, operation_failure)) {
                return false;
            }
            if (shape.scalar != ParameterScalar::u32 || shape.lanes != 1) {
                operation_failure = config(qcodex::localization::message(
                    "message.material-passes.coverage_kind_does_not_fit_shader_interface"));
                return false;
            }
        }

        return true;
    }
    bool validate_material_passes(const material_evidence::MaterialSnapshot &raw,
        const materials::Declaration &contract,
        std::optional<std::uint32_t> selected,
        MaterialError &operation_failure) {
        bool read_3;
        if (!has(contract, "main_technique", read_3, operation_failure)) {
            return false;
        }
        if (read_3) {
            if (!raw.techset_snapshot) {
                operation_failure = unresolved("main_pass",
                    qcodex::localization::message("message.material-passes.native_technique_mask_was_not_inspected"));
                return false;
            }

            std::optional<std::uint32_t> actual_input_value;
            if (!material_pass_id(raw, selected, actual_input_value, operation_failure)) {
                return false;
            }
            auto actual = std::move(actual_input_value);
            if (!actual) {
                operation_failure = unresolved("main_pass",
                    qcodex::localization::message(
                        "message.material-passes.selected_native_technique_id_was_not_resolved"));
                return false;
            }
            const materials::Declaration *main_technique_field;
            if (diagnostics::Failure main_technique_field_failure; !materials::declarations::field(
                    contract, "main_technique", main_technique_field, main_technique_field_failure)) {
                operation_failure = main_technique_field_failure;
                return false;
            }
            if (materials::declarations::builtin<std::uint32_t>(*main_technique_field) != *actual) {
                operation_failure = mismatch("main_pass",
                    qcodex::localization::message("message.material-passes.selected_native_technique_id_differs"));
                return false;
            }
        }

        std::vector<std::pair<const materials::Declaration *, const material_evidence::Technique *>> admitted;
        for (const auto &pass : table_rows(contract, "passes")) {
            const materials::Declaration *technique_field;
            if (diagnostics::Failure technique_field_failure;
                !materials::declarations::field(pass, "technique", technique_field, technique_field_failure)) {
                operation_failure = technique_field_failure;
                return false;
            }
            std::uint32_t read_5;
            if (diagnostics::Failure read_5_failure;
                !materials::declarations::scalar((*technique_field), read_5, read_5_failure)) {
                operation_failure = read_5_failure;
                return false;
            }
            const material_evidence::Technique *read_6;
            if (!require_material_pass(raw, read_5, read_6, operation_failure)) {
                return false;
            }

            const auto &technique = *std::move(read_6);
            for (const auto &[stage, shader] : table_object(pass, "shaders").get_object()) {
                std::optional<std::string> actual_input_value;
                if (!material_shader_identity(&technique, stage.c_str(), actual_input_value, operation_failure)) {
                    return false;
                }
                auto actual = std::move(actual_input_value);
                if (!actual) {
                    operation_failure = unresolved("companion_shader",
                        qcodex::localization::message(
                            "message.material-passes.unique_original_shader_hash_was_not_resolved"));
                    return false;
                }
                if (!shader.is_string() || shader.get_string() != *actual) {
                    operation_failure = mismatch("companion_shader",
                        qcodex::localization::message(
                            "message.material-passes.companion_has_a_different_stage_interface"));
                    return false;
                }
            }
            const auto &alternatives = table_rows(pass, "alternatives");
            if (!alternatives.empty()) {
                for (const auto &alternative : alternatives) {
                    for (const auto &[stage, shader] : alternative.get_object()) {
                        std::optional<std::string> read_7_input_value;
                        if (!material_shader_identity(
                                &technique, stage.c_str(), read_7_input_value, operation_failure)) {
                            return false;
                        }
                        auto read_7 = std::move(read_7_input_value);
                        if (!std::move(read_7)) {
                            operation_failure = unresolved("companion_shader",
                                qcodex::localization::message(
                                    "message.material-passes.unique_original_shader_hash_was_not_resolved"));
                            return false;
                        }
                    }
                }
                const auto match =
                    [&](const auto &alternative, bool &operation_output, MaterialError &operation_failure) -> bool {
                    for (const auto &[stage, shader] : alternative.get_object()) {
                        std::optional<std::string> actual_input_value;
                        if (!material_shader_identity(
                                &technique, stage.c_str(), actual_input_value, operation_failure)) {
                            return false;
                        }
                        auto actual = std::move(actual_input_value);
                        if (!actual || !shader.is_string() || shader.get_string() != *actual) {
                            operation_output = bool(false);
                            return true;
                        }
                    }
                    operation_output = bool(true);
                    return true;
                };
                bool matched = false;
                for (const auto &alternative : alternatives) {
                    bool read_8;
                    if (!match(alternative, read_8, operation_failure)) {
                        return false;
                    }
                    if (read_8) {
                        matched = true;
                        break;
                    }
                }
                if (!matched) {
                    // 仅补充已拒绝原生 pair 的已证必要原因，不把 visibility
                    // ID/normal MRT 或未知实例 screen dither 当成 R74 coverage。
                    std::optional<std::string> pixel, vertex;
                    MaterialError context_failure;
                    if (material_shader_identity(&technique, "ps", pixel, context_failure) &&
                        material_shader_identity(&technique, "vs", vertex, context_failure) && pixel && vertex &&
                        *pixel == "bfec86daf33f9fc166a1b038f76b6b0d244e74a483ba313d15d13d3fe43d2266" &&
                        *vertex == "106d3212e5ee860703ee1cce0c5ed4109e4434a26e82eca17c68c15b40494322") {
                        operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                            "companion_visibility_screen_dither",
                            "Original bfec/106d companion has no texture sample, UV or COLOR consumer. It writes "
                            "primitive ID and face-oriented oct-normal to two uint targets. Its discard requires "
                            "native t24 instance-extra flags, t42 draw flags, t8 entity data and cb2/cb3 screen "
                            "dither inputs, which this local programme does not consume. The inspected colour "
                            "shader and local layer recurrence do not establish this distinct companion path; "
                            "neither an R74 mask/COLOR cutoff nor disabled native dither is inferred.");
                        return false;
                    }
                    operation_failure = mismatch("companion_shader",
                        qcodex::localization::message(
                            "message.material-passes.inspected_companion_stage_pair_differs"));
                    return false;
                }
            }
            admitted.emplace_back(&pass, &technique);
        }
        bool read_11;
        if (!has(contract, "state", read_11, operation_failure)) {
            return false;
        }
        if (read_11) {
            const material_evidence::Technique *read_9;
            if (!material_technique(raw, selected, read_9, operation_failure)) {
                return false;
            }

            const auto *main = std::move(read_9);
            if (!main) {
                operation_failure = unresolved("main_pass",
                    qcodex::localization::message("message.material-passes.selected_main_technique_snapshot_absent"));
                return false;
            }
            const materials::Declaration *state_field;
            if (diagnostics::Failure state_field_failure;
                !materials::declarations::field(contract, "state", state_field, state_field_failure)) {
                operation_failure = state_field_failure;
                return false;
            }
            if (!state((*state_field), *main, operation_failure)) {
                return false;
            }
        }

        for (const auto &[pass, technique] : admitted) {
            NativePassArguments read_12_input_value;
            if (!material_pass_arguments(*technique, read_12_input_value, operation_failure)) {
                return false;
            }
            auto read_12 = std::move(read_12_input_value);
            (void)std::move(read_12);
            bool read_14;
            if (!has(*pass, "state", read_14, operation_failure)) {
                return false;
            }
            if (read_14) {
                const materials::Declaration *state_field;
                if (diagnostics::Failure state_field_failure;
                    !materials::declarations::field((*pass), "state", state_field, state_field_failure)) {
                    operation_failure = state_field_failure;
                    return false;
                }
                if (!state((*state_field), *technique, operation_failure)) {
                    return false;
                }
            }
        }

        return true;
    }
    bool validate_material_coverage_selector(const MaterialDemand &demand, MaterialError &operation_failure) {
        const auto &contract = demand.contract();
        std::string read_1;
        if (diagnostics::Failure read_1_failure;
            !materials::declarations::optional(contract, "coverage_colour", std::string{}, read_1, read_1_failure)) {
            operation_failure = read_1_failure;
            return false;
        }
        bool condition_read_5 = static_cast<bool>(std::move(read_1) == "selected_argb");
        if (condition_read_5) {
            std::optional<std::uint32_t> read_2_input_value;
            if (!demand.coverage_kind(read_2_input_value, operation_failure)) {
                return false;
            }
            auto read_2 = std::move(read_2_input_value);
            bool condition_read_4 = static_cast<bool>(std::move(read_2));
            if (condition_read_4) {
                std::array<std::uint32_t, 4> read_3_input_value;
                if (!demand.control_words(0, read_3_input_value, operation_failure)) {
                    return false;
                }
                auto read_3 = std::move(read_3_input_value);
                condition_read_4 = static_cast<bool>(((std::move(read_3)[0] >> 4) & 7) > 5);
            }
            condition_read_5 = static_cast<bool>(condition_read_4);
        }
        if (condition_read_5) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-passes.native_coverage_selector_exceeds_argb_or_literal_one"));
            return false;
        }

        return true;
    }
    bool validate_material_scalar_inputs(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &demand,
        std::optional<std::uint32_t> selected,
        MaterialError &operation_failure) {
        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        const auto &contract = demand.contract();
        const material_evidence::Technique *read_2;
        if (!main_pass(raw, selected, read_2, operation_failure)) {
            return false;
        }
        NativePassArguments read_3_input_value;
        if (!material_pass_arguments((*read_2), read_3_input_value, operation_failure)) {
            return false;
        }
        auto read_3 = std::move(read_3_input_value);
        (void)std::move(read_3);
        std::string read_5;
        if (diagnostics::Failure read_5_failure;
            !materials::declarations::optional(contract, "color_scope", std::string{}, read_5, read_5_failure)) {
            operation_failure = read_5_failure;
            return false;
        }
        bool condition_read_7 = static_cast<bool>(std::move(read_5) == "replicated_coverage_scalar");
        if (!condition_read_7) {
            std::string read_6;
            if (diagnostics::Failure read_6_failure;
                !materials::declarations::optional(contract, "coverage_uv", std::string{}, read_6, read_6_failure)) {
                operation_failure = read_6_failure;
                return false;
            }
            condition_read_7 = static_cast<bool>(std::move(read_6) == "post_vertex");
        }
        if (condition_read_7) {
            std::array<std::uint32_t, 4> read_4_input_value;
            if (!demand.control_words(0, read_4_input_value, operation_failure)) {
                return false;
            }
            auto read_4 = std::move(read_4_input_value);
            if (((std::move(read_4)[0] >> 4) & 7) > 5) {
                operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                    "coverage_scalar_consumed",
                    qcodex::localization::message(
                        "message.material-passes.native_coverage_selector_exceeds_replicated_scalar_or_literal_one"));
                return false;
            }
        }

        return true;
    }
    bool validate_material_vertex_passes(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::optional<std::uint32_t> selected,
        MaterialError &operation_failure) {
        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        const auto &contract = demand.contract();
        const material_evidence::Technique *read_2;
        if (!main_pass(raw, selected, read_2, operation_failure)) {
            return false;
        }
        const auto &main = (*read_2);
        std::string read_5;
        if (diagnostics::Failure read_5_failure;
            !materials::declarations::optional(contract, "reflection_input", std::string{}, read_5, read_5_failure)) {
            operation_failure = read_5_failure;
            return false;
        }
        if (std::move(read_5) == "external") {
            fastfile::ByteSpan read_3_input_value;
            if (!packet.file_constant(64, read_3_input_value, operation_failure)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            std::uint32_t read_4;
            if (diagnostics::Failure read_4_failure; !fastfile::u32(std::move(read_3), 12, read_4, read_4_failure)) {
                operation_failure = read_4_failure;
                return false;
            }
            const auto selector = read_4 & 255;
            if (selector >= 2 && selector <= 10) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.reflection_input_requires_an_unavailable_individual_scene_probe"));
                return false;
            }
        }
        bool colour_sources_match;
        if (!vertex_sources_match(contract, main, "vertex_sources", colour_sources_match, operation_failure)) {
            return false;
        }
        if (!colour_sources_match) {
            operation_failure = unsupported(qcodex::localization::message(
                "message.material-passes.native_colour_vertex_sources_do_not_satisfy_shader_interface"));
            return false;
        }

        bool read_28;
        if (diagnostics::Failure read_28_failure;
            !materials::declarations::optional(contract, "depth_prepared", false, read_28, read_28_failure)) {
            operation_failure = read_28_failure;
            return false;
        }
        if (std::move(read_28)) {
            const material_evidence::Technique *read_8;
            if (!require_material_pass(raw, 0, read_8, operation_failure)) {
                return false;
            }

            const auto &depth = *std::move(read_8);
            NativePassArguments read_9_input_value;
            if (!material_pass_arguments(depth, read_9_input_value, operation_failure)) {
                return false;
            }
            auto read_9 = std::move(read_9_input_value);
            (void)std::move(read_9);
            bool depth_sources_match;
            if (!vertex_sources_match(
                    contract, depth, "depth_vertex_sources", depth_sources_match, operation_failure)) {
                return false;
            }
            if (!depth_sources_match) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_depth_vertex_sources_do_not_satisfy_shader_interface"));
                return false;
            }

            NativePassState a_input_value;
            if (!material_pass_state(main, a_input_value, operation_failure)) {
                return false;
            }
            auto a = std::move(a_input_value);
            NativePassState b_input_value;
            if (!material_pass_state(depth, b_input_value, operation_failure)) {
                return false;
            }
            auto b = std::move(b_input_value);
            if ((a.blend != "opaque" && a.blend != "additive") || !a.depth_test || a.depth_write ||
                b.blend != "opaque" || !b.depth_test || !b.depth_write || b.two_sided != a.two_sided) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_pass_state_cannot_satisfy_depth_prepared_output"));
                return false;
            }
        }

        return true;
    }
    bool validate_material_pass_outputs(const MaterialDemand &demand, MaterialError &operation_failure) {
        const auto &contract = demand.contract();
        std::string opacity;
        if (diagnostics::Failure opacity_failure;
            !materials::declarations::optional(contract, "opacity_output", std::string{}, opacity, opacity_failure)) {
            operation_failure = opacity_failure;
            return false;
        }
        bool condition_read_16 = static_cast<bool>((!opacity.empty() && opacity != "authored_opaque"));
        if (!condition_read_16) {
            bool read_9;
            if (!has(contract, "scene_depth_response", read_9, operation_failure)) {
                return false;
            }
            bool condition_read_15 = static_cast<bool>(read_9);
            if (!condition_read_15) {
                bool read_10;
                if (!has(contract, "bindless_texture_mix", read_10, operation_failure)) {
                    return false;
                }
                bool condition_read_14 = static_cast<bool>(read_10);
                if (!condition_read_14) {
                    bool read_11;
                    if (!has(contract, "albedo_diffusion", read_11, operation_failure)) {
                        return false;
                    }
                    bool condition_read_13 = static_cast<bool>(read_11);
                    if (!condition_read_13) {
                        bool read_12;
                        if (!has(contract, "backface_tangent_flip", read_12, operation_failure)) {
                            return false;
                        }
                        condition_read_13 = static_cast<bool>(read_12);
                    }
                    condition_read_14 = static_cast<bool>(condition_read_13);
                }
                condition_read_15 = static_cast<bool>(condition_read_14);
            }
            condition_read_16 = static_cast<bool>(condition_read_15);
        }
        if (condition_read_16) {
            MaterialSurfaceControls controls_input_value;
            if (!demand.surface_controls(controls_input_value, operation_failure)) {
                return false;
            }
            auto controls = std::move(controls_input_value);
            if (opacity == "opaque" && !controls.opaque) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_opacity_composition_does_not_fit_shader_output"));
                return false;
            }
            if (opacity == "visibility" && !controls.visibility) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_opacity_composition_needs_a_weighted_visibility_output"));
                return false;
            }
            if (opacity == "optical_accumulation" && !controls.optical_accumulation) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_opacity_composition_needs_optical_accumulation_targets"));
                return false;
            }
            bool read_1;
            if (!unavailable(contract, "scene_depth_response", read_1, operation_failure)) {
                return false;
            }
            bool condition_read_2 = static_cast<bool>(read_1);
            if (condition_read_2) {
                condition_read_2 = static_cast<bool>(controls.depth_response);
            }
            if (condition_read_2) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.material_response_needs_an_unavailable_native_scene_depth_producer"));
                return false;
            }

            bool read_3;
            if (!unavailable(contract, "bindless_texture_mix", read_3, operation_failure)) {
                return false;
            }
            bool condition_read_4 = static_cast<bool>(read_3);
            if (condition_read_4) {
                condition_read_4 = static_cast<bool>(controls.bindless_texture_mix);
            }
            if (condition_read_4) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.native_surface_mixing_requires_an_unavailable_descriptor_producer"));
                return false;
            }

            bool read_5;
            if (!unavailable(contract, "albedo_diffusion", read_5, operation_failure)) {
                return false;
            }
            bool condition_read_6 = static_cast<bool>(read_5);
            if (condition_read_6) {
                condition_read_6 = static_cast<bool>(controls.albedo_diffusion);
            }
            if (condition_read_6) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.shader_output_does_not_implement_albedo_weighted_diffusion"));
                return false;
            }

            bool read_7;
            if (!unavailable(contract, "backface_tangent_flip", read_7, operation_failure)) {
                return false;
            }
            bool condition_read_8 = static_cast<bool>(read_7);
            if (condition_read_8) {
                condition_read_8 = static_cast<bool>(controls.backface_tangent_flip);
            }
            if (condition_read_8) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-passes.shader_frame_does_not_implement_backface_tangent_operation"));
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
