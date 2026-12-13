#include <charconv>
#include <map>
#include <qcodex/asset_readers/material_declarations.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "material_fields.hpp"
#include "material_programs.hpp"
#include "material_record.hpp"
#include "shader_layouts.hpp"
#include "../catalog/dependencies.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>
namespace qcodex::asset_readers::ff24::native {
    namespace {
        using Memory = serialization::Memory;
        bool material_asset_reference(const Memory &memory,
            std::size_t slot,
            std::uint32_t kind,
            std::size_t header_bytes,
            std::string field,
            std::string condition,
            MaterialReferences &output,
            diagnostics::Failure &failure) {
            std::optional<std::size_t> target;
            if (!memory.resolve_asset(slot, kind, header_bytes, target, failure)) {
                return false;
            }
            if (!target) {
                return true;
            }
            ByteSpan header;
            std::uint64_t key;
            if (!memory.bytes(*target, header_bytes, header, failure) ||
                !u64(header, memory.root_layout(kind).key_offset.value_or(0), key, failure)) {
                return false;
            }
            output.assets.push_back({std::move(field), std::move(condition), {}, kind, key, target});
            return true;
        }
        bool material_shader_reference(const Memory &memory,
            std::size_t slot,
            std::string field,
            std::vector<MaterialShaderReference> &output,
            diagnostics::Failure &failure) {
            const auto &layouts = memory.shader_layouts();
            const auto &layout = layouts.shader;
            const auto &coordinates = layouts.shader_coordinates;
            std::optional<std::size_t> at;
            if (!memory.resolve(slot, layout.size, at, failure)) {
                return false;
            }
            if (!at) {
                return true;
            }
            ByteSpan header;
            MaterialShaderReference result;
            result.field = std::move(field);
            if (!memory.bytes(*at, layout.size, header, failure) ||
                !u32(header, coordinates.declared, result.declared_bytes, failure) ||
                !u64(header, coordinates.stream_key, result.data_reference, failure) ||
                !material_name(memory, *at + layout.at("name"), result.name, failure)) {
                return false;
            }
            result.header.assign(header.begin(), header.end());
            std::uint32_t flags;
            if (!u32(header, layout.at("bytecode_flags"), flags, failure)) {
                return false;
            }
            if (flags & layouts.resident_mask) {
                std::uint32_t length;
                if (!u32(header, layout.count_at("bytecode"), length, failure)) {
                    return false;
                }
                result.resident_bytes = length;
                std::optional<std::size_t> resident;
                if (*result.resident_bytes &&
                    !memory.resolve(*at + layout.at("bytecode"), *result.resident_bytes, resident, failure)) {
                    return false;
                }
                result.resident_present = !*result.resident_bytes || resident.has_value();
            }
            output.push_back(std::move(result));
            return true;
        }
    } // namespace
    bool material_references(const Memory &memory,
        std::size_t at,
        std::uint32_t kind,
        MaterialReferences &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        MaterialReferences result;
        ByteSpan header;
        if (kind == 11) {
            const auto &layout = memory.material_layout();
            const auto &root = layout.root;
            const auto selector_field = root.at("technique_selector");
            const auto technique_field = root.at("technique");
            const auto image_field = root.at("images");
            const auto image_count = root.count_at("images");
            std::uint32_t selector;
            if (!memory.bytes(at, root.size, header, failure) || !u32(header, selector_field, selector, failure)) {
                return false;
            }
            // 03af53b0 的整个 u32 比较；不是按位测试，也不能跳过 decal 分支。
            const auto target_kind = selector == layout.decal_selector ? 131u : 20u;
            if (!material_asset_reference(memory,
                    at + technique_field,
                    target_kind,
                    memory.root_layout(target_kind).size,
                    std::format("Material+0x{:x}", technique_field),
                    std::format("u32(Material+0x{:x})=0x{:08x};kind={}", selector_field, selector, target_kind),
                    result,
                    failure)) {
                return false;
            }
            const auto count = header[image_count];
            std::optional<std::size_t> images;
            if (count && !memory.resolve(at + image_field, std::size_t(count) * layout.image.size, images, failure)) {
                return false;
            }
            if (count && !images) {
                result.assets.push_back({std::format("Material+0x{:x}", image_field),
                    std::format("u8(Material+0x{:x})={}", image_count, count),
                    "Declared image array is absent",
                    21,
                    {},
                    {}});
            }
            for (std::size_t index = 0; images && index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!material_asset_reference(memory,
                        *images + index * layout.image.size + layout.image.at("asset"),
                        21,
                        memory.root_layout(21).size,
                        std::format("Material+0x{:x}[{}]", image_field, index),
                        std::format("u8(Material+0x{:x})={};source_slot={}", image_count, count, index),
                        result,
                        failure)) {
                    return false;
                }
            }
        } else if (kind == 131) {
            if (!memory.bytes(at, 136, header, failure)) {
                return false;
            }
            // 03ae9bd5：六个独立 typed21 指针，不为其原槽猜贴图语义。
            for (std::size_t index = 0; index < 6; ++index) {
                if (!material_asset_reference(memory,
                        at + 8 + index * 8,
                        21,
                        64,
                        std::format("DecalVolumeMaterial+0x8[{}]", index),
                        "fixed_count=6",
                        result,
                        failure)) {
                    return false;
                }
            }
        } else if (kind == 20) {
            const auto &layouts = memory.shader_layouts();
            const auto &root = layouts.techset;
            const auto &slot = layouts.technique_slot;
            const auto table = root.at("techniques");
            std::uint64_t first_mask, second_mask;
            if (!memory.bytes(at, root.size, header, failure) ||
                !u64(header, root.at("mask_0_63"), first_mask, failure) ||
                !u64(header, root.at("mask_64_127"), second_mask, failure)) {
                return false;
            }
            const std::array masks = {first_mask, second_mask};
            const auto count = std::size_t(std::popcount(first_mask) + std::popcount(second_mask));
            std::optional<std::size_t> pointers;
            if (count && !memory.resolve(at + table, count * slot.size, pointers, failure)) {
                return false;
            }
            std::uint32_t compact = 0;
            for (std::uint32_t bit = 0; bit < 128; ++bit) {
                if (!(masks[bit / 64] & (std::uint64_t(1) << (bit % 64)))) {
                    continue;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                MaterialTechniqueReference technique;
                technique.mask_bit = bit;
                technique.compact_index = compact;
                technique.field = std::format("MaterialTechniqueSet+0x{:x}[{}]", table, compact++);
                std::optional<std::size_t> record;
                if (pointers &&
                    !memory.resolve(*pointers + technique.compact_index * slot.size + slot.at("record"),
                        layouts.technique.size,
                        record,
                        failure)) {
                    return false;
                }
                if (!record) {
                    technique.diagnostic =
                        pointers ? "Declared technique pointer is null" : "Declared technique pointer array is absent";
                    result.techniques.push_back(std::move(technique));
                    continue;
                }
                ByteSpan fields;
                if (!memory.bytes(*record, layouts.technique.size, fields, failure)) {
                    return false;
                }
                technique.header.assign(fields.begin(), fields.end());
                for (const auto stage : technique_stages) {
                    const auto offset = layouts.technique.at(stage);
                    if (!material_shader_reference(memory,
                            *record + offset,
                            std::format("MaterialTechnique+0x{:x}", offset),
                            technique.shaders,
                            failure)) {
                        return false;
                    }
                }
                result.techniques.push_back(std::move(technique));
            }
        } else {
            failure = {"unsupported_asset", "FF24 material declaration reader received an unrelated asset kind"};
            return false;
        }
        output = std::move(result);
        return true;
    }
    struct MaterialStageProgram {
        std::uint32_t kind = 0;
        std::string vs, ps;
    };

