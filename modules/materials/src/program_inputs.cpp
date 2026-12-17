#include "program_declarations.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/materials/programs.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace qcodex::materials {
    namespace {

        const Declaration::array_t &declaration_array(const Declaration &node, const char *key) {
            static const Declaration::array_t empty;
            return node.contains(key) ? node.at(key).get_array() : empty;
        }
        struct Entry {
            const Declaration *manifest;
            std::map<std::string, std::uint32_t, std::less<>> defaults;
        };
    } // namespace
    struct ProgramInputsIndex::Impl {
        std::map<std::string, ProgramDeclaration, std::less<>> declarations;
        std::map<ProgramKey, Entry> entries;
        bool canonical(std::string_view algorithm,
            std::string_view program,
            ProgramKey &operation_output,
            diagnostics::Failure &operation_failure) const {
            ProgramKey key{std::string(algorithm), std::string(program), {}};
            if (!entries.contains(key)) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.compiler.unknown_material_program")};
                return false;
            }
            operation_output = std::move(key);
            return true;
        }
    };
    ProgramInputsIndex::ProgramInputsIndex(const material::Bundle &bundle) : impl(std::make_unique<Impl>()) {
        QCODEX_MEASURE_SCOPE(Materials::PrepareProgramInputs);
        if (diagnostics::Failure initialized_failure; !initialize(bundle, initialized_failure)) {
            diagnostics::fatal(localization::render(initialized_failure.message));
        }
    }
    const std::map<std::string, ProgramDeclaration, std::less<>> &ProgramInputsIndex::declarations() const {
        return impl->declarations;
    }
    bool ProgramInputsIndex::initialize(const material::Bundle &bundle, diagnostics::Failure &operation_failure) {

        for (const auto &[path, text] : bundle.files) {
            if ((path.starts_with("programs/") || path.starts_with("engine/")) && path.ends_with(".json")) {
                ProgramDeclaration specification;
                if (!load_program_specification(bundle.files, path, specification, operation_failure)) {
                    return false;
                }
                auto &declaration = impl->declarations[path];
                declaration = std::move(specification);
                const auto &manifest = declaration.manifest;
                const Declaration *id_field;
                if (!declarations::field(manifest, "id", id_field, operation_failure)) {
                    return false;
                }
                std::string read_3;
                if (!declarations::scalar((*id_field), read_3, operation_failure)) {
                    return false;
                }
                const ProgramKey key{std::move(read_3), declaration.program, {}};
                Entry entry{&manifest, {}};
                if (manifest.contains("assembly")) {
                    for (const auto &feature : manifest.at("assembly").at("features").get_array()) {
                        const auto &selector = feature.at("selector").get_string();
                        if (!selector.empty()) {
                            entry.defaults.emplace(selector, 0u);
                        }
                    }
                }
                std::set<std::string> variants;
                std::vector<material::PreviewBasisInput> read_4;
                if (!preview_geometry_inputs(manifest, read_4, operation_failure)) {
                    return false;
                }
                (void)std::move(read_4);
                for (const auto &v : declaration_array(manifest, "program_variants")) {
                    const Declaration *key_field;
                    if (!declarations::field(v, "key", key_field, operation_failure)) {
                        return false;
                    }
                    std::string id;
                    if (!declarations::scalar((*key_field), id, operation_failure)) {
                        return false;
                    }
                    if (id.empty() || !variants.insert(id).second) {
                        operation_failure = diagnostics::Failure{"material_config_invalid",
                            qcodex::localization::message("message.program-inputs.invalid_material_variant_key")};
                        return false;
                    }
                    const Declaration *when_u32_field;
                    if (!declarations::field(v, "when_u32", when_u32_field, operation_failure)) {
                        return false;
                    }
                    const auto &selectors = (*when_u32_field);
                    if (!selectors.is_object() || selectors.empty()) {
                        operation_failure = diagnostics::Failure{"material_config_invalid",
                            qcodex::localization::message("message.manifest.variant_needs_a_selector")};
                        return false;
                    }
                    for (const auto &[name, expected] : selectors.get_object()) {
                        bool condition_read_10 = static_cast<bool>(!(expected.is_int64() || expected.is_uint64()));
                        if (!condition_read_10) {
                            std::int64_t read_7;
                            if (!declarations::scalar(expected, read_7, operation_failure)) {
                                return false;
                            }
                            bool condition_read_9 = static_cast<bool>(read_7 < 0);
                            if (!condition_read_9) {
                                std::uint64_t read_8;
                                if (!declarations::scalar(expected, read_8, operation_failure)) {
                                    return false;
                                }
                                condition_read_9 = static_cast<bool>(read_8 > 0xffffffffull);
                            }
                            condition_read_10 = static_cast<bool>(condition_read_9);
                        }
                        if (condition_read_10) {
                            operation_failure = diagnostics::Failure{"material_config_invalid",
                                qcodex::localization::message("message.program-inputs.invalid_variant_selector_value")};
                            return false;
                        }

                        const auto &parameters = declaration_array(manifest, "param");
                        auto field = parameters.end();
                        for (auto at = parameters.begin(); at != parameters.end(); ++at) {
                            const Declaration *name_field;
                            if (!declarations::field((*at), "name", name_field, operation_failure)) {
                                return false;
                            }
                            if (name_field->is_string() && name_field->get_string() == name) {
                                field = at;
                                break;
                            }
                        }
                        bool condition_read_13 = static_cast<bool>(field == parameters.end());
                        if (!condition_read_13) {
                            const Declaration *type_field;
                            if (!declarations::field((*field), "type", type_field, operation_failure)) {
                                return false;
                            }
                            condition_read_13 =
                                static_cast<bool>(!type_field->is_string() || type_field->get_string() != "u32");
                        }
                        if (condition_read_13) {
                            operation_failure = diagnostics::Failure{"material_config_invalid",
                                qcodex::localization::message("message.manifest.variant_requires_scalar_u32")};
                            return false;
                        }

                        const Declaration *default_field;
                        if (!declarations::field((*field), "default", default_field, operation_failure)) {
                            return false;
                        }
                        auto value = (*default_field);
                        if (value.is_array()) {
                            if (value.size() != 1) {
                                operation_failure = diagnostics::Failure{"material_config_invalid",
                                    qcodex::localization::message(
                                        "message.program-inputs.invalid_selector_default_width")};
                                return false;
                            }
                            const Declaration *read_15;
                            if (!declarations::field(value, 0, read_15, operation_failure)) {
                                return false;
                            }
                            value = (*read_15);
                        }
                        double number;
                        if (!declarations::scalar(value, number, operation_failure)) {
                            return false;
                        }
                        if (!std::isfinite(number) || number < 0 || number > 4294967295. ||
                            number != std::trunc(number)) {
                            operation_failure = diagnostics::Failure{"material_config_invalid",
                                qcodex::localization::message("message.program-inputs.invalid_u32_selector_default")};
                            return false;
                        }
                        entry.defaults[name] = static_cast<std::uint32_t>(number);
                    }
                }
                if (!impl->entries.emplace(key, std::move(entry)).second) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.program-inputs.duplicate_material_program")};
                    return false;
                }
            }
        }

        return true;
    }

    ProgramInputsIndex::~ProgramInputsIndex() = default;
    ProgramInputsIndex::ProgramInputsIndex(ProgramInputsIndex &&) noexcept = default;
    ProgramInputsIndex &ProgramInputsIndex::operator=(ProgramInputsIndex &&) noexcept = default;
    bool ProgramInputsIndex::geometry_requirements(const material::InstanceDesc &description,
        material::GeometryRequirements &output,
        diagnostics::Failure &failure) const {
        ProgramKey key;
        if (!select(description.algorithm, description.program, description.params, key, failure)) {
            return false;
        }
        const auto found = impl->entries.find({key.algorithm, key.program, {}});
        if (found == impl->entries.end()) {
            failure = {"material_config_invalid", "Concrete material program is absent"};
            return false;
        }
        Declaration specification;
        if (!effective_program_manifest(*found->second.manifest, key.variant, specification, failure)) {
            return false;
        }
        material::GeometryRequirements candidate;
        if (!declarations::optional(
                specification, "material_vertex_channels", 0u, candidate.vertex_channels, failure) ||
            !declarations::optional(
                specification, "material_instance_channels", 0u, candidate.instance_channels, failure) ||
            !declarations::optional(specification, "deforms_vertices", false, candidate.deforms_vertices, failure) ||
            !declarations::optional(
                specification, "mesh_source_buffer", false, candidate.mesh_source_buffer, failure) ||
            !declarations::optional(
                specification, "prepared_positions", false, candidate.prepared_positions, failure)) {
            return false;
        }
        output = candidate;
        return true;
    }
    bool ProgramInputsIndex::validate_required_inputs(
        const material::InstanceDesc &desc, diagnostics::Failure &failure) const {
        ProgramKey key;
        if (!select(desc.algorithm, desc.program, desc.params, key, failure)) {
            return false;
        }
        const auto &entry = impl->entries.at({key.algorithm, key.program, {}});
        Declaration variant;
        const Declaration *manifest = entry.manifest;
        if (!key.variant.empty()) {
            if (!effective_program_manifest(*manifest, key.variant, variant, failure)) {
                return false;
            }
            manifest = &variant;
        }
        const auto check = [&](const char *field, const auto &supplied) {
            for (const auto &member : declaration_array(*manifest, field)) {
                const auto name = member.at("name").get_string();
                if (declarations::builtin_optional(member, "required", false) && !supplied.contains(name)) {
                    const auto label = desc.label.empty() ? desc.algorithm : desc.label + " (" + desc.algorithm + ")";
                    failure = {"required_input_missing",
                        localization::message("message.instance.required_input_is_missing", {label, name})};
                    return false;
                }
            }
            return true;
        };
        return check("param", desc.params) && check("texture", desc.textures);
    }
    bool ProgramInputsIndex::selector_parameters(const material::InstanceDesc &desc,
        std::vector<std::string> &operation_output,
        diagnostics::Failure &operation_failure) const {
        qcodex::materials::ProgramKey key_input_value;
        if (!impl->canonical(desc.algorithm, desc.program, key_input_value, operation_failure)) {
            return false;
        }
        auto key = std::move(key_input_value);
        const auto entry_value = impl->entries.find(key);
        if (entry_value == impl->entries.end()) {
            std::terminate();
        }
        const auto &entry = entry_value->second;
        std::vector<std::string> result;
        for (const auto &[name, value] : entry.defaults) {
            result.push_back(name);
        }
        operation_output = std::move(result);
        return true;
    }
    bool ProgramInputsIndex::select(std::string_view algorithm,
        std::string_view program,
        const material::Values &supplied,
        ProgramKey &operation_output,
        diagnostics::Failure &operation_failure) const {
        ProgramKey key;
        if (!impl->canonical(algorithm, program, key, operation_failure)) {
            return false;
        }
        const auto entry_value = impl->entries.find(key);
        if (entry_value == impl->entries.end()) {
            std::terminate();
        }
        const auto &entry = entry_value->second;
        auto values = entry.defaults;
        for (auto &[name, value] : values) {
            const auto found = supplied.find(name);
            if (found != supplied.end()) {
                const auto *words = std::get_if<std::vector<std::uint32_t>>(&found->second);
                if (!words || words->size() != 1) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.program-inputs.material_selector_requires_scalar_u32", {name})};
                    return false;
                }
                value = words->front();
            }
        }
        if (entry.manifest->contains("assembly")) {
            if (!values.empty()) {
                key.variant = "v1";
                for (const auto &feature : entry.manifest->at("assembly").at("features").get_array()) {
                    const auto &selector = feature.at("selector").get_string();
                    if (const auto value = values.find(selector); value != values.end()) {
                        if (!supplied.contains(selector) || value->second > 1) {
                            operation_failure = {
                                "material_config_invalid", "Missing or invalid assembly selector: " + selector};
                            return false;
                        }
                        key.variant += value->second ? "_1" : "_0";
                        values.erase(value);
                    }
                }
            }
            operation_output = std::move(key);
            return true;
        }
        for (const auto &variant : declaration_array(*entry.manifest, "program_variants")) {
            bool matches = true;
            const Declaration *variant_when_u32_field;
            if (!declarations::field(variant, "when_u32", variant_when_u32_field, operation_failure)) {
                return false;
            }
            for (const auto &[name, expected] : (*variant_when_u32_field).get_object()) {
                if (matches) {
                    const auto value = values.find(name);
                    if (value == values.end()) {
                        operation_failure =
                            diagnostics::Failure{"material_config_invalid", "Variant selector default is absent"};
                        return false;
                    }
                    std::uint32_t read_1;
                    if (!declarations::scalar(expected, read_1, operation_failure)) {
                        return false;
                    }
                    matches = value->second == read_1;
                }
            }

            if (matches) {
                if (!key.variant.empty()) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.program-inputs.ambiguous_material_program_variants")};
                    return false;
                }
                const Declaration *key_field;
                if (!declarations::field(variant, "key", key_field, operation_failure)) {
                    return false;
                }
                std::string read_4;
                if (!declarations::scalar((*key_field), read_4, operation_failure)) {
                    return false;
                }
                key.variant = std::move(read_4);
            }
        }
        operation_output = std::move(key);
        return true;
    }
    bool ProgramInputsIndex::select_variant(
        const material::InstanceDesc &desc, std::string &variant, diagnostics::Failure &failure) const {
        ProgramKey key;
        if (!select(desc.algorithm, desc.program, desc.params, key, failure)) {
            return false;
        }
        variant = std::move(key.variant);
        return true;
    }
}
