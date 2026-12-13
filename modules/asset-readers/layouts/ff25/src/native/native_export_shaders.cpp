#include <qcodex/localization/message.hpp>
// Unknown shader slots retain structural labels.
#include "native_export_files.hpp"
#include <qcodex/io/path.hpp>
#include <bit>
#include <format>
namespace qcodex::asset_readers::ff25::native::original {
    bool shaders(const fastfile::PackageGraph &graph,
        View header,
        std::uint32_t kind,
        ShaderReader &reader,
        std::vector<asset::NativeFile> &files,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph.bytes(header, bytes, operation_failure)) {
            return false;
        }
        const auto array = [&](View parent,
                               std::size_t slot,
                               std::size_t count,
                               std::optional<View> &operation_output,
                               diagnostics::Failure &operation_failure,
                               std::size_t stride = 8) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> value;
            if (!graph.resolve(parent, slot, value, operation_failure)) {
                return false;
            }
            if (value && value->size != count * stride) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.native-export-shaders.native_shader_array_length_mismatch")};
                return false;
            }
            operation_output = std::move(value);
            return true;
        };
        const auto bytecode = [&](View descriptor, const iw_fastfile::RecordLayout &layout, std::string filename) {
            fastfile::ByteSpan wire;
            std::uint32_t size;
            if (!graph.bytes(descriptor, wire, operation_failure) ||
                !fastfile::u32(wire, layout.count_at("bytecode"), size, operation_failure)) {
                return false;
            }
            const auto slot = layout.at("bytecode");
            std::optional<View> target;
            if (!graph.resolve(descriptor, slot, target, operation_failure)) {
                return false;
            }
            return (size && !target) ||
                payload(graph, descriptor, slot, size, std::move(filename), files, operation_failure);
        };
        if (kind == 11) {
            const TechsetLayouts *layouts;
            if (!techset_layouts(graph, header, layouts, operation_failure)) {
                return false;
            }
            const auto &layout = layouts->compute;
            const auto &row = layouts->record_slot;
            std::vector<View> groups;
            for (const auto field : std::span{compute_shader_children}.first(2)) {
                std::optional<View> group;
                if (!graph.resolve(header, layout.at(field), group, operation_failure)) {
                    return false;
                }
                if (group) {
                    groups.push_back(*group);
                }
            }
            std::uint32_t count;
            std::optional<View> table;
            if (!fastfile::u32(bytes, layout.count_at("groups"), count, operation_failure) ||
                !array(header, layout.at("groups"), count, table, operation_failure, row.size)) {
                return false;
            }
            for (std::size_t index = 0; table && index < count; ++index) {
                std::optional<View> group;
                if (!graph.resolve(*table, index * row.size + row.at("field_00"), group, operation_failure)) {
                    return false;
                }
                if (group) {
                    groups.push_back(*group);
                }
            }
            for (std::size_t index = 0; index < groups.size(); ++index) {
                const TechsetLayouts *group_layouts;
                if (!techset_layouts(graph, groups[index], group_layouts, operation_failure)) {
                    return false;
                }
                for (const auto field : compute_group_children) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto slot = group_layouts->compute_group.at(field);
                    std::optional<View> variant;
                    if (!graph.resolve(groups[index], slot, variant, operation_failure)) {
                        return false;
                    }
                    if (variant) {
                        const TechsetLayouts *variant_layouts;
                        if (!techset_layouts(graph, *variant, variant_layouts, operation_failure) ||
                            !bytecode(*variant,
                                variant_layouts->compute_variant,
                                std::format("shaders/compute_{:04}_{}.bin", index, slot))) {
                            return false;
                        }
                    }
                }
            }
        } else if (kind == 12) {
            const TechsetLayouts *layouts;
            if (!techset_layouts(graph, header, layouts, operation_failure) ||
                !bytecode(header, layouts->library, "shader-library.bin")) {
                return false;
            }
            const auto &layout = layouts->library;
            const auto &slot = layouts->record_slot;
            std::uint32_t count;
            std::optional<View> table;
            if (!fastfile::u32(bytes, layout.count_at("candidates"), count, operation_failure) ||
                !array(header, layout.at("candidates"), count, table, operation_failure, slot.size)) {
                return false;
            }
            for (std::size_t index = 0; table && index < count; ++index) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<View> candidate;
                if (!graph.resolve(*table, index * slot.size + slot.at("field_00"), candidate, operation_failure)) {
                    return false;
                }
                if (candidate) {
                    const TechsetLayouts *candidate_layouts;
                    if (!techset_layouts(graph, *candidate, candidate_layouts, operation_failure) ||
                        !bytecode(*candidate,
                            candidate_layouts->library_candidate,
                            std::format("shaders/library_{:04}.bin", index))) {
                        return false;
                    }
                }
            }
        } else if (kind == 13) {
            const TechsetLayouts *layouts;
            TechniqueSetLayout layout;
            if (!techset_layouts(graph, header, layouts, operation_failure) ||
                !technique_set_layout(*layouts, bytes, layout, operation_failure)) {
                return false;
            }
            const auto count = layout.technique_count;
            if (!count) {
                return true;
            }
            std::optional<View> table;
            if (!array(header, layout.references_offset, count, table, operation_failure, layouts->reference.size)) {
                return false;
            }
            if (!table) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.native-export-shaders.techset_technique_array_missing")};
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> technique;
                if (!graph.resolve(*table,
                        i * layouts->reference.size + layouts->reference.at("record"),
                        technique,
                        operation_failure)) {
                    return false;
                }
                if (!technique) {
                    continue;
                }
                const TechsetLayouts *technique_layout;
                if (!techset_layouts(graph, *technique, technique_layout, operation_failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < std::size(technique_shader_stages); ++index) {
                    const auto slot = technique_layout->technique.at(technique_children[index]);
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> descriptor;
                    if (!graph.resolve(*technique, slot, descriptor, operation_failure)) {
                        return false;
                    }
                    if (!descriptor) {
                        continue;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan raw;
                    if (!graph.bytes(*descriptor, raw, operation_failure)) {
                        return false;
                    }
                    const TechsetLayouts *shader_layout;
                    if (!techset_layouts(graph, *descriptor, shader_layout, operation_failure)) {
                        return false;
                    }
                    if (!shader_layout->shader_for_size(raw.size())) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.native-export-shaders.shader_description_record_incomplete")};
                        return false;
                    }
                    ShaderDescriptor input;
                    if (!shader_descriptor(*shader_layout, raw, input, operation_failure)) {
                        return false;
                    }
                    const auto size = input.bytecode_bytes;
                    const auto storage = input.storage;
                    std::optional<std::string> stage;
                    if (index < 2) {
                        stage = technique_shader_stages[index];
                    }
                    const auto label = stage ? *stage : std::format("slot_{:04x}", slot);
                    const auto name = std::format("shaders/technique_{:04}_{}", i, label);
                    if (!size && !storage) {
                        auto data = std::make_shared<Bytes>(raw.begin(), raw.end());
                        std::filesystem::path read_17;
                        if (!io::decode_path(name + ".descriptor.bin", read_17, operation_failure)) {
                            return false;
                        }
                        if (!file(files,
                                std::move(read_17),
                                "shader_descriptor",
                                data,
                                0,
                                data->size(),
                                DescriptorMetadata{stage, slot, 0, 0, true},
                                operation_failure)) {
                            return false;
                        }

                        continue;
                    }
                    if (!storage) {
                        operation_failure = diagnostics::Failure{"missing_stream",
                            qcodex::localization::message(
                                "message.native-export-shaders.shader_description_has_no_program_stream_key")};
                        return false;
                    }
                    const std::array<View, 1> sources{*descriptor};
                    qcodex::asset_readers::ff25::native::ShaderProgram program;
                    if (!reader.program(graph, raw, sources, program, operation_failure)) {
                        return false;
                    }
                    auto data = std::make_shared<Bytes>(std::move(program.bytes));
                    std::filesystem::path read_18;
                    if (!io::decode_path(name + ".bin", read_18, operation_failure)) {
                        return false;
                    }
                    const auto code_offset = shader_layout->shader_wrapper.size;
                    if (!file(files,
                            std::move(read_18),
                            "shader_program",
                            data,
                            0,
                            data->size(),
                            ProgramMetadata{program.source,
                                stage,
                                slot,
                                std::format("{:016x}", storage),
                                program.sha256,
                                code_offset,
                                size,
                                true},
                            operation_failure)) {
                        return false;
                    }

                    std::filesystem::path read_19;
                    if (!io::decode_path(name + ".dxbc", read_19, operation_failure)) {
                        return false;
                    }
                    if (!file(files,
                            std::move(read_19),
                            "shader_container",
                            data,
                            code_offset,
                            size,
                            SubrangeMetadata{"original_subrange", name + ".bin", code_offset},
                            operation_failure)) {
                        return false;
                    }
                }
            }
        }
        if (kind == 11 || kind == 12) {
            const auto end = files.size();
            for (std::size_t i = 0; i < end; ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::span<const std::uint8_t> bytes;
                if (!files[i].data.bytes(bytes, operation_failure)) {
                    return false;
                }
                if (files[i].role != "primary" || bytes.size() < 4 ||
                    !std::equal(bytes.begin(), bytes.begin() + 4, "DXBC")) {
                    continue;
                }
                std::string sha;
                if (!original_dxbc_sha256(bytes, sha, operation_failure, stop)) {
                    return false;
                }
                auto path = files[i].path;
                path.replace_extension(L".dxbc");
                std::string original;
                if (!io::encode_path(files[i].path, original, operation_failure)) {
                    return false;
                }
                const auto data = files[i].data;
                if (!file(files,
                        std::move(path),
                        "shader_container",
                        data.storage,
                        data.offset,
                        data.length,
                        OriginalShaderMetadata{"original_payload", original, sha},
                        operation_failure)) {
                    return false;
                }
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::original
