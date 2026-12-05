#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Program preparation is a distinct provider stage after profile selection.
#include "cod_material_system.hpp"
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/asset_readers/material_declarations.hpp>
#include "material_bindings.hpp"
#include "material_numeric.hpp"
#include "material_layers.hpp"
#include "material_preparation.hpp"
#include "material_images.hpp"
#include "cod_program_selection.hpp"
#include <qcodex/material/bundle.hpp>
#include <qcodex/materials/programs.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <type_traits>
#include <format>
#include <set>
#include <tuple>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        constexpr std::string_view slope_filtered_weather_pixel =
            "26a31d7b78e7309d";
        constexpr std::string_view uniform_filtered_weather_pixel =
            "43e9d27f9d551cf1";

        diagnostics::Failure config(std::string_view subject, localization::Text detail) {
            return diagnostics::Failure{"material_config_invalid", std::string(subject) + ": " + detail};
        }
        template<class T>
        bool group_declaration(const std::map<std::string, T, std::less<>> &groups,
            const std::string &name,
            const T *&operation_output,
            MaterialError &operation_failure) {
            const auto found = groups.find(name);
            if (found == groups.end()) {
                operation_failure = config(name, localization::message("message.material-rules.unknown_binding_group"));
                return false;
            }
            operation_output = &found->second;
            return true;
        }

        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }
        bool validate_binding_names(const CodProgramImages &images,
            const materials::Declaration &schema,
            const MaterialParameters &parameters,
            std::set<std::string> &occupied,
            std::string_view subject,
            MaterialError &failure) {
            for (const auto slot : images.slots) {
                const auto &fields = materials::declarations::items(schema, "texture");
                if (std::ranges::none_of(fields, [&](const auto &field) {
                    return field.at("name").get_string() == slot;
                })) {
                    failure = config(subject, "Native program texture is not declared: " + std::string(slot));
                    return false;
                }
                if (!occupied.insert(std::string(slot)).second) {
                    failure = config(subject, "Native program texture is bound twice: " + std::string(slot));
                    return false;
                }
            }
            for (const auto &[name, input] : parameters.inputs) {
                const auto &fields = materials::declarations::items(schema, "param");
                const auto found = std::ranges::find_if(fields, [&](const auto &field) {
                    return field.at("name").get_string() == name;
                });
                MaterialParameterShape shape;
                if (found == fields.end()) {
                    failure = config(subject, "Native program parameter is not declared: " + name);
                    return false;
                }
                if (!material_parameter_shape(found->at("type"), subject, shape, failure)) {
                    return false;
                }
                if (shape.scalar != input.shape.scalar || shape.lanes != input.shape.lanes) {
                    failure = config(subject, "Native program parameter shape differs: " + name);
                    return false;
                }
                if (!occupied.insert(name).second) {
                    failure = config(subject, "Native program input is bound twice: " + name);
                    return false;
                }
            }

            return true;
        }
    } // namespace

    bool CodMaterialSystem::open(const std::map<std::string, std::string_view, std::less<>> &files,
        std::string schema,
        CodMaterialSystem &operation_output,
        MaterialError &operation_failure) {
        CodMaterialSystem result;
        if (!result.initialize(files, std::move(schema), operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool CodMaterialSystem::initialize(const std::map<std::string, std::string_view, std::less<>> &files,
        std::string schema,
        MaterialError &operation_failure) {

        this->name = schema;
        for (const auto &[path, text] : files) {
            if (path.starts_with("programs/") && path.ends_with(".json")) {
                materials::ProgramDeclaration specification;
                diagnostics::Failure failure;
                if (!materials::load_program_specification(files, path, specification, failure, schema)) {
                    operation_failure = failure;
                    return false;
                }
                const materials::ProgramKey key{
                    specification.manifest.at("id").get_string(), specification.program, {}};
                if (!program_definitions.emplace(key, std::move(specification.manifest)).second) {
                    operation_failure = config(path, "Duplicate concrete material program");
                    return false;
                }
            }
        }
        for (const auto &group : cod_input_group_definitions()) {
            if (!this->groups.emplace(group.id, group).second) {
                operation_failure = config(group.id, "Native input group is declared twice");
                return false;
            }
        }
        for (const auto &definition : cod_program_definitions()) {
            const auto &id = definition.id;
            const auto found = program_definitions.find({definition.algorithm, definition.program, {}});
            if (found == program_definitions.end()) {
                operation_failure = config(id, "The native program has no concrete local implementation");
                return false;
            }
            const auto &program_schema = found->second;
            const auto *parameters = cod_program_parameters(id);
            const auto *images = cod_program_images(id);
            const auto *native_program = cod_native_program(id);
            if (!parameters || !images || !native_program) {
                operation_failure = config(id, "Native program preparation is incomplete");
                return false;
            }
            std::set<std::string> occupied;
            if (!validate_binding_names(*images, program_schema, *parameters, occupied, id, operation_failure)) {
                return false;
            }
            std::map<std::string, MaterialParameters, std::less<>> group_parameters;
            for (const auto &group : definition.groups) {
                const auto *group_parameters_definition = cod_program_parameters(id, group);
                const auto *group_images = cod_program_images(group);
                if (!this->groups.contains(group) || !group_parameters_definition || !group_images ||
                    !cod_input_qualifier(group)) {
                    operation_failure = config(group, "Native shared input preparation is incomplete");
                    return false;
                }
                if (!validate_binding_names(
                        *group_images, program_schema, *group_parameters_definition, occupied, id, operation_failure)) {
                    return false;
                }
                group_parameters.emplace(group, *group_parameters_definition);
            }
            std::optional<material::ProviderInputs> provider_inputs;
            if (program_schema.contains("provider_inputs")) {
                material::ProviderInputs inputs;
                diagnostics::Failure input_failure;
                if (!materials::read_provider_input_declaration(
                        program_schema.at("provider_inputs"), "native", inputs, input_failure)) {
                    operation_failure = input_failure;
                    return false;
                }
                provider_inputs = std::move(inputs);
            }
            this->prepared_programs.push_back({id,
                definition.algorithm,
                definition.program,
                &definition,
                *parameters,
                std::move(group_parameters),
                std::move(provider_inputs),
                program_schema,
                native_program,
                images});
        }
        constexpr auto declaration_path = "ff25-material-programs.json";
        const auto declaration = files.find(declaration_path);
        std::map<std::string, std::vector<std::string>> program_keys;
        if (declaration == files.end() || glz::read_json(program_keys, declaration->second)) {
            operation_failure = config(declaration_path, "Invalid native material program declarations");
            return false;
        }
        for (const auto &[rule, material_keys] : program_keys) {
            const auto program = std::ranges::find(this->prepared_programs, rule, &CodPreparedProgram::id);
            if (program == this->prepared_programs.end()) {
                operation_failure = config(rule, "Unknown program in native material declarations");
                return false;
            }
            const auto index = static_cast<std::size_t>(program - this->prepared_programs.begin());
            for (const auto &key : material_keys) {
                std::uint64_t native_key = 0;
                const auto end = key.data() + key.size();
                const auto parsed = std::from_chars(key.data(), end, native_key, 16);
                if (key.size() != 16 || parsed.ec != std::errc{} || parsed.ptr != end || !native_key) {
                    operation_failure = config(rule, "Invalid native material key");
                    return false;
                }
                auto &candidates = this->program_sources[native_key];
                if (!std::ranges::contains(candidates, index)) {
                    candidates.push_back(index);
                }
            }
        }
        return true;
    }

    namespace {
        /// @brief 读取当前材质根的原生键。两种头布局都把这个字段保存在起始处。
        std::uint64_t native_material_key(const material_evidence::MaterialSnapshot &raw) {
            const auto &header = raw.header.bytes;
            std::uint64_t key = 0;
            if (header.size() >= sizeof(key)) {
                for (std::size_t i = 0; i < sizeof(key); ++i) {
                    key |= static_cast<std::uint64_t>(header[i]) << (8 * i);
                }
            }
            return key;
        }

        MaterialGateMiss miss_report(const CodInputMismatch &miss) {
            return {miss.gate,
                localization::render(miss.detail, "en"),
                miss.input ? std::optional{miss.input->report()} : std::nullopt,
                {}};
        }
        /** @brief 识别已核验的 Source24 原生逐次绘制输入门限。 */
        bool is_directional_draw_scene_gate(std::string_view gate) {
            return gate == "native_directional.draw_scene_composition" ||
                gate == "native_directional.draw_scene_weight" || gate == "native_directional.draw_decal";
        }
        /// @brief 识别已核验的原文件高度与逐帧湿度输入约束。
        bool is_height_weather_gate(std::string_view gate) {
            return gate == "native_mapacdd.height_weather" || gate == "native_mapf835.height_weather" ||
                gate == "native_map00245.height_weather";
        }
        /** @brief 取得原生材质规则实际核验过的预通道覆盖输入。 */
        bool native_coverage(const material_evidence::MaterialSnapshot &raw,
            const CodProgramDefinition &definition,
            bool &output,
            MaterialError &failure) {
            if (definition.coverage_from_native_pass_contract) {
                output = true;
                return true;
            }
            const material_evidence::Technique *prepass;
            std::optional<std::string> key;
            if (!material_prepass(raw, prepass, failure) || !material_shader_key(prepass, "ps", key, failure)) {
                return false;
            }
            output = key && std::ranges::contains(definition.coverage_prepass, *key);
            return true;
        }

        bool bootstrap_coverage(const materials::Declaration &contract,
            const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            std::uint32_t &operation_output,
            MaterialError &operation_failure) {

            if (!packet.validate_record(operation_failure)) {
                return false;
            }
            if (!raw.techset || !raw.techset_snapshot) {
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "selector_coverage",
                    localization::message("message.material-rules.current_techset_identity_or_snapshot_unavailable"));
                return false;
            }
            const auto &snapshot = *raw.techset_snapshot;
            if (snapshot.key != raw.techset) {
                operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                    "selector_coverage",
                    localization::message("message.material-rules.snapshot_belongs_to_another_techset"));
                return false;
            }
            if (snapshot.masks.empty()) {
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "selector_coverage",
                    localization::message("message.material-rules.native_technique_mask_unavailable"));
                return false;
            }
            if (!(snapshot.masks.front() & 1)) {
                operation_output = 0;
                return true;
            }

            const material_evidence::Technique *read_9;
            if (!material_prepass(raw, read_9, operation_failure)) {
                return false;
            }
            const auto *depth = read_9;
            if (!depth) {
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "selector_coverage",
                    qcodex::localization::message("message.material-rules.present_depth_companion_is_not_loaded"));
                return false;
            }
            std::optional<std::string> pixel;
            if (!material_shader_key(depth, "ps", pixel, operation_failure)) {
                return false;
            }
            if (!pixel) {
                operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                    "selector_coverage",
                    qcodex::localization::message(
                        "message.material-rules.depth_pixel_shader_identity_is_not_uniquely_readable"));
                return false;
            }
            const auto &coverage = table_rows(contract, "coverage");
            auto found = coverage.end();
            for (auto at = coverage.begin(); at != coverage.end(); ++at) {
                const materials::Declaration *shader_field;
                if (diagnostics::Failure shader_field_failure;
                    !materials::declarations::field((*at), "shader", shader_field, shader_field_failure)) {
                    operation_failure = shader_field_failure;
                    return false;
                }
                if (shader_field->is_string() && shader_field->get_string() == *pixel) {
                    found = at;
                    break;
                }
            }
            if (found == coverage.end()) {
                operation_output = 0;
                return true;
            }
            if (found->contains("vertex")) {
                std::optional<std::string> vertex;
                if (!material_shader_key(depth, "vs", vertex, operation_failure)) {
                    return false;
                }
                if (!vertex) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        "selector_coverage",
                        qcodex::localization::message(
                            "message.material-rules.depth_vertex_shader_identity_is_not_uniquely_readable"));
                    return false;
                }
                const materials::Declaration *vertex_field;
                if (diagnostics::Failure vertex_field_failure;
                    !materials::declarations::field((*found), "vertex", vertex_field, vertex_field_failure)) {
                    operation_failure = vertex_field_failure;
                    return false;
                }
                if (!vertex_field->is_string() || vertex_field->get_string() != *vertex) {
                    operation_output = 0;
                    return true;
                }
            }
            for (const auto &image : table_rows(contract, "globals")) {
                materials::Declaration read_14;
                if (diagnostics::Failure read_14_failure; !materials::declarations::optional(
                        image, "owner", materials::Declaration("main"), read_14, read_14_failure)) {
                    operation_failure = read_14_failure;
                    return false;
                }
                if ((read_14.is_string() && read_14.get_string() == "depth")) {
                    const materials::Declaration *resource_field;
                    if (diagnostics::Failure resource_field_failure;
                        !materials::declarations::field(image, "resource", resource_field, resource_field_failure)) {
                        operation_failure = resource_field_failure;
                        return false;
                    }
                    std::uint32_t read_13;
                    if (diagnostics::Failure read_13_failure;
                        !materials::declarations::scalar((*resource_field), read_13, read_13_failure)) {
                        operation_failure = read_13_failure;
                        return false;
                    }
                    if (!require_material_code_image(*depth, read_13, operation_failure)) {
                        return false;
                    }
                }
            }
            const materials::Declaration *kind_field;
            if (diagnostics::Failure kind_field_failure;
                !materials::declarations::field((*found), "kind", kind_field, kind_field_failure)) {
                operation_failure = kind_field_failure;
                return false;
            }
            std::uint32_t read_16;
            if (diagnostics::Failure read_16_failure;
                !materials::declarations::scalar((*kind_field), read_16, read_16_failure)) {
                operation_failure = read_16_failure;
                return false;
            }
            operation_output = read_16;
            return true;
        }
        bool same_inputs(const std::optional<material::ProviderInputs> &left,
            const std::optional<material::ProviderInputs> &right,
            bool &equal,
            MaterialError &failure) {
            if (left == right) {
                equal = true;
                return true;
            }
            if (!left || !right || left->identity != right->identity || left->format != right->format ||
                left->version != right->version) {
                equal = false;
                return true;
            }
            materials::Declaration left_data, right_data;
            if (!material_input_data(left, left_data, failure) || !material_input_data(right, right_data, failure)) {
                return false;
            }
            equal = serialization::equal_values(left_data, right_data);
            return true;
        }
        bool input_envelope(const std::optional<material::ProviderInputs> &inputs,
            std::optional<material::ProviderInputs> &output,
            MaterialError &failure) {
            if (inputs && inputs->identity.format.provider_id != "native") {
                failure = config("program_selection",
                    localization::message(
                        "message.material-rules.selected_input_declaration_belongs_to_another_provider"));
                return false;
            }
            output = inputs;
            return true;
        }

        bool select_rule_inputs(const CodPreparedProgram &rule,
            const std::map<std::string, CodInputGroupDefinition, std::less<>> &groups,
            const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            std::optional<std::uint32_t> technique,
            std::span<const std::uint32_t> formats,
            const material::IProgramInputsResolver &programs,
            material::ProgramInputSelection &operation_output,
            MaterialError &operation_failure) {

            material::InstanceDesc bootstrap;
            bootstrap.algorithm = rule.algorithm;
            bootstrap.program = rule.program.value_or("");
            bootstrap.label = raw.logical_key;
            std::vector<std::string> names;
            if (diagnostics::Failure names_failure; !programs.selector_parameters(bootstrap, names, names_failure)) {
                operation_failure = names_failure;
                return false;
            }
            const std::set<std::string> selectors(names.begin(), names.end());
            if (selectors.contains("source_baked_volume_sky")) {
                const material_evidence::Technique *native_technique;
                std::optional<std::string> pixel_source;
                if (!material_technique(raw, technique, native_technique, operation_failure) ||
                    !material_shader_key(native_technique, "ps", pixel_source, operation_failure)) {
                    return false;
                }
                // MP PS6E9112 和 SP PS010AC7 使用同一套天空 SVD 与静态烘焙体权重。
                if (pixel_source == slope_filtered_weather_pixel || pixel_source == uniform_filtered_weather_pixel) {
                    bootstrap.params["source_baked_volume_sky"] = std::vector<std::uint32_t>{1u};
                }
            }
            std::set<std::string> projected;
            const auto project = [&](const CodProgramImages &images,
                                     const MaterialParameters &parameters,
                                     MaterialError &operation_failure) -> bool {
                for (const auto &name : selectors) {
                    if (std::ranges::find(images.bank_parameters, name) != images.bank_parameters.end()) {
                        operation_failure = config(rule.id,
                            localization::message(
                                "message.material-rules.variant_selector_depends_on_a_later_texture_bank_output"));
                        return false;
                    }
                    const auto input = parameters.inputs.find(name);
                    if (input != parameters.inputs.end()) {
                        material::Value read_3;
                        if (!input->second.read(raw, packet, read_3, operation_failure)) {
                            return false;
                        }
                        bootstrap.params[name] = std::move(read_3);
                        projected.insert(name);
                    }
                }
                return true;
            };
            if (!project(*rule.images, rule.parameters, operation_failure)) {
                return false;
            }

            for (const auto &name : rule.definition->groups) {
                const MaterialParameters *read_3;
                if (!group_declaration(rule.group_parameters, name, read_3, operation_failure)) {
                    return false;
                }
                const auto &parameters = (*read_3);
                if (std::ranges::none_of(selectors, [&](const auto &selector) {
                    return parameters.inputs.contains(selector);
                })) {
                    continue;
                }

                const CodInputGroupDefinition *selector_declaration;
                if (!group_declaration(groups, name, selector_declaration, operation_failure)) {
                    return false;
                }
                std::optional<CodInputMismatch> selector_gate_miss;
                if (!cod_input_qualifier(name)(raw, packet, formats, selector_gate_miss, operation_failure)) {
                    return false;
                }
                if (const auto miss = std::move(selector_gate_miss)) {
                    if (miss->input && miss->input->storage != MaterialStorage::absent &&
                        miss->input->storage != MaterialStorage::unreadable) {
                        operation_failure = *miss->input;
                        return false;
                    }
                    continue;
                }

                const CodInputGroupDefinition *read_6;
                if (!group_declaration(groups, name, read_6, operation_failure)) {
                    return false;
                }
                if (!project(*cod_program_images(name), parameters, operation_failure)) {
                    return false;
                }
            }
            materials::Declaration contract;
            if (!material_input_data(rule.provider_inputs, contract, operation_failure)) {
                return false;
            }
            if (contract.contains("coverage_param")) {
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
                if (selectors.contains(name)) {
                    std::uint32_t read_8;
                    if (!bootstrap_coverage(contract, raw, packet, read_8, operation_failure)) {
                        return false;
                    }
                    bootstrap.params[name] = std::vector<std::uint32_t>{read_8};
                    projected.insert(name);
                }
            }
            for (const auto &name : selectors) {
                if (!projected.contains(name)) {
                    bool condition_read_18 = static_cast<bool>(table_object(contract, "words").contains(name));
                    if (!condition_read_18) {
                        bool condition_read_17 = static_cast<bool>(table_object(contract, "halves").contains(name));
                        if (!condition_read_17) {
                            bool condition_read_16 =
                                static_cast<bool>(table_object(contract, "numeric_fields").contains(name));
                            if (!condition_read_16) {
                                bool condition_read_15 =
                                    static_cast<bool>(table_object(contract, "uv_fields").contains(name));
                                if (!condition_read_15) {
                                    bool condition_read_10 = static_cast<bool>(contract.contains("layer_count_param"));
                                    if (condition_read_10) {
                                        const materials::Declaration *layer_count_param_field;
                                        if (diagnostics::Failure layer_count_param_field_failure;
                                            !materials::declarations::field(contract,
                                                "layer_count_param",
                                                layer_count_param_field,
                                                layer_count_param_field_failure)) {
                                            operation_failure = layer_count_param_field_failure;
                                            return false;
                                        }
                                        condition_read_10 = static_cast<bool>(layer_count_param_field->is_string() &&
                                            layer_count_param_field->get_string() == name);
                                    }
                                    bool condition_read_14 = static_cast<bool>(condition_read_10);
                                    if (!condition_read_14) {
                                        bool condition_read_12 = static_cast<bool>(contract.contains("coverage_param"));
                                        if (condition_read_12) {
                                            const materials::Declaration *coverage_param_field;
                                            if (diagnostics::Failure coverage_param_field_failure;
                                                !materials::declarations::field(contract,
                                                    "coverage_param",
                                                    coverage_param_field,
                                                    coverage_param_field_failure)) {
                                                operation_failure = coverage_param_field_failure;
                                                return false;
                                            }
                                            condition_read_12 = static_cast<bool>(coverage_param_field->is_string() &&
                                                coverage_param_field->get_string() == name);
                                        }
                                        bool condition_read_13 = static_cast<bool>(condition_read_12);
                                        if (!condition_read_13) {
                                            condition_read_13 = static_cast<bool>(std::ranges::any_of(
                                                table_rows(contract, "layer_count_params"), [&](const auto &entry) {
                                                return entry.is_string() && entry.get_string() == name;
                                            }));
                                        }
                                        condition_read_14 = static_cast<bool>(condition_read_13);
                                    }
                                    condition_read_15 = static_cast<bool>(condition_read_14);
                                }
                                condition_read_16 = static_cast<bool>(condition_read_15);
                            }
                            condition_read_17 = static_cast<bool>(condition_read_16);
                        }
                        condition_read_18 = static_cast<bool>(condition_read_17);
                    }
                    const bool owned = condition_read_18;
                    if (owned) {
                        operation_failure = config(rule.id,
                            qcodex::localization::message(
                                "message.material-rules.file_owned_selector_has_no_independent_bootstrap_binding",
                                {name}));
                        return false;
                    }
                }
            }
            qcodex::material::ProgramInputSelection read_19;
            if (diagnostics::Failure read_19_failure;
                !programs.select_provider_inputs(bootstrap, read_19, read_19_failure, "ff25.material")) {
                operation_failure = read_19_failure;
                return false;
            }
            operation_output = std::move(read_19);
            return true;
        }
        struct RecordAssembly {
            NativeMaterialBindings bindings;
            material::InstanceDesc instance;
            std::vector<MaterialGroupReport> groups;
        };
        bool assemble_record(const CodPreparedProgram &rule,
            const std::map<std::string, CodInputGroupDefinition, std::less<>> &groups_by_name,
            std::string_view profile,
            const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            std::optional<std::uint32_t> technique,
            std::span<const std::uint32_t> formats,
            bool coverage,
            const material::ProgramInputSelection &selection,
            const material::IProgramInputsResolver &programs,
            std::optional<RecordAssembly> &operation_output,
            MaterialError &operation_failure,
            const material::InstanceDesc *authored = nullptr) {

            std::vector<MaterialGroupReport> groups;
            std::optional<material::ProviderInputs> selected_inputs;
            if (!input_envelope(selection.inputs, selected_inputs, operation_failure)) {
                return false;
            }
            NativeMaterialBindings combined;
            bool read_2;
            if (!demand.requires_record(read_2, operation_failure)) {
                return false;
            }
            if (read_2) {
                material::Values read_1;
                if (!material_parameter_defaults(rule.program_schema, read_1, operation_failure)) {
                    return false;
                }
                combined.params = std::move(read_1);
                if (!project_material_numeric(rule.program_schema, raw, packet, demand, combined, operation_failure)) {
                    return false;
                }
            }

            const auto merge = [&](NativeMaterialBindings bound) {
                for (auto &[name, value] : bound.params) {
                    combined.params.insert_or_assign(name, std::move(value));
                }
                for (auto &[name, value] : bound.textures) {
                    combined.textures.insert_or_assign(name, std::move(value));
                }
            };
            // The original order is defaults, native words, own bindings,
            // ordered groups, then derived image/alias projections.
            NativeMaterialBindings read_3;
            if (!bind_material_inputs(
                    *rule.images, raw, packet, rule.parameters, demand, coverage, read_3, operation_failure)) {
                return false;
            }
            merge(std::move(read_3));
            std::vector<const CodInputGroupDefinition *> applied_groups;
            for (const auto &name : rule.definition->groups) {
                const CodInputGroupDefinition *read_4;
                if (!group_declaration(groups_by_name, name, read_4, operation_failure)) {
                    return false;
                }
                const auto &declaration = (*read_4);
                std::optional<CodInputMismatch> miss;
                if (!cod_input_qualifier(name)(raw, packet, formats, miss, operation_failure)) {
                    return false;
                }
                MaterialGroupReport group{name, !miss, {}, {}};
                if (miss) {
                    group.miss = miss_report(*miss);
                    if (miss->input && miss->input->storage != MaterialStorage::absent &&
                        miss->input->storage != MaterialStorage::unreadable) {
                        operation_failure = *miss->input;
                        return false;
                    }
                } else {
                    const MaterialParameters *read_5;
                    if (!group_declaration(rule.group_parameters, name, read_5, operation_failure)) {
                        return false;
                    }
                    NativeMaterialBindings bound;
                    if (!bind_material_inputs(*cod_program_images(name),
                            raw,
                            packet,
                            (*read_5),
                            demand,
                            coverage,
                            bound,
                            operation_failure)) {
                        return false;
                    }
                    group.bindings = material_bindings_report(bound);
                    merge(std::move(bound));
                    applied_groups.push_back(&declaration);
                }
                groups.push_back(std::move(group));
            }
            if (!rule.images->has_inputs && !rule.definition->groups.empty() && applied_groups.empty()) {
                operation_output = std::optional<RecordAssembly>{};
                return true;
            }
            bool read_6;
            if (!demand.requires_record(read_6, operation_failure)) {
                return false;
            }
            if (read_6) {
                for (const auto &[slot, texture] : combined.textures) {
                    if (texture.image >= formats.size() || !formats[texture.image]) {
                        operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                            "sample_format",
                            qcodex::localization::message(
                                "message.material-rules.resolved_image_has_no_inspected_format", {slot}));
                        return false;
                    }
                    std::vector<std::uint32_t> allowed;
                    if (!material_sample_formats(demand.contract(), slot, allowed, operation_failure)) {
                        return false;
                    }
                    if (std::find(allowed.begin(), allowed.end(), formats[texture.image]) == allowed.end()) {
                        operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                            "sample_format",
                            qcodex::localization::message(
                                "message.material-rules.image_is_outside_implemented_sampling_domain", {slot}));
                        return false;
                    }
                }
            }

            material::InstanceDesc instance;
            instance.algorithm = rule.algorithm;
            instance.program = rule.program.value_or("");
            instance.label = raw.logical_key;
            material::StateOverride read_9;
            if (!material_record_state(raw, technique, rule, demand, coverage, read_9, operation_failure)) {
                return false;
            }
            instance.state = std::move(read_9);
            if (!project_material_layer_images(packet, demand, formats, std::nullopt, combined, operation_failure)) {
                return false;
            }
            if (authored) {
                for (const auto &field : materials::declarations::items(rule.program_schema, "param")) {
                    bool read_12;
                    if (diagnostics::Failure read_12_failure;
                        !materials::declarations::optional(field, "editable", false, read_12, read_12_failure)) {
                        operation_failure = read_12_failure;
                        return false;
                    }
                    if (std::move(read_12)) {
                        const materials::Declaration *name_field;
                        if (diagnostics::Failure name_field_failure;
                            !materials::declarations::field(field, "name", name_field, name_field_failure)) {
                            operation_failure = name_field_failure;
                            return false;
                        }
                        std::string name;
                        if (diagnostics::Failure name_failure;
                            !materials::declarations::scalar((*name_field), name, name_failure)) {
                            operation_failure = name_failure;
                            return false;
                        }
                        const auto found = authored->params.find(name);
                        if (found != authored->params.end()) {
                            const materials::Declaration *type_field;
                            if (diagnostics::Failure type_field_failure;
                                !materials::declarations::field(field, "type", type_field, type_field_failure)) {
                                operation_failure = type_field_failure;
                                return false;
                            }
                            MaterialParameterShape shape;
                            if (!material_parameter_shape((*type_field), name, shape, operation_failure)) {
                                return false;
                            }
                            const bool valid = std::visit([&](const auto &values) {
                                using T = typename std::decay_t<decltype(values)>::value_type;
                                const auto scalar = std::is_same_v<T, float> ? ParameterScalar::f32
                                    : std::is_same_v<T, std::uint32_t>       ? ParameterScalar::u32
                                                                             : ParameterScalar::i32;
                                return scalar == shape.scalar && values.size() == shape.lanes &&
                                    std::ranges::all_of(values, [](auto value) {
                                    return std::isfinite(static_cast<double>(value));
                                });
                            }, found->second);
                            if (!valid) {
                                operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                                    "instance_override",
                                    qcodex::localization::message(
                                        "message.material-rules.editable_value_has_an_invalid_type_width_or_finite_domain",
                                        {name}));
                                return false;
                            }
                            combined.params[name] = found->second;
                        }
                    }
                }
            }
            const bool baked_volume_sky = selection.variant == "baked_volume_sky";
            if (baked_volume_sky) {
                combined.params["source_baked_volume_sky"] = std::vector<std::uint32_t>{1u};
            }
            const bool classified_weather = baked_volume_sky || rule.program == "map6e91_screen_diffusion";
            const bool static_world = rule.program == "map6e91_static";
            if (classified_weather || static_world) {
                const material_evidence::Technique *native_technique;
                std::optional<std::string> pixel_source;
                if (!material_technique(raw, technique, native_technique, operation_failure) ||
                    !material_shader_key(native_technique, "ps", pixel_source, operation_failure)) {
                    return false;
                }
                // PS6E91 按几何法线混合深度比较，PS010AC7 直接使用滤波结果。
                if (classified_weather &&
                    (pixel_source == slope_filtered_weather_pixel || pixel_source == uniform_filtered_weather_pixel)) {
                    combined.params["source_classified_weather_depth_filter"] =
                        std::vector<std::uint32_t>{pixel_source == slope_filtered_weather_pixel ? 2u : 1u};
                }
                if (static_world && pixel_source == uniform_filtered_weather_pixel) {
                    // PS010AC7 %3924–%3996 和 %6384–%6440 的原基底积水及普通水膜。
                    combined.params["source_puddle_fallback"] = std::vector<std::uint32_t>{1u};
                }
            }
            if (rule.definition->geometric_normal_filter) {
                combined.params["source_geometric_normal_filter"] = std::vector<std::uint32_t>{1u};
            }
            if (rule.definition->rgb_reflectance) {
                combined.params["source_rgb_reflectance"] = std::vector<std::uint32_t>{1u};
            }
            if (cod_uses_model_ordinal_angles(rule.definition->id)) {
                combined.params["source_model_ordinal_angles"] = std::vector<std::uint32_t>{1u};
            }
            if (rule.definition->id == "ff25.map.model_6d07.static_local" ||
                rule.definition->id == "ff25.map.model_b41d2.static_local" ||
                rule.definition->id == "ff25.map.model_3395.static_local") {
                // 原定长首层不读取 R81，文件中的通用资源表仍完整保留。
                combined.params["source_base_gate_read"] = std::vector<std::uint32_t>{0u};
            }
            if (rule.definition->id == "ff25.character.optical.front_reference" ||
                rule.definition->id == "ff25.character.optical.back_reference" ||
                rule.definition->id == "ff25.character.optical.chromatic_front_reference") {
                if (!raw.preview_request || !raw.preview_request->optical_reference ||
                    !valid_optical_reference(*raw.preview_request->optical_reference)) {
                    operation_failure = MaterialInputError(MaterialFailure::required_operand_missing,
                        "native_character_optical.reference_context",
                        "The qualified character optical reference is absent or invalid; native depth/frame values are not supplied");
                    return false;
                }
                const auto &reference = *raw.preview_request->optical_reference;
                combined.params["preview_optical_depth_units_scale"] = std::vector<float>{reference.depth_units_scale};
                combined.params["preview_optical_log_depth_abc"] =
                    std::vector<float>(reference.log_depth_abc.begin(), reference.log_depth_abc.end());
                // 只表示自身已核程序差异，不解释任何新增原生位。导数倍率1是此 WB 像素参考域，不是原帧值。
                combined.params["character_optical_programme"] = std::vector<std::uint32_t>{
                    rule.definition->id == "ff25.character.optical.chromatic_front_reference" ? 2u
                        : rule.definition->id == "ff25.character.optical.back_reference"      ? 1u
                                                                                              : 0u};
                combined.params["preview_optical_raster_filter_scale"] = std::vector<float>{1.0f};
                const material_evidence::Technique *main = nullptr;
                std::optional<std::string> pixel;
                if (!require_material_pass(raw, 18u, main, operation_failure) ||
                    !material_shader_key(main, "ps", pixel, operation_failure)) {
                    return false;
                }
                const bool directional_optical = pixel == "62fc76e00fca120b";
                if (directional_optical) {
                    fastfile::ByteSpan lobe_controls, coat;
                    if (!packet.runtime_constant(9u, 56u, lobe_controls, operation_failure) ||
                        !packet.runtime_constant(10u, 72u, coat, operation_failure)) {
                        return false;
                    }
                    std::vector<float> controls(2), coat_tint(4);
                    for (std::size_t lane = 0; lane < coat_tint.size(); ++lane) {
                        std::uint32_t coat_word;
                        diagnostics::Failure decode_failure;
                        if (!fastfile::u32(coat, lane * 4u, coat_word, decode_failure)) {
                            operation_failure = decode_failure;
                            return false;
                        }
                        coat_tint[lane] = std::bit_cast<float>(coat_word);
                    }
                    for (std::size_t lane = 0; lane < controls.size(); ++lane) {
                        std::uint32_t lobe_word;
                        if (diagnostics::Failure decode_failure;
                            !fastfile::u32(lobe_controls, (lane + 2u) * 4u, lobe_word, decode_failure)) {
                            operation_failure = decode_failure;
                            return false;
                        }
                        controls[lane] = std::bit_cast<float>(lobe_word);
                    }
                    combined.params["optical_directional"] = std::vector<std::uint32_t>{1u};
                    combined.params["optical_lobe_controls"] = std::move(controls);
                    combined.params["optical_coat_tint"] = std::move(coat_tint);
                }
                if (directional_optical || pixel == "3ec188f5e9ad4024" || pixel == "1bbe0a06e5cec2b9") {
                    // 已资格的首层使用全半精度比例和独立角度。仅重编码局部实例，原字段及原图保持。
                    fastfile::ByteSpan angle;
                    if (!packet.runtime_constant(95u, raw.gpu_layout->first_layer_offset + 144u, angle, operation_failure)) {
                        return false;
                    }
                    std::uint32_t angle_word;
                    if (diagnostics::Failure decode_failure; !fastfile::u32(angle, 0u, angle_word, decode_failure)) {
                        operation_failure = decode_failure;
                        return false;
                    }
                    // 文件前向程序使用 R76 染色，并让 C8.W13 选择 LUT 和 Fresnel。
                    combined.params["optical_file_forward"] = std::vector<std::uint32_t>{1u};
                    auto &coordinates = std::get<std::vector<std::uint32_t>>(combined.params.at("r85"));
                    if ((coordinates[0] & 0x200u) != 0u) {
                        if (!raw.preview_request->reference_emission) {
                            operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                                "native_character_optical.emission_reference",
                                "Explicit model workbench emission gains are unavailable");
                            return false;
                        }
                        const auto &emission = *raw.preview_request->reference_emission;
                        combined.params["emissive_bit20_scale"] = std::vector<float>{emission.frame_scale};
                        combined.params["emissive_scale"] = std::vector<float>{emission.emission_scale};
                    }
                    const auto x = coordinates[2] & 65535u;
                    const auto y = coordinates[2] >> 16u;
                    coordinates[2] = (x >> 4u) | ((y >> 4u) << 11u) | ((angle_word >> 21u) << 22u);
                }
            }
            if (rule.definition->program == "mfp_screen" || rule.definition->program == "mfp_screen_unscoped" ||
                rule.definition->program == "mfp_screen_four_current" ||
                rule.definition->program == "map6e91_screen_diffusion" ||
                rule.definition->program == "visibility_mfp_two_sp" ||
                rule.definition->program == "directional_mfp_current" ||
                rule.definition->program == "directional_one_mfp_current" ||
                rule.definition->program == "sampled_side_two_mfp" ||
                rule.definition->program == "sampled_side_one_mfp" || rule.definition->program == "masked_mfp" ||
                rule.definition->program == "masked_mfp_constant_red" ||
                rule.definition->program == "emission_mfp_current") {
                if (!raw.preview_request || !raw.preview_request->mfp_view) {
                    operation_failure = MaterialInputError(MaterialFailure::required_operand_missing,
                        "mfp_screen.preview_request",
                        "The qualified source-local screen request is absent; diffusion controls are not defaulted");
                    return false;
                }
                // 同一次准备已经通过具体 qualifier；按冻结请求复制，不读 native frame 字段。
                const auto &view = *raw.preview_request->mfp_view;
                combined.params["preview_mfp_controls"] =
                    std::vector<float>(view.controls.begin(), view.controls.end());
                combined.params["preview_mfp_phase_policy"] = std::vector<std::uint32_t>{view.phase_policy};
            }
            if (rule.definition->program == "watch_current") {
                const material_evidence::Technique *selected = nullptr;
                if (!material_technique(raw, technique, selected, operation_failure)) {
                    return false;
                }
                NativePassArguments arguments;
                if (!selected || !material_pass_arguments(*selected, arguments, operation_failure)) {
                    if (!selected) {
                        operation_failure = MaterialInputError(MaterialFailure::required_operand_missing,
                            "watch.native_pass",
                            "The original selected watch technique is unavailable");
                    }
                    return false;
                }
                const auto lcd_arguments = std::ranges::count_if(arguments, [](const NativePassArgument &argument) {
                    return (argument.stage_mask & 2u) != 0u && argument.destination == 2u &&
                        (argument.kind == 3u || argument.kind == 4u);
                });
                const auto lcd = std::ranges::find_if(arguments, [](const NativePassArgument &argument) {
                    return (argument.stage_mask & 2u) != 0u && argument.destination == 2u && argument.kind == 3u &&
                        argument.source == 202u;
                });
                if (lcd_arguments != 1 || lcd == arguments.end()) {
                    operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                        "watch.runtime_lcd_binding",
                        "The selected watch pass does not uniquely bind PS t2 to native code image202");
                    return false;
                }
                // 当前 prefix packer 只重写 tag37.w；PS99c7614 在 +72 仅消费 xyz。
                // 用精确文件地址读取这三个已证保持的通道，不补造未知 runtime w。
                fastfile::ByteSpan gain, control, layer_controls;
                if (!packet.file_constant(37, gain, operation_failure, 72) ||
                    !packet.runtime_constant(77, 88, control, operation_failure) ||
                    !packet.runtime_constant(85, 156, layer_controls, operation_failure)) {
                    return false;
                }
                std::vector<float> rtt_gain(3);
                for (std::size_t lane = 0; lane < rtt_gain.size(); ++lane) {
                    if (!material_float_value(
                            gain, lane, MaterialFloatEncoding::f32, rtt_gain[lane], operation_failure)) {
                        return false;
                    }
                }
                float emission_control;
                if (!material_float_value(
                        control, 3, MaterialFloatEncoding::f32, emission_control, operation_failure)) {
                    return false;
                }
                std::uint32_t layer_flags;
                if (diagnostics::Failure flags_failure; !fastfile::u32(layer_controls, 0, layer_flags, flags_failure)) {
                    operation_failure = flags_failure;
                    return false;
                }
                combined.params["watch_rtt_gain"] = std::move(rtt_gain);
                combined.params["watch_allow_instance_emission"] =
                    std::vector<std::uint32_t>{emission_control == 0.0f ? 1u : 0u};
                combined.params["watch_apply_pre_exposure"] =
                    std::vector<std::uint32_t>{(layer_flags & 0x100000u) != 0u ? 1u : 0u};
            }

            if (rule.definition->program == "weapon_camo_reference" ||
                rule.definition->program == "weapon_camo_reference_emission") {
                combined.params["source_layer_count"] = std::vector<std::uint32_t>{raw.gpu.layer_count};
                for (const auto &[name, resource, offset] :
                    std::array<std::tuple<std::string_view, std::uint8_t, std::uint32_t>, 3>{
                        {{"l0_execution_word", 85u, 140u},
                            {"l1_execution_word", 96u, 344u},
                            {"l2_execution_word", 107u, 548u}}}) {
                    fastfile::ByteSpan bytes;
                    if (!packet.runtime_constant(resource, offset, bytes, operation_failure)) {
                        return false;
                    }
                    std::uint32_t execution;
                    if (diagnostics::Failure decode_failure; !fastfile::u32(bytes, 4u, execution, decode_failure)) {
                        operation_failure = decode_failure;
                        return false;
                    }
                    combined.params[std::string(name)] = std::vector<std::uint32_t>{execution};
                }
            }

            if (rule.definition->program == "weapon_camo_reference_emission") {
                if (!raw.preview_request || !raw.preview_request->reference_emission) {
                    operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                        "native_weapon.reference_emission",
                        "Explicit workbench emission gains are unavailable");
                    return false;
                }
                const auto &controls = *raw.preview_request->reference_emission;
                combined.params["preview_emission_frame_scale"] = std::vector<float>{controls.frame_scale};
                combined.params["preview_emission_scale"] = std::vector<float>{controls.emission_scale};
            }

            if (rule.definition->program == "masked_local_visibility" || rule.definition->program == "masked_mfp" ||
                rule.definition->program == "emission_mfp_current" ||
                rule.id == "ff25.local_layers.model_local_directional_emission_reference") {
                if (!raw.gpu_layout || raw.gpu_layout->first_layer_offset > UINT32_MAX) {
                    operation_failure = MaterialInputError(MaterialFailure::invalid_operand,
                        "native_model.reference_emission",
                        "The native first-layer offset is unavailable");
                    return false;
                }
                const auto first_layer = static_cast<std::uint32_t>(raw.gpu_layout->first_layer_offset);
                fastfile::ByteSpan layer;
                if (!packet.runtime_constant(85u, first_layer, layer, operation_failure)) {
                    return false;
                }
                std::uint32_t flags;
                if (diagnostics::Failure decode_failure; !fastfile::u32(layer, 0u, flags, decode_failure)) {
                    operation_failure = decode_failure;
                    return false;
                }
                if ((flags & 0x200u) != 0u) {
                    if (!raw.preview_request || !raw.preview_request->reference_emission) {
                        operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                            "native_model.reference_emission",
                            "Explicit model workbench emission gains are unavailable");
                        return false;
                    }
                    const auto &controls = *raw.preview_request->reference_emission;
                    combined.params["emissive_bit20_scale"] = std::vector<float>{controls.frame_scale};
                    combined.params["emissive_scale"] = std::vector<float>{controls.emission_scale};
                }
            }

            if (rule.definition->local_lighting_profile != 0) {
                // 原生 PS 固定读取 packet+40 的 z；resource8 必须确在该地址，
                // 不能把其他 prefix 顺序或未提供的 runtime 覆盖当作同一输入。
                fastfile::ByteSpan prefix;
                if (!packet.runtime_constant(8, 40, prefix, operation_failure)) {
                    return false;
                }
                std::uint32_t prefix_z;
                if (diagnostics::Failure word_failure; !fastfile::u32(prefix, 8, prefix_z, word_failure)) {
                    operation_failure = word_failure;
                    return false;
                }
                combined.params["source_native_lighting_profile"] =
                    std::vector<std::uint32_t>{rule.definition->local_lighting_profile};
                combined.params["source_native_view_energy_compensation"] =
                    std::vector<std::uint32_t>{(prefix_z & 0x100000u) == 0u ? 1u : 0u};
                if (rule.definition->local_lighting_profile == 3) {
                    // 当前方向核的 N 偏移与双光泽混合分别固定读取 packet+56.w/+72。
                    fastfile::ByteSpan direction_prefix, lobe_prefix;
                    if (!packet.runtime_constant(9, 56, direction_prefix, operation_failure) ||
                        !packet.runtime_constant(10, 72, lobe_prefix, operation_failure)) {
                        return false;
                    }
                    float primary_smoothness_scale;
                    if (!material_float_value(direction_prefix,
                            2,
                            MaterialFloatEncoding::f32,
                            primary_smoothness_scale,
                            operation_failure)) {
                        return false;
                    }
                    combined.params["source_native_primary_smoothness_scale"] =
                        std::vector<float>{primary_smoothness_scale};
                    std::vector<float> lobe_gain(4);
                    for (std::size_t lane = 0; lane < lobe_gain.size(); ++lane) {
                        if (!material_float_value(
                                lobe_prefix, lane, MaterialFloatEncoding::f32, lobe_gain[lane], operation_failure)) {
                            return false;
                        }
                    }
                    combined.params["source_native_directional_gain"] = std::move(lobe_gain);
                }
            }
            instance.textures = combined.textures;
            instance.params = combined.params;
            qcodex::material::ProgramInputSelection actual;
            if (diagnostics::Failure actual_failure;
                !programs.select_provider_inputs(instance, actual, actual_failure, "ff25.material")) {
                operation_failure = actual_failure;
                return false;
            }
            bool condition_read_14 = static_cast<bool>(actual.variant != selection.variant);
            if (!condition_read_14) {
                std::optional<material::ProviderInputs> read_13;
                if (!input_envelope(actual.inputs, read_13, operation_failure)) {
                    return false;
                }
                bool equal;
                if (!same_inputs(read_13, selected_inputs, equal, operation_failure)) {
                    return false;
                }
                condition_read_14 = !equal;
            }
            if (condition_read_14) {
                operation_failure = config(rule.id,
                    qcodex::localization::message(
                        "message.material-rules.file_projection_changed_a_bootstrapped_program_selector"));
                return false;
            }

            material::MatchInfo matched;
            matched.adapter = "native";
            matched.profile = profile;
            matched.rule_id = rule.id;
            matched.status =
                rule.definition->approximate ? material::MatchStatus::approximate : material::MatchStatus::proven;
            matched.evidence.assign(rule.definition->evidence.begin(), rule.definition->evidence.end());
            matched.notes.assign(rule.definition->notes.begin(), rule.definition->notes.end());
            for (const auto *group : applied_groups) {
                if (group->approximate) {
                    matched.status = material::MatchStatus::approximate;
                }
                matched.evidence.insert(matched.evidence.end(), group->evidence.begin(), group->evidence.end());
                matched.notes.insert(matched.notes.end(), group->notes.begin(), group->notes.end());
            }
            instance.matched = std::move(matched);
            std::vector<qcodex::material::PreviewBasisInput> read_21;
            if (diagnostics::Failure read_21_failure;
                !materials::preview_geometry_inputs(rule.program_schema, read_21, read_21_failure)) {
                operation_failure = read_21_failure;
                return false;
            }
            instance.preview_geometry = std::move(read_21);
            operation_output = RecordAssembly{std::move(combined), std::move(instance), std::move(groups)};
            return true;
        }

    } // namespace
    bool CodMaterialSystem::resolve_program_sources(const material_evidence::MaterialSnapshot &raw,
        MaterialProgramRecognition &operation_output,
        MaterialError &operation_failure) const {

        MaterialProgramRecognition result;
        const auto declarations = this->program_sources.find(native_material_key(raw));
        result.inspection = {raw.techset, declarations != this->program_sources.end(), "native_material_key", false, {}};
        if (declarations != this->program_sources.end()) {
            ColourTechniques colour;
            if (!inspect_material_techniques(raw, colour, operation_failure)) {
                return false;
            }
            for (const auto &technique : colour.candidates) {
                if (!technique.technique_present || (technique.mask_bit != 9 && technique.mask_bit != 18)) {
                    continue;
                }
                std::vector<MaterialFamilyProgram> programs;
                auto &rules = result.rules[technique.compact_index];
                for (const auto index : declarations->second) {
                    const auto &rule = this->prepared_programs[index];
                    rules.push_back(rule.id);
                    programs.push_back({rule.id, rule.algorithm, rule.program});
                }
                result.inspection.candidates.push_back({technique.compact_index, std::move(programs)});
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool CodMaterialSystem::prepare_program_candidates(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const ColourTechniques &colour,
        std::span<const std::uint32_t> formats,
        const material::IProgramInputsResolver &programs,
        MaterialProgramEvaluation &operation_output,
        MaterialError &operation_failure) const {

        MaterialProgramRecognition family;
        if (!resolve_program_sources(raw, family, operation_failure)) {
            return false;
        }
        MaterialProgramEvaluation evaluation;
        if (colour.request_failure || colour.native_selection != "reconstructed_native_default_policy" ||
            colour.candidates.size() != 1) {
            MaterialSelectionReport report;
            report.state = "draw_request_unavailable";
            report.near_misses = std::vector<MaterialGateMiss>{{"native_draw_request",
                colour.request_failure ? colour.request_failure->detail
                                       : "No unique provider native draw request was prepared",
                {},
                {}}};
            evaluation.resolutions.push_back({{}, {}, "native_draw_request_unavailable", std::move(report)});
            evaluation.inspection.profile = this->name;
            evaluation.inspection.family_recognition = family.inspection;
            evaluation.inspection.draw_request = colour;
            operation_output = std::move(evaluation);
            return true;
        }
        const std::vector<std::optional<std::uint32_t>> candidates{colour.candidates.front().compact_index};
        std::vector<MaterialAdmissionCandidate> results;
        bool record_checked = false;
        std::optional<MaterialInputError> record_error;
        for (const auto candidate : candidates) {
            std::vector<MaterialAdmissionInput> admitted;
            std::vector<MaterialGateMiss> near;
            std::vector<MaterialProgramFailure> failures;
            std::vector<MaterialProgramFailure> program_failures;
            std::vector<CodProgramOutcome> outcomes;
            bool missing_directional_draw_scene = false;
            bool missing_height_weather = false;
            bool missing_depth_coverage = false;
            bool missing_emissive_frame = false;
            bool missing_frame_mode = false;
            bool missing_scene_composition_frame = false;
            const auto failure = [&](const CodPreparedProgram &rule,
                                     const MaterialInputError &error,
                                     std::vector<MaterialProgramFailure> &report) {
                auto j = program_failure_report(error, rule.id);
                report.push_back(std::move(j));
                outcomes.push_back({&rule, {}, error});
            };
            for (const auto &rule : this->prepared_programs) {
                const auto recognized_rules = family.rules.find(candidate);
                if (recognized_rules == family.rules.end() ||
                    std::ranges::find(recognized_rules->second, rule.id) == recognized_rules->second.end()) {
                    continue;
                }

                if (!record_checked) {
                    record_checked = true;
                    if (qcodex::asset_readers::ff25::native::MaterialError checked_failure;
                        !packet.validate_record(checked_failure)) {
                        if (const auto *issue = std::get_if<MaterialInputError>(&checked_failure)) {
                            record_error = *issue;
                        } else {
                            operation_failure = std::get<diagnostics::Failure>(checked_failure);
                            return false;
                        }
                    }
                }
                if (record_error) {
                    failure(rule, *record_error, failures);
                    continue;
                }

                std::optional<CodInputMismatch> match_gate_miss;
                MaterialError qualification_failure;
                if (!rule.native_program->qualify(raw, packet, formats, match_gate_miss, qualification_failure)) {
                    if (const auto *issue = std::get_if<MaterialInputError>(&qualification_failure)) {
                        // 同一原生材质键可声明多个程序；包字段失败只属于当前候选。
                        failure(rule, *issue, failures);
                        continue;
                    }
                    operation_failure = std::get<diagnostics::Failure>(std::move(qualification_failure));
                    return false;
                }
                if (const auto miss = std::move(match_gate_miss)) {
                    missing_directional_draw_scene |= is_directional_draw_scene_gate(miss->gate) && miss->input &&
                        miss->input->kind == MaterialFailure::required_operand_missing &&
                        miss->input->storage == MaterialStorage::absent;
                    missing_height_weather |= is_height_weather_gate(miss->gate) && miss->input &&
                        miss->input->kind == MaterialFailure::required_operand_missing;
                    missing_depth_coverage |= miss->gate == "native_map6e91.unit_pre_depth_coverage" && miss->input &&
                        miss->input->kind == MaterialFailure::required_operand_missing &&
                        miss->input->storage == MaterialStorage::absent;
                    missing_emissive_frame |= (miss->gate == "native_map6e91.emissive_frame" ||
                                                  miss->gate == "native_map010a.emissive_frame" ||
                                                  miss->gate == "native_map_world_ready.emissive_frame" ||
                                                  miss->gate == "native_map_world_continuous.emissive_frame" ||
                                                  miss->gate == "native_map_world_primary.emissive_frame") &&
                        miss->input && miss->input->kind == MaterialFailure::required_operand_missing &&
                        miss->input->storage == MaterialStorage::absent;
                    missing_frame_mode |= (miss->gate == "native_map6e91.retro_frame_response" ||
                                              miss->gate == "native_map010a.frame_mask" ||
                                              miss->gate == "native_map0e7859.frame_mask") &&
                        miss->input &&
                        miss->input->kind == MaterialFailure::required_operand_missing &&
                        miss->input->storage == MaterialStorage::absent;
                    missing_scene_composition_frame |=
                        (miss->gate == "native_map12d4.mfp_frame_inputs" ||
                            miss->gate == "native_map_world_ready.mfp_frame_inputs" ||
                            miss->gate == "native_map_world_ready.projected_mfp" ||
                            miss->gate == "native_map6e91.screen_scattering" ||
                            miss->gate == "native_map3395.scene_surface_class" ||
                            miss->gate == "native_map_world_continuous.scene_colour_transform" ||
                            miss->gate == "native_mapf835.frame_mask") &&
                        miss->input && miss->input->kind == MaterialFailure::required_operand_missing;
                    auto n = miss_report(*miss);
                    n.rule_id = rule.id;
                    near.push_back(std::move(n));
                    continue;
                }

                material::ProgramInputSelection selection;
                std::optional<material::ProviderInputs> selected_inputs;
                if (MaterialError selected_inputs_result_failure; ![&]() -> bool {
                    material::ProgramInputSelection value;
                    if (!select_rule_inputs(rule,
                            this->groups,
                            raw,
                            packet,
                            candidate,
                            formats,
                            programs,
                            value,
                            selected_inputs_result_failure)) {
                        return false;
                    }
                    selection = std::move(value);
                    std::optional<material::ProviderInputs> inputs;
                    if (!input_envelope(selection.inputs, inputs, selected_inputs_result_failure)) {
                        return false;
                    }
                    selected_inputs = std::move(inputs);
                    return true;
                }()) {
                    if (const auto *issue = std::get_if<MaterialInputError>(&selected_inputs_result_failure)) {
                        failure(rule, *issue, program_failures);
                        continue;
                    }
                    operation_failure = std::get<diagnostics::Failure>(selected_inputs_result_failure);
                    return false;
                }
                MaterialDemand demand(raw, packet, rule.definition->validate_unconsumed_base_gate);
                if (!demand.initialize(selected_inputs, operation_failure)) {
                    return false;
                }
                if (MaterialError validated_failure; ![&]() -> bool {
                    if (qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                        !validate_material_program_inputs(rule.program_schema, demand.contract(), validation_failure)) {
                        validated_failure = validation_failure;
                        return false;
                    }
                    if (qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                        !validate_material_record(raw, packet, demand, candidate, formats, validation_failure)) {
                        validated_failure = validation_failure;
                        return false;
                    }
                    if (qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                        !validate_material_image_sources(packet, demand, validation_failure)) {
                        validated_failure = validation_failure;
                        return false;
                    }
                    return true;
                }()) {
                    if (const auto *issue = std::get_if<MaterialInputError>(&validated_failure)) {
                        failure(rule, *issue, program_failures);
                        continue;
                    }
                    auto validation_error = std::get<diagnostics::Failure>(std::move(validated_failure));
                    if (validation_error.code == "material_config_invalid") {
                        validation_error.message =
                            localization::Text(std::format("{} ({:016x}): ", rule.id, native_material_key(raw))) +
                            validation_error.message;
                    }
                    operation_failure = std::move(validation_error);
                    return false;
                }
                bool coverage;
                if (!native_coverage(raw, *rule.definition, coverage, operation_failure)) {
                    return false;
                }
                std::vector<MaterialGroupReport> groups;
                std::variant<MaterialBindingsReport, UnavailableOperand> binding;
                bool hit = false;
                std::optional<RecordAssembly> assembled_result_value;
                if (qcodex::asset_readers::ff25::native::MaterialError assembled_result_failure; !assemble_record(rule,
                        this->groups,
                        this->name,
                        raw,
                        packet,
                        demand,
                        candidate,
                        formats,
                        coverage,
                        selection,
                        programs,
                        assembled_result_value,
                        assembled_result_failure)) {
                    if (const auto *issue = std::get_if<MaterialInputError>(&assembled_result_failure)) {
                        binding = UnavailableOperand{"unavailable", issue->report()};
                        outcomes.push_back({&rule, {}, *issue});
                    } else {
                        operation_failure = std::get<diagnostics::Failure>(assembled_result_failure);
                        return false;
                    }
                } else {
                    auto assembled = std::move(assembled_result_value);
                    if (!assembled) {
                        near.push_back({"groups",
                            localization::render(
                                localization::message("message.material-rules.no_binding_group_applied"), "en"),
                            {},
                            rule.id});
                        continue;
                    }
                    groups = std::move(assembled->groups);
                    binding = material_bindings_report(assembled->bindings);
                    outcomes.push_back({&rule, evaluation.candidates.size(), {}});
                    unsigned int read_7;
                    if (diagnostics::Failure read_7_failure; !materials::declarations::optional(
                            rule.program_schema, "material_vertex_channels", 0u, read_7, read_7_failure)) {
                        operation_failure = read_7_failure;
                        return false;
                    }
                    unsigned int read_8;
                    if (diagnostics::Failure read_8_failure; !materials::declarations::optional(
                            rule.program_schema, "material_instance_channels", 0u, read_8, read_8_failure)) {
                        operation_failure = read_8_failure;
                        return false;
                    }
                    evaluation.candidates.push_back({results.size(),
                        admitted.size(),
                        candidate,
                        selected_inputs,
                        std::move(assembled->bindings),
                        std::move(read_7),
                        std::move(read_8),
                        selection,
                        std::move(assembled->instance)});
                    hit = true;
                }
                admitted.push_back({rule.id,
                    rule.algorithm,
                    rule.program,
                    rule.definition->approximate ? "approximate" : "proven",
                    selection.variant,
                    std::move(groups),
                    std::move(binding),
                    hit ? "assembled" : "unavailable",
                    rule.definition->evidence,
                    {}});
            }
            auto resolution = select_cod_program(candidate, outcomes);
            if (!resolution.input) {
                const bool native_program_known =
                    std::ranges::any_of(family.inspection.candidates, [&](const auto &recognized) {
                    return recognized.technique == candidate && !recognized.programs.empty();
                });
                if (native_program_known && resolution.code == "material_program_unrecognized") {
                    // 完整 VS/PS 已识别但记录或伴随阶段不满足时，保留该技术的实际门限失败。
                    // 不让较早的无关离线候选掩盖已识别程序，也不放宽任何输入资格。
                    resolution.code = "material_contract_unsatisfied";
                    resolution.diagnostic.state = "program_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() &&
                    missing_directional_draw_scene) {
                    // 原生绑定阶段确认缺少 Source24。变体门限仍全部保留，且不遮蔽已资格化实现的失败。
                    resolution.code = "native_directional_draw_scene_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() && failures.empty() &&
                    program_failures.empty() && missing_depth_coverage) {
                    resolution.code = "native_depth_coverage_frame_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() && failures.empty() &&
                    program_failures.empty() && missing_emissive_frame) {
                    resolution.code = "native_emissive_frame_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() && failures.empty() &&
                    program_failures.empty() && missing_frame_mode) {
                    resolution.code = "native_frame_mode_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() && missing_height_weather) {
                    resolution.code = "native_height_weather_frame_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                if (resolution.code == "material_contract_unsatisfied" && outcomes.empty() &&
                    missing_scene_composition_frame) {
                    resolution.code = "native_scene_composition_frame_inputs_unavailable";
                    resolution.diagnostic.state = "native_inputs_unavailable";
                }
                const bool unrecognized_source = resolution.code == "material_program_unrecognized" && near.empty();
                const bool vehicle_gloss_source = resolution.code == "material_contract_unsatisfied" &&
                    candidate == 7u && raw.techset == "49873f3dcdc5243c";
                const bool optical_stage_mismatch = resolution.code == "material_contract_unsatisfied" &&
                    candidate == 3u && std::ranges::any_of(near, [](const MaterialGateMiss &miss) {
                        return miss.gate == "native_character_optical.stages";
                    });
                if ((unrecognized_source || vehicle_gloss_source || optical_stage_mismatch) &&
                    outcomes.empty() && failures.empty() &&
                    program_failures.empty()) {
                    // 只细化完整原生身份已核验的来源缺口；不创建算法或覆盖更早的输入/来源失败。
                    std::optional<CodInputMismatch> blocked_source;
                    if (!inspect_map_ce8a_blocked_source(raw, packet, candidate, blocked_source, operation_failure)) {
                        return false;
                    }
                    const bool world_mfp_blocked = blocked_source.has_value();
                    if (!world_mfp_blocked &&
                        !inspect_model_blocked_source(raw, packet, candidate, blocked_source, operation_failure)) {
                        return false;
                    }
                    if (blocked_source && (!optical_stage_mismatch ||
                                              blocked_source->gate == "native_character_optical.volume_overrides")) {
                        if (world_mfp_blocked) {
                            resolution.code = "native_mapce8a_mfp_inputs_unavailable";
                        } else if (blocked_source->gate == "native_2d845.optical_draw_inputs") {
                            resolution.code = "native_2d845_optical_inputs_unavailable";
                        } else if (blocked_source->gate == "prefixed_gate.entity_weight") {
                            resolution.code = "native_prefixed_entity_weight_unavailable";
                        } else if (blocked_source->gate == "native_layer.entity_overrides") {
                            resolution.code = "native_layer_entity_overrides_unavailable";
                        } else if (is_directional_draw_scene_gate(blocked_source->gate)) {
                            resolution.code = "native_directional_draw_scene_inputs_unavailable";
                        } else if (blocked_source->gate == "native_b474.display_emission_frame") {
                            resolution.code = "native_display_emission_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_watch.runtime_display_image") {
                            resolution.code = "native_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_optical.atlas_emission_frame") {
                            resolution.code = "native_optical_atlas_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_model.atlas_emission_frame") {
                            resolution.code = "native_material_atlas_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_model.layer_emission_frame") {
                            resolution.code = "native_material_emission_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_optical.compact_frame_bins") {
                            resolution.code = "native_optical_prepare_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_optical.scene_depth_coverage") {
                            resolution.code = "native_optical_scene_depth_inputs_unavailable";
                        } else if (blocked_source->gate.starts_with("native_map6d07.depth_coverage_") ||
                            blocked_source->gate.starts_with("native_map00245.depth_coverage_") ||
                            blocked_source->gate.starts_with("native_map482485.depth_coverage_") ||
                            blocked_source->gate.starts_with("native_map8ae895.depth_coverage_") ||
                            blocked_source->gate == "native_map3395.depth_coverage_5c902" ||
                            blocked_source->gate == "native_mapebae.depth_coverage_54077a" ||
                            blocked_source->gate == "native_map010ac7.depth_coverage_54077a" ||
                            blocked_source->gate == "native_map0125.depth_coverage_828c5b" ||
                            blocked_source->gate == "native_mapb457.depth_coverage_895da6" ||
                            blocked_source->gate == "native_map39fee.depth_coverage_40d360" ||
                            blocked_source->gate == "native_map990618.depth_coverage_828c5b" ||
                            blocked_source->gate.starts_with("native_map9b0d79.depth_coverage_") ||
                            blocked_source->gate == "native_mapb9dcd6.depth_coverage_1845a0" ||
                            blocked_source->gate == "native_map021d62.depth_coverage_895da6" ||
                            blocked_source->gate == "native_map7d26f8.depth_coverage_0c337e" ||
                            blocked_source->gate == "native_map13ca85.depth_coverage_d2dce0" ||
                            blocked_source->gate == "native_map12d4.depth_coverage_300b19" ||
                            blocked_source->gate == "native_map12d4.depth_coverage_49d851" ||
                            blocked_source->gate == "native_map41f6.depth_coverage_300b19" ||
                            blocked_source->gate == "native_map41f6.depth_coverage_49d851" ||
                            blocked_source->gate == "native_mapa34fd7.depth_coverage_284fe5" ||
                            blocked_source->gate == "native_mapa34fd7.depth_coverage_aa69d4") {
                            resolution.code = "native_depth_coverage_frame_inputs_unavailable";
                        } else if (is_height_weather_gate(blocked_source->gate)) {
                            resolution.code = "native_height_weather_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_dfe2.frame_gloss" ||
                            blocked_source->gate == "native_fb94.vehicle_frame_gloss") {
                            resolution.code = "native_gloss_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_9ed349.draw_scene_composition" ||
                            blocked_source->gate == "native_45d3ad.cinematic_texture_frame" ||
                            blocked_source->gate == "native_mapb5c430.screen_samples" ||
                            blocked_source->gate == "native_map9a5af6.mfp_frame_inputs" ||
                            blocked_source->gate == "native_map9a5af6.screen_samples" ||
                            blocked_source->gate == "native_map9b0d79.screen_samples" ||
                            blocked_source->gate == "native_map8ae895.screen_samples" ||
                            blocked_source->gate == "native_map366404.screen_samples" ||
                            blocked_source->gate == "native_map817615.screen_samples" ||
                            blocked_source->gate == "native_mapa6add4.screen_samples" ||
                            blocked_source->gate == "native_mapab9404.screen_samples" ||
                            blocked_source->gate == "native_map2913a7.screen_samples" ||
                            blocked_source->gate == "native_mapf36d54.screen_samples" ||
                            blocked_source->gate == "native_map133c4b.screen_samples" ||
                            blocked_source->gate == "native_mape1bb6e.screen_samples" ||
                            blocked_source->gate == "native_map5a9fa7.screen_samples" ||
                            blocked_source->gate == "native_map06aa5e.screen_samples" ||
                            blocked_source->gate == "native_map2bd72b.screen_samples" ||
                            blocked_source->gate == "native_map2861f3.frame_response" ||
                            blocked_source->gate == "native_map23949.scattering_frame_inputs" ||
                            blocked_source->gate == "native_map_world_ready.mfp_frame_inputs") {
                            resolution.code = "native_scene_composition_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_optical.colour_frame_mode" ||
                            blocked_source->gate == "native_9a5d5b.frame_mode" ||
                            blocked_source->gate == "native_1ef018.frame_mode" ||
                            blocked_source->gate == "native_map032e7d.frame_mask" ||
                            blocked_source->gate == "native_map757444.frame_mask" ||
                            blocked_source->gate == "native_map4365ce.frame_mask" ||
                            blocked_source->gate == "native_mapee4d2f.frame_mask" ||
                            blocked_source->gate == "native_mapc57cee.frame_mask" ||
                            blocked_source->gate == "native_mapc101ea.frame_mask" ||
                            blocked_source->gate == "native_map4fcd46.frame_mask" ||
                            blocked_source->gate == "native_mape99782.frame_mask" ||
                            blocked_source->gate == "native_mapb18869.frame_mask" ||
                            blocked_source->gate == "native_mapebf119.frame_mask" ||
                            blocked_source->gate == "native_map13ca85.frame_mask" ||
                            blocked_source->gate == "native_map0cecf2.frame_combination" ||
                            blocked_source->gate == "native_mapb7210.frame_response" ||
                            blocked_source->gate == "native_mapbb7ca.frame_response" ||
                            blocked_source->gate == "native_mapfb597a.frame_response") {
                            resolution.code = "native_frame_mode_inputs_unavailable";
                        } else if (blocked_source->gate == "native_model.uv_displacement_frame") {
                            resolution.code = "native_material_uv_frame_inputs_unavailable";
                        } else if (blocked_source->gate == "native_character_optical.volume_overrides" ||
                            blocked_source->gate == "native_optical.colour_volume") {
                            resolution.code = "native_optical_volume_inputs_unavailable";
                        } else {
                            resolution.code = candidate == 3u ? "native_dbb90_camo_inputs_unavailable"
                                                              : "native_873a_refracted_inputs_unavailable";
                        }
                        resolution.diagnostic.state = "native_inputs_unavailable";
                        near.push_back(miss_report(*blocked_source));
                    }
                }
                resolution.diagnostic.near_misses = near;
                std::vector<MaterialProgramFailure> interfaces;
                for (const auto &outcome : outcomes) {
                    if (outcome.failure && outcome.failure->kind == MaterialFailure::interface_mismatch) {
                        auto j = program_failure_report(*outcome.failure, outcome.rule->id);
                        interfaces.push_back(std::move(j));
                    }
                }
                resolution.diagnostic.interface_misses = std::move(interfaces);
            }
            auto selected = resolution.diagnostic;
            if (resolution.input) {
                const auto &input = evaluation.candidates[*resolution.input];
                selected.input_candidate = input.rule_index;
            }
            results.push_back({candidate,
                std::move(admitted),
                std::move(near),
                std::move(failures),
                std::move(program_failures),
                std::move(selected)});
            evaluation.resolutions.push_back(std::move(resolution));
        }
        // 仅向后续来源/图像准备发布每个原生 technique 已选定的本机执行路径。
        // 未选候选的可选场景图像不应成为当前路径的来源要求。
        std::vector<MaterialCandidateInputs> selected_inputs;
        for (auto &resolution : evaluation.resolutions) {
            if (resolution.input) {
                auto &input = evaluation.candidates[*resolution.input];
                resolution.input = selected_inputs.size();
                selected_inputs.push_back(std::move(input));
            }
        }
        evaluation.candidates = std::move(selected_inputs);
        // 唯一原生请求的结果固定在0；程序未知或输入失败都不能改选另一个技术。
        auto recognition = family.inspection;
        recognition.recognized = false;
        for (const auto &entry : recognition.candidates) {
            if (std::ranges::find(candidates, entry.technique) != candidates.end()) {
                recognition.recognized = true;
            }
        }
        evaluation.inspection = {this->name,
            this->prepared_programs.size(),
            this->groups.size(),
            this->program_definitions.size(),
            std::move(recognition),
            "record_instances_and_selection",
            "not_prepared",
            evaluation.selected,
            std::move(results),
            {}};
        evaluation.inspection.draw_request = colour;
        operation_output = std::move(evaluation);
        return true;
    }
    bool CodMaterialSystem::prepare_instance(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        std::optional<std::uint32_t> technique,
        std::span<const std::uint32_t> formats,
        const material::InstanceDesc &authored,
        const material::ProgramInputSelection &selection,
        const material::IProgramInputsResolver &programs,
        material::InstanceDesc &operation_output,
        MaterialError &operation_failure) const {

        if (!authored.matched) {
            operation_failure = config(authored.algorithm,
                qcodex::localization::message(
                    "message.material-rules.selected_instance_has_no_provider_binding_declaration"));
            return false;
        }
        const auto found =
            std::find_if(this->prepared_programs.begin(), this->prepared_programs.end(), [&](const auto &rule) {
            return rule.id == authored.matched->rule_id;
        });
        if (found == this->prepared_programs.end() || found->algorithm != authored.algorithm ||
            found->program.value_or("") != authored.program) {
            operation_failure = config(authored.algorithm,
                qcodex::localization::message(
                    "message.material-rules.selected_provider_binding_declaration_is_unavailable"));
            return false;
        }
        const auto &rule = *found;
        if (!packet.validate_record(operation_failure)) {
            return false;
        }

        const auto candidates = this->program_sources.find(native_material_key(raw));
        const auto index = static_cast<std::size_t>(found - this->prepared_programs.begin());
        if (candidates == this->program_sources.end() || !std::ranges::contains(candidates->second, index)) {
            operation_failure = MaterialInputError(MaterialFailure::interface_mismatch,
                "selected_material_source",
                "The native material key does not declare the selected program");
            return false;
        }

        std::optional<CodInputMismatch> selected_gate_miss;
        if (!rule.native_program->qualify(raw, packet, formats, selected_gate_miss, operation_failure)) {
            return false;
        }
        if (const auto miss = std::move(selected_gate_miss)) {
            if (miss->input) {
                operation_failure = *miss->input;
                return false;
            }
            operation_failure = MaterialInputError(
                MaterialFailure::interface_mismatch, "selected_material_source", miss->gate + ": " + miss->detail);
            return false;
        }

        qcodex::material::ProgramInputSelection selected_program_inputs;
        if (diagnostics::Failure selected_program_inputs_failure; !programs.select_provider_inputs(
                authored, selected_program_inputs, selected_program_inputs_failure, "ff25.material")) {
            operation_failure = selected_program_inputs_failure;
            return false;
        }
        if (std::move(selected_program_inputs) != selection) {
            operation_failure = config(rule.id,
                qcodex::localization::message(
                    "message.material-rules.selected_input_contract_differs_from_the_effective_authored_instance"));
            return false;
        }

        std::optional<material::ProviderInputs> read_4;
        if (!input_envelope(selection.inputs, read_4, operation_failure)) {
            return false;
        }
        MaterialDemand demand(raw, packet, rule.definition->validate_unconsumed_base_gate);
        if (!demand.initialize(std::move(read_4), operation_failure)) {
            return false;
        }
        if (!validate_material_program_inputs(rule.program_schema, demand.contract(), operation_failure)) {
            return false;
        }
        if (!validate_material_record(raw, packet, demand, technique, formats, operation_failure)) {
            return false;
        }
        if (!validate_material_image_sources(packet, demand, operation_failure)) {
            return false;
        }
        bool coverage;
        if (!native_coverage(raw, *rule.definition, coverage, operation_failure)) {
            return false;
        }
        std::optional<RecordAssembly> prepared;
        if (!assemble_record(rule,
                this->groups,
                this->name,
                raw,
                packet,
                demand,
                technique,
                formats,
                coverage,
                selection,
                programs,
                prepared,
                operation_failure,
                &authored)) {
            return false;
        }
        if (!prepared) {
            operation_failure = MaterialInputError(MaterialFailure::interface_mismatch,
                "selected_material_source",
                qcodex::localization::message(
                    "message.material-rules.selected_rule_no_longer_has_an_admitted_binding_group"));
            return false;
        }
        operation_output = std::move(prepared->instance);
        return true;
    }
    const CodMaterialSystem &cod_material_system() {
        static const CodMaterialSystem value = []() {
            const auto &bundle = asset_readers::material_declarations();
            CodMaterialSystem compiled_value;
            if (qcodex::asset_readers::ff25::native::MaterialError compiled_failure;
                !CodMaterialSystem::open(bundle.files, "ff25.material", compiled_value, compiled_failure)) {
                if (const auto *failure = std::get_if<diagnostics::Failure>(&compiled_failure)) {
                    diagnostics::fatal(localization::render(failure->message));
                }
                diagnostics::fatal(localization::render(std::get<MaterialInputError>(compiled_failure).detail));
            }
            return std::move(compiled_value);
        }();
        return value;
    }
} // namespace qcodex::asset_readers::ff25::native
