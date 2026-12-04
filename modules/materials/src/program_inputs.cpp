#include "program_declarations.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/toml/document.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/materials/programs.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

#include <qcodex/serialization/cbor_values.hpp>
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
        bool inputs(const Declaration &j,
            std::string_view provider,
            material::ProviderInputs &operation_output,
            diagnostics::Failure &operation_failure) {
            const Declaration *identity_field;
            if (!declarations::field(j, "identity", identity_field, operation_failure)) {
                return false;
            }
            const auto &identity = (*identity_field);
            material::ProviderInputs result;
            const Declaration *family_field;
            if (!declarations::field(identity, "family", family_field, operation_failure)) {
                return false;
            }
            std::string read_3;
            if (!declarations::scalar((*family_field), read_3, operation_failure)) {
                return false;
            }
            const Declaration *format_version_field;
            if (!declarations::field(identity, "format_version", format_version_field, operation_failure)) {
                return false;
            }
            std::string read_5;
            if (!declarations::scalar((*format_version_field), read_5, operation_failure)) {
                return false;
            }
            const Declaration *adapter_revision_field;
            if (!declarations::field(identity, "adapter_revision", adapter_revision_field, operation_failure)) {
                return false;
            }
            std::string read_7;
            if (!declarations::scalar((*adapter_revision_field), read_7, operation_failure)) {
                return false;
            }
            result.identity = {{std::string(provider), std::move(read_3), std::move(read_5)}, std::move(read_7)};
            const Declaration *format_field;
            if (!declarations::field(j, "format", format_field, operation_failure)) {
                return false;
            }
            std::string read_9;
            if (!declarations::scalar((*format_field), read_9, operation_failure)) {
                return false;
            }
            result.format = std::move(read_9);
            const Declaration *version_field;
            if (!declarations::field(j, "version", version_field, operation_failure)) {
                return false;
            }
            std::int64_t version;
            if (!declarations::scalar((*version_field), version, operation_failure)) {
                return false;
            }
            if (provider.empty() || result.identity.format.family_id.empty() ||
                result.identity.format.format_version.empty() || result.identity.adapter_revision.empty() ||
                result.format.empty() || version <= 0 || version > 0xffffffffll) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.program-inputs.invalid_provider_input_declaration")};
                return false;
            }
            result.version = static_cast<std::uint32_t>(version);
            const Declaration *data_field;
            if (!declarations::field(j, "data", data_field, operation_failure)) {
                return false;
            }
            if (const auto error = glz::write<glz::opts{.format = glz::CBOR}>(*data_field, result.bytes); error) {
                operation_failure = {"material_config_invalid", "Could not encode provider input declaration"};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool read_provider_input_declaration(const Declaration &value,
        std::string_view provider,
        material::ProviderInputs &output,
        diagnostics::Failure &failure) {
        return inputs(value, provider, output, failure);
    }
    struct ProgramInputsIndex::Impl {
        std::string provider;
        std::map<std::string, ProgramDeclaration, std::less<>> declarations;
        std::map<std::string, std::map<ProgramKey, material::ProviderInputs>, std::less<>> mappings;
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

        impl->provider = bundle.provider_id;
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
                    if (v.contains("provider_inputs")) {
                        const Declaration *provider_inputs_field;
                        if (!declarations::field(v, "provider_inputs", provider_inputs_field, operation_failure)) {
                            return false;
                        }
                        material::ProviderInputs read_17;
                        if (!inputs((*provider_inputs_field), bundle.provider_id, read_17, operation_failure)) {
                            return false;
                        }
                        (void)std::move(read_17);
                    }
                }
                if (manifest.contains("provider_inputs")) {
                    const Declaration *provider_inputs_field;
                    if (!declarations::field(manifest, "provider_inputs", provider_inputs_field, operation_failure)) {
                        return false;
                    }
                    material::ProviderInputs read_19;
                    if (!inputs((*provider_inputs_field), bundle.provider_id, read_19, operation_failure)) {
                        return false;
                    }
                    (void)std::move(read_19);
                }
                if (!impl->entries.emplace(key, std::move(entry)).second) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.program-inputs.duplicate_material_program")};
                    return false;
                }
            }
        }
        if (const auto registry = bundle.files.find("native-program-inputs.json"); registry != bundle.files.end()) {
            declarations::InputRegistry registrations;
            if (!declarations::read_input_registry(
                    registry->second, registry->first, registrations, operation_failure)) {
                return false;
            }
            for (const auto &registration : registrations.inputs) {
                const ProgramKey key{registration.algorithm, registration.program, registration.variant};
                const auto entry = impl->entries.find({key.algorithm, key.program, {}});
                if (entry == impl->entries.end()) {
                    operation_failure = {
                        "material_config_invalid", "Native inputs reference an unknown concrete program"};
                    return false;
                }
                if (!key.variant.empty() &&
                    std::ranges::none_of(
                        declaration_array(*entry->second.manifest, "program_variants"), [&](const auto &variant) {
                    return variant.at("key").get_string() == key.variant;
                })) {
                    operation_failure = {
                        "material_config_invalid", "Native inputs reference an unknown concrete variant"};
                    return false;
                }
                const auto resource = bundle.files.find(registration.source);
                if (resource == bundle.files.end() || !registration.source.starts_with("inputs/")) {
                    operation_failure = {"material_config_invalid", "Native input resource is absent"};
                    return false;
                }
                Declaration input_declaration;
                if (!toml::parse_declaration(
                        resource->second, registration.source, input_declaration, operation_failure)) {
                    return false;
                }
                material::ProviderInputs input;
                if (!inputs(input_declaration, bundle.provider_id, input, operation_failure)) {
                    return false;
                }
                if (!impl->mappings[registration.schema].emplace(key, std::move(input)).second) {
                    operation_failure = {"material_config_invalid", "Duplicate concrete native input registration"};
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
    bool ProgramInputsIndex::select_provider_inputs(const material::InstanceDesc &desc,
        material::ProgramInputSelection &operation_output,
        diagnostics::Failure &operation_failure,
        std::string_view input_schema) const {
        qcodex::materials::ProgramKey key_input_value;
        if (!select(desc.algorithm, desc.program, desc.params, key_input_value, operation_failure)) {
            return false;
        }
        auto key = std::move(key_input_value);
        if (input_schema.empty() && desc.source_record) {
            input_schema = desc.source_record->format;
        }
        if (input_schema.empty()) {
            operation_failure = diagnostics::Failure{"material_config_invalid",
                qcodex::localization::message("message.program-inputs.native_material_input_schema_is_required")};
            return false;
        }
        const auto schema = impl->mappings.find(input_schema);
        if (schema == impl->mappings.end()) {
            operation_output = material::ProgramInputSelection{key.variant, {}};
            return true;
        }
        auto mapping = schema->second.find(key);
        if (mapping == schema->second.end()) {
            mapping = schema->second.find({key.algorithm, key.program, {}});
        }
        operation_output = material::ProgramInputSelection{
            key.variant, mapping == schema->second.end() ? std::nullopt : std::optional{mapping->second}};
        return true;
    }
} // namespace qcodex::materials
