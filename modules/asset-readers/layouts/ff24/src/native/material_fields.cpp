#include <charconv>
#include <map>
#include <qcodex/asset_readers/material_declarations.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "material_fields.hpp"
#include "material_programs.hpp"
#include "material_record.hpp"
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
            if (!memory.bytes(*target, header_bytes, header, failure) || !u64(header, 0, key, failure)) {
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
            std::optional<std::size_t> at;
            if (!memory.resolve(slot, 88, at, failure)) {
                return false;
            }
            if (!at) {
                return true;
            }
            ByteSpan header;
            MaterialShaderReference result;
            result.field = std::move(field);
            if (!memory.bytes(*at, 88, header, failure) || !u32(header, 32, result.declared_bytes, failure) ||
                !u64(header, 48, result.data_reference, failure) ||
                !material_name(memory, *at + 8, result.name, failure)) {
                return false;
            }
            result.header.assign(header.begin(), header.end());
            if (result.data_reference >> 63) {
                result.resident_bytes = static_cast<std::uint32_t>(result.data_reference);
                std::optional<std::size_t> resident;
                if (*result.resident_bytes && !memory.resolve(*at + 40, *result.resident_bytes, resident, failure)) {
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
            std::uint32_t selector;
            if (!memory.bytes(at, 120, header, failure) || !u32(header, 16, selector, failure)) {
                return false;
            }
            // 03af53b0 的整个 u32 比较；不是按位测试，也不能跳过 decal 分支。
            const auto target_kind = selector == 0x00800000 ? 131u : 20u;
            if (!material_asset_reference(memory,
                    at + 32,
                    target_kind,
                    target_kind == 131 ? 136 : 48,
                    "Material+0x20",
                    std::format("u32(Material+0x10)=0x{:08x};kind={}", selector, target_kind),
                    result,
                    failure)) {
                return false;
            }
            const auto count = header[27];
            std::optional<std::size_t> images;
            if (count && !memory.resolve(at + 48, std::size_t(count) * 8, images, failure)) {
                return false;
            }
            if (count && !images) {
                result.assets.push_back({"Material+0x30",
                    std::format("u8(Material+0x1b)={}", count),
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
                        *images + index * 8,
                        21,
                        64,
                        std::format("Material+0x30[{}]", index),
                        std::format("u8(Material+0x1b)={};source_slot={}", count, index),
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
            std::uint64_t first_mask, second_mask;
            if (!memory.bytes(at, 48, header, failure) || !u64(header, 24, first_mask, failure) ||
                !u64(header, 32, second_mask, failure)) {
                return false;
            }
            const std::array masks = {first_mask, second_mask};
            const auto count = std::size_t(std::popcount(first_mask) + std::popcount(second_mask));
            std::optional<std::size_t> pointers;
            if (count && !memory.resolve(at + 40, count * 8, pointers, failure)) {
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
                technique.field = std::format("MaterialTechniqueSet+0x28[{}]", compact++);
                std::optional<std::size_t> record;
                if (pointers && !memory.resolve(*pointers + technique.compact_index * 8, 168, record, failure)) {
                    return false;
                }
                if (!record) {
                    technique.diagnostic =
                        pointers ? "Declared technique pointer is null" : "Declared technique pointer array is absent";
                    result.techniques.push_back(std::move(technique));
                    continue;
                }
                ByteSpan fields;
                if (!memory.bytes(*record, 168, fields, failure)) {
                    return false;
                }
                technique.header.assign(fields.begin(), fields.end());
                for (const auto offset : {72u, 80u, 88u, 96u}) {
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
    bool MaterialFields::read(const Memory &memory,
        std::size_t at,
        MaterialSnapshot &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff24::native::ByteSpan h;
        if (!memory.bytes(at, 120, h, operation_failure)) {
            return false;
        }
        std::uint64_t read_3;
        if (!u64(h, 0, read_3, operation_failure)) {
            return false;
        }
        if (read_3 >> 63) {
            std::uint64_t read_1;
            if (!u64(h, 0, read_1, operation_failure)) {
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
        if (!u32(h, 16, read_4, operation_failure)) {
            return false;
        }
        if (read_4 != 0x800000) {
            if (diagnostics::Failure attempt_2_failure; ![&]() -> bool {
                std::optional<std::size_t> read_2;
                if (!memory.resolve_asset(at + 32, 20, 48, read_2, attempt_2_failure)) {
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

        const auto table = [&](std::size_t slot,
                               std::size_t count,
                               std::vector<std::uint16_t> &operation_output,
                               diagnostics::Failure &operation_failure) -> bool {
            Bytes raw;
            if (!material_array(memory, at + slot, count * 2, raw, operation_failure)) {
                return false;
            }
            std::vector<std::uint16_t> values;
            for (std::size_t n = 0; n < count; ++n) {
                values.push_back(std::uint16_t(raw[n * 2]) | (std::uint16_t(raw[n * 2 + 1]) << 8));
            }
            operation_output = std::move(values);
            return true;
        };
        std::vector<MaterialByteArray> values;
        Bytes raw;
        if (!material_array(memory, at + 64, std::size_t(h[28]) * 16, raw, operation_failure)) {
            return false;
        }
        for (std::size_t n = 0; n < h[28]; ++n) {
            values.emplace_back(raw.begin() + n * 16, raw.begin() + (n + 1) * 16);
        }
        std::vector<std::uint16_t> read_5;
        if (!table(40, h[24], read_5, operation_failure)) {
            return false;
        }
        std::vector<std::uint16_t> read_6;
        if (!table(56, h[25], read_6, operation_failure)) {
            return false;
        }
        MaterialSnapshot snapshot;
        snapshot.header = MaterialByteArray(h.begin(), h.end());
        snapshot.techset = std::move(tech);
        snapshot.techset_diagnostic = std::move(diagnostic);
        snapshot.table_28 = std::move(read_5);
        snapshot.table_38 = std::move(read_6);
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

        qcodex::asset_readers::ff24::native::ByteSpan h;
        if (!memory.bytes(at, 48, h, operation_failure)) {
            return false;
        }
        std::uint64_t key;
        if (!u64(h, 0, key, operation_failure)) {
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
        if (!u64(h, 24, read_3, operation_failure)) {
            return false;
        }
        std::uint64_t read_4;
        if (!u64(h, 32, read_4, operation_failure)) {
            return false;
        }
        const std::array masks = {read_3, read_4};
        const auto count = std::popcount(masks[0]) + std::popcount(masks[1]);
        std::optional<std::size_t> pointers;
        if (count) {
            std::optional<std::size_t> value;
            if (!memory.resolve(at + 40, std::size_t(count) * 8, value, operation_failure)) {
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
                if (!memory.resolve(*pointers + (compact++) * 8, 168, value, operation_failure)) {
                    return false;
                }
                t = value;
            }
            if (!t) {
                techniques.push_back(std::nullopt);
                continue;
            }
            qcodex::asset_readers::ff24::native::ByteSpan header;
            if (!memory.bytes(*t, 168, header, operation_failure)) {
                return false;
            }
            std::vector<std::optional<MaterialShader>> shaders;
            for (const auto &[slot, stage] :
                std::array<std::pair<std::size_t, const char *>, 4>{{{72, "vs"}, {80, "hs"}, {88, "ds"}, {96, "ps"}}}) {
                std::optional<std::size_t> shader;
                if (!memory.resolve(*t + slot, 88, shader, operation_failure)) {
                    return false;
                }
                if (!shader) {
                    shaders.push_back(std::nullopt);
                    continue;
                }
                qcodex::asset_readers::ff24::native::ByteSpan sh;
                if (!memory.bytes(*shader, 88, sh, operation_failure)) {
                    return false;
                }
                const bool retain = (kind == 0 || kind == 24) && (slot == 72 || slot == 96);
                ShaderRead program{std::nullopt,
                    ShaderDiagnostic{"not_requested",
                        localization::render(
                            localization::message("message.material-fields.offline_shader_identity_not_requested"),
                            "en")}};
                if (programs && !programs->read(memory, *shader, retain, program, operation_failure)) {
                    return false;
                }
                std::optional<std::string> shader_name;
                if (!material_name(memory, *shader + 8, shader_name, operation_failure)) {
                    return false;
                }
                shaders.emplace_back(MaterialShader{
                    stage, MaterialByteArray(sh.begin(), sh.end()), std::move(shader_name), std::move(program)});
            }
            Bytes read_5;
            if (!material_array(
                    memory, *t + 24, std::size_t(header[117]) * header[15] * 16, read_5, operation_failure, true)) {
                return false;
            }
            Bytes read_6;
            if (!material_array(memory, *t + 64, 10, read_6, operation_failure, true)) {
                return false;
            }
            Bytes read_7;
            if (!material_array(memory, *t + 120, std::size_t(header[117]) * 5, read_7, operation_failure, true)) {
                return false;
            }
            Bytes read_8;
            if (!material_array(memory, *t + 152, std::size_t(header[109]) * 8, read_8, operation_failure, true)) {
                return false;
            }
            techniques.emplace_back(MaterialTechnique{kind,
                MaterialByteArray(header.begin(), header.end()),
                MaterialByteArray(std::move(read_5)),
                MaterialByteArray(std::move(read_6)),
                MaterialByteArray(std::move(read_7)),
                MaterialByteArray(std::move(read_8)),
                std::move(shaders)});
        }
        MaterialTechset value{std::format("{:016x}", key & 0x7fffffffffffffff),
            MaterialByteArray(h.begin(), h.end()),
            std::move(techniques),
            {}};
        operation_output = std::move(value);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