    struct MaterialProgramDeclaration {
        std::vector<MaterialStageProgram> stages;
        std::vector<std::string> keys;
    };


    namespace {
        /// @brief 以材质头的原生键查找已核验的阶段程序，保留当前 technique 及其全部输入。
        void assign_material_programs(MaterialSnapshot &material) {
            if (material.header.size() < sizeof(std::uint64_t) || !material.techset) {
                return;
            }
            struct ProgramIndex {
                std::vector<MaterialProgramDeclaration> declarations;
                std::map<std::uint64_t, std::size_t> materials;
            };
            static const auto index = [] {
                ProgramIndex routes;
                const auto &files = asset_readers::material_declarations().files;
                const auto found = files.find("ff24-material-programs.json");
                if (found == files.end() || glz::read_json(routes.declarations, found->second)) {
                    diagnostics::fatal("Invalid FF24 native material program declarations");
                }
                for (std::size_t i = 0; i < routes.declarations.size(); ++i) {
                    for (const auto &text : routes.declarations[i].keys) {
                        std::uint64_t key = 0;
                        const auto end = text.data() + text.size();
                        const auto parsed = std::from_chars(text.data(), end, key, 16);
                        if (text.size() != 16 || parsed.ec != std::errc{} || parsed.ptr != end || !key ||
                            !routes.materials.emplace(key, i).second) {
                            diagnostics::fatal("Invalid or duplicate FF24 native material program key");
                        }
                    }
                }
                return routes;
            }();
            std::uint64_t key = 0;
            for (std::size_t i = 0; i < sizeof(key); ++i) {
                key |= static_cast<std::uint64_t>(material.header[i]) << (8 * i);
            }
            const auto route = index.materials.find(key);
            if (route == index.materials.end()) {
                assign_verified_world_programs(*material.techset);
                return;
            }
            const auto &stages = index.declarations[route->second].stages;
            for (auto &technique : material.techset->techniques) {
                if (technique) {
                    const auto stage = std::ranges::find(stages, technique->kind, &MaterialStageProgram::kind);
                    if (stage != stages.end()) {
                        technique->program_vertex = stage->vs;
                        technique->program_pixel = stage->ps;
                    }
                }
            }
        }
    }

    bool retain_material_snapshot(
        const MaterialSnapshot &value, asset::ProviderPayload &output, diagnostics::Failure &failure) {
        Bytes encoded;
        if (const auto error = glz::write_cbor(value, encoded)) {
            failure = {"invalid_content", glz::format_error(error, encoded)};
            return false;
        }
        output = {"native", "ff24.material-fields", 1, std::move(encoded)};
        return true;
    }
    bool read_material_snapshot(
        const asset::ProviderPayload &payload, MaterialSnapshot &output, diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff24.material-fields" || payload.version != 1) {
            failure = {"invalid_content", "Invalid native FF24 material snapshot format"};
            return false;
        }
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        MaterialSnapshot candidate;
        const auto error = glz::read<options>(candidate, payload.bytes);
        if (error) {
            failure = {"invalid_content", glz::format_error(error, payload.bytes)};
            return false;
        }
        if (error.count != payload.bytes.size()) {
            failure = {"invalid_content", "Trailing bytes in native FF24 material snapshot"};
            return false;
        }
        assign_material_programs(candidate);
        output = std::move(candidate);
        return true;
    }
    bool MaterialImageEvidence::dimensions(std::array<std::uint16_t, 4> &output, diagnostics::Failure &failure) const {
        const auto &layout = coordinates();
        const std::array offsets{layout.width, layout.height, layout.depth, layout.array_layers};
        std::array<std::uint16_t, 4> values{};
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            const auto at = offsets[i];
            if (at > header.size() || header.size() - at < 2) {
                failure = {"invalid_fastfile", "Truncated IW FF24 image dimensions"};
                return false;
            }
            values[i] = std::uint16_t(header[at]) | (std::uint16_t(header[at + 1]) << 8);
        }
        output = values;
        return true;
    }

    bool MaterialSnapshot::has_header() const {
        const auto &layout = coordinates();
        return header.size() == layout.root_size && layout.descriptor_index <= header.size() &&
            sizeof(std::uint32_t) <= header.size() - layout.descriptor_index &&
            std::ranges::all_of(layout.counts, [&](std::size_t offset) {
            return offset < header.size();
        });
    }

    bool MaterialTechnique::has_header() const {
        const auto &layout = coordinates();
        return header.size() == layout.size && layout.raster <= header.size() && header.size() - layout.raster >= 8 &&
            layout.blend <= header.size() && header.size() - layout.blend >= 8 &&
            std::ranges::all_of(layout.argument_counts, [&](const auto at) {
            return at < header.size();
        });
    }
    bool MaterialSnapshot::descriptor_word(std::uint32_t &output, diagnostics::Failure &failure) const {
        return u32(header, coordinates().descriptor_index, output, failure);
    }

    bool MaterialFields::read(const Memory &memory,
        std::size_t at,
        MaterialSnapshot &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &layout = memory.material_layout();
        const auto &root = layout.root;
        ByteSpan h;
        if (!memory.bytes(at, root.size, h, operation_failure)) {
            return false;
        }
        std::uint64_t read_3;
        if (!u64(h, root.at("registered_asset_key"), read_3, operation_failure)) {
            return false;
        }
        if (read_3 >> 63) {
            std::uint64_t read_1;
            if (!u64(h, root.at("registered_asset_key"), read_1, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord external_input_value;
            if (!this->dependencies.resolve(11, read_1, external_input_value, operation_failure)) {
                return false;
            }
            auto external = std::move(external_input_value);
            MaterialSnapshot read_2;
            if (!read(external.source->records, external.header, read_2, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        }

        std::optional<MaterialTechset> tech;
        std::optional<ShaderDiagnostic> diagnostic;
        std::uint32_t read_4;
        if (!u32(h, root.at("technique_selector"), read_4, operation_failure)) {
            return false;
        }
        if (read_4 != layout.decal_selector) {
            if (diagnostics::Failure attempt_2_failure; ![&]() -> bool {
                std::optional<std::size_t> read_2;
                if (!memory.resolve_asset(
                        at + root.at("technique"), 20, memory.root_layout(20).size, read_2, attempt_2_failure)) {
                    return false;
                }
                if (const auto t = std::move(read_2)) {
                    MaterialTechset read_1;
                    if (!techset(memory, *t, read_1, attempt_2_failure)) {
                        return false;
                    }
                    tech = std::move(read_1);
                }
                return true;
            }()) {
                const auto &e = attempt_2_failure;
                if (e.code != "ambiguous_dependency" && e.code != "semantic_unknown" &&
                    e.code != "missing_dependency" && e.code != "dependency_index_pending" &&
                    e.code != "dependency_index_incomplete" && e.code != "dependency_index_stale") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                diagnostic = ShaderDiagnostic{e.code, localization::render(e.message, "en")};
            }
        }

        std::vector<MaterialByteArray> values;
        Bytes raw;
        const auto value_count = h[root.count_at("values")];
        const auto &value_field = layout.value.fields.find("value")->second;
        if (!material_array(
                memory, at + root.at("values"), std::size_t(value_count) * layout.value.size, raw, operation_failure)) {
            return false;
        }
        for (std::size_t n = 0; n < value_count; ++n) {
            const auto value = ByteSpan(raw).subspan(n * layout.value.size + value_field.offset, value_field.width);
            values.emplace_back(value.begin(), value.end());
        }
        std::vector<std::uint16_t> read_5;
        Bytes binding_bytes;
        const auto bindings = h[root.count_at("image_bindings")];
        if (!material_array(memory,
                at + root.at("image_bindings"),
                std::size_t(bindings) * layout.image_binding.size,
                binding_bytes,
                operation_failure)) {
            return false;
        }
        read_5.reserve(bindings);
        for (std::size_t n = 0; n < bindings; ++n) {
            const auto offset = n * layout.image_binding.size;
            const auto key = binding_bytes[offset + layout.image_binding.at("binding_key")];
            const auto slot = binding_bytes[offset + layout.image_binding.at("image_slot_index")];
            read_5.push_back(std::uint16_t(key) | (std::uint16_t(slot) << 8));
        }
        const auto index_count = h[root.count_at("constant_indices")];
        Bytes index_bytes;
        if (!material_array(memory,
                at + root.at("constant_indices"),
                std::size_t(index_count) * layout.constant_index.size,
                index_bytes,
                operation_failure)) {
            return false;
        }
        const auto index_at = layout.constant_index.at("index");
        std::vector<std::uint16_t> indices;
        indices.reserve(index_count);
        for (std::size_t n = 0; n < index_count; ++n) {
            const auto offset = n * layout.constant_index.size + index_at;
            indices.push_back(std::uint16_t(index_bytes[offset]) | (std::uint16_t(index_bytes[offset + 1]) << 8));
        }
        MaterialSnapshot snapshot;
        snapshot.header = MaterialByteArray(h.begin(), h.end());
        if (layout.coordinates != MaterialSnapshot::legacy_coordinates) {
            snapshot.source_layout = layout.coordinates;
        }
        snapshot.techset = std::move(tech);
        snapshot.techset_diagnostic = std::move(diagnostic);
        snapshot.table_28 = std::move(read_5);
        snapshot.table_38 = std::move(indices);
        snapshot.values = std::move(values);
        assign_material_programs(snapshot);
        operation_output = std::move(snapshot);
        return true;
    }
    bool MaterialFields::techset(const Memory &memory,
        std::size_t at,
        MaterialTechset &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &layouts = memory.shader_layouts();
        const auto &root = layouts.techset;
        const auto &technique_layout = layouts.technique;
        const auto &slot = layouts.technique_slot;
        qcodex::asset_readers::ff24::native::ByteSpan h;
        if (!memory.bytes(at, root.size, h, operation_failure)) {
            return false;
        }
        std::uint64_t key;
        if (!u64(h, root.at("registered_asset_key"), key, operation_failure)) {
            return false;
        }
        if (key >> 63) {
            catalog_detail::ResolvedRecord external;
            if (!this->dependencies.resolve(20, key, external, operation_failure)) {
                return false;
            }
            return techset(external.source->records, external.header, operation_output, operation_failure);
        }
        std::uint64_t read_3;
        if (!u64(h, root.at("mask_0_63"), read_3, operation_failure)) {
            return false;
        }
        std::uint64_t read_4;
        if (!u64(h, root.at("mask_64_127"), read_4, operation_failure)) {
            return false;
        }
        const std::array masks = {read_3, read_4};
        const auto count = std::popcount(masks[0]) + std::popcount(masks[1]);
        std::optional<std::size_t> pointers;
        if (count) {
            std::optional<std::size_t> value;
            if (!memory.resolve(at + root.at("techniques"), std::size_t(count) * slot.size, value, operation_failure)) {
                return false;
            }
            pointers = value;
        }
        std::vector<std::optional<MaterialTechnique>> techniques;
        std::size_t compact = 0;
        for (std::uint32_t kind = 0; kind < 128; ++kind) {
            if (!(masks[kind / 64] & (std::uint64_t(1) << (kind % 64)))) {
                continue;
            }
            std::optional<std::size_t> t;
            if (pointers) {
                std::optional<std::size_t> value;
                if (!memory.resolve(*pointers + (compact++) * slot.size + slot.at("record"),
                        technique_layout.size,
                        value,
                        operation_failure)) {
                    return false;
                }
                t = value;
            }
            if (!t) {
                techniques.push_back(std::nullopt);
                continue;
            }
            qcodex::asset_readers::ff24::native::ByteSpan header;
            if (!memory.bytes(*t, technique_layout.size, header, operation_failure)) {
                return false;
            }
            std::vector<std::optional<MaterialShader>> shaders;
            for (const auto stage : technique_stages) {
                const auto offset = technique_layout.at(stage);
                std::optional<std::size_t> shader;
                if (!memory.resolve(*t + offset, layouts.shader.size, shader, operation_failure)) {
                    return false;
                }
                if (!shader) {
                    shaders.push_back(std::nullopt);
                    continue;
                }
                qcodex::asset_readers::ff24::native::ByteSpan sh;
                if (!memory.bytes(*shader, layouts.shader.size, sh, operation_failure)) {
                    return false;
                }
                const bool retain = (kind == 0 || kind == 24) && (stage == "vs" || stage == "ps");
                ShaderRead program{std::nullopt,
                    ShaderDiagnostic{"not_requested",
                        localization::render(
                            localization::message("message.material-fields.offline_shader_identity_not_requested"),
                            "en")}};
                if (programs && !programs->read(memory, *shader, retain, program, operation_failure)) {
                    return false;
                }
                std::optional<std::string> shader_name;
                if (!material_name(memory, *shader + layouts.shader.at("name"), shader_name, operation_failure)) {
                    return false;
                }
                MaterialShader value{std::string(stage),
                    MaterialByteArray(sh.begin(), sh.end()),
                    std::move(shader_name),
                    std::move(program)};
                if (layouts.shader_coordinates != legacy_shader_coordinates) {
                    value.source_layout = layouts.shader_coordinates;
                }
                shaders.emplace_back(std::move(value));
            }
            std::array<Bytes, std::size(technique_arrays)> arrays;
            for (std::size_t index = 0; index < arrays.size(); ++index) {
                const auto field = technique_arrays[index];
                auto count = field == "pipeline_defaults" ? std::size_t(1)
                                                          : std::size_t(header[technique_layout.count_at(field)]);
                if (field == "pipeline_entries") {
                    count *= header[technique_layout.at("pipeline_variant_columns")];
                }
                if (!material_array(memory,
                        *t + technique_layout.at(field),
                        count * layouts.technique_rows[index].size,
                        arrays[index],
                        operation_failure,
                        true)) {
                    return false;
                }
            }
            MaterialTechnique value{kind,
                MaterialByteArray(header.begin(), header.end()),
                MaterialByteArray(std::move(arrays[0])),
                MaterialByteArray(std::move(arrays[1])),
                MaterialByteArray(std::move(arrays[2])),
                MaterialByteArray(std::move(arrays[3])),
                std::move(shaders)};
            if (layouts.technique_coordinates != legacy_technique_coordinates) {
                value.source_layout = layouts.technique_coordinates;
            }
            techniques.emplace_back(std::move(value));
        }
        MaterialTechset value{std::format("{:016x}", key & 0x7fffffffffffffff),
            MaterialByteArray(h.begin(), h.end()),
            std::move(techniques),
            {}};
        const TechSetCoordinates coordinates{root.size, root.at("mask_0_63")};
        if (coordinates != legacy_techset_coordinates) {
            value.source_layout = coordinates;
        }
        operation_output = std::move(value);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
