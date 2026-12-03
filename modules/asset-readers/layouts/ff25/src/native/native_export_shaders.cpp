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
                               diagnostics::Failure &operation_failure) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> value;
            if (!graph.resolve(parent, slot, value, operation_failure)) {
                return false;
            }
            if (value && value->size != count * 8) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.native-export-shaders.native_shader_array_length_mismatch")};
                return false;
            }
            operation_output = std::move(value);
            return true;
        };
        if (kind == 11) {
            std::vector<View> groups;
            for (const auto slot : {16u, 24u}) {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
                if (!graph.resolve(header, slot, read_1, operation_failure)) {
                    return false;
                }
                if (const auto group = std::move(read_1)) {
                    groups.push_back(*group);
                }
            }
            std::uint32_t read_3;
            if (!fastfile::u32(bytes, 12, read_3, operation_failure)) {
                return false;
            }
            std::optional<View> read_4;
            if (!array(header, 32, read_3, read_4, operation_failure)) {
                return false;
            }
            if (const auto table = std::move(read_4)) {
                for (std::size_t i = 0; i < table->size / 8; ++i) {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_2;
                    if (!graph.resolve(*table, i * 8, read_2, operation_failure)) {
                        return false;
                    }
                    if (const auto group = std::move(read_2)) {
                        groups.push_back(*group);
                    }
                }
            }

            for (std::size_t i = 0; i < groups.size(); ++i) {
                for (const auto slot : {0u, 8u, 16u}) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_8;
                    if (!graph.resolve(groups[i], slot, read_8, operation_failure)) {
                        return false;
                    }
                    if (const auto value = std::move(read_8)) {
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_5;
                        if (!graph.bytes(*value, read_5, operation_failure)) {
                            return false;
                        }
                        std::uint32_t size;
                        if (!fastfile::u32(std::move(read_5), 32, size, operation_failure)) {
                            return false;
                        }
                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_6;
                        if (!graph.resolve(*value, 24, read_6, operation_failure)) {
                            return false;
                        }
                        bool condition_read_7 = static_cast<bool>(std::move(read_6));
                        if (!condition_read_7) {
                            condition_read_7 = static_cast<bool>(!size);
                        }
                        if (condition_read_7) {
                            if (!payload(graph,
                                    *value,
                                    24,
                                    size,
                                    std::format("shaders/compute_{:04}_{}.bin", i, slot),
                                    files,
                                    operation_failure)) {
                                return false;
                            }
                        }
                    }
                }
            }
        } else if (kind == 12) {
            std::uint32_t size;
            if (!fastfile::u32(bytes, 24, size, operation_failure)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_9;
            if (!graph.resolve(header, 16, read_9, operation_failure)) {
                return false;
            }
            bool condition_read_10 = static_cast<bool>(std::move(read_9));
            if (!condition_read_10) {
                condition_read_10 = static_cast<bool>(!size);
            }
            if (condition_read_10) {
                if (!payload(graph, header, 16, size, "shader-library.bin", files, operation_failure)) {
                    return false;
                }
            }

            std::uint32_t read_15;
            if (!fastfile::u32(bytes, 56, read_15, operation_failure)) {
                return false;
            }
            std::optional<View> read_16;
            if (!array(header, 48, read_15, read_16, operation_failure)) {
                return false;
            }
            if (const auto table = std::move(read_16)) {
                for (std::size_t i = 0; i < table->size / 8; ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_14;
                    if (!graph.resolve(*table, i * 8, read_14, operation_failure)) {
                        return false;
                    }
                    if (const auto row = std::move(read_14)) {
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_11;
                        if (!graph.bytes(*row, read_11, operation_failure)) {
                            return false;
                        }
                        std::uint32_t size;
                        if (!fastfile::u32(std::move(read_11), 24, size, operation_failure)) {
                            return false;
                        }
                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_12;
                        if (!graph.resolve(*row, 16, read_12, operation_failure)) {
                            return false;
                        }
                        bool condition_read_13 = static_cast<bool>(std::move(read_12));
                        if (!condition_read_13) {
                            condition_read_13 = static_cast<bool>(!size);
                        }
                        if (condition_read_13) {
                            if (!payload(graph,
                                    *row,
                                    16,
                                    size,
                                    std::format("shaders/library_{:04}.bin", i),
                                    files,
                                    operation_failure)) {
                                return false;
                            }
                        }
                    }
                }
            }

        } else if (kind == 13) {
            qcodex::asset_readers::ff25::native::TechniqueSetLayout layout;
            if (!technique_set_layout(bytes, layout, operation_failure)) {
                return false;
            }
            const auto count = layout.technique_count;
            if (!count) {
                return true;
            }
            std::optional<View> table;
            if (!array(header, layout.references_offset, count, table, operation_failure)) {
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
                if (!graph.resolve(*table, i * 8, technique, operation_failure)) {
                    return false;
                }
                if (!technique) {
                    continue;
                }
                for (std::size_t slot = 0x38; slot < 0x60; slot += 8) {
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
                    if (raw.size() != 104 && raw.size() != 112) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.native-export-shaders.shader_description_record_incomplete")};
                        return false;
                    }
                    const auto h = raw;
                    std::uint32_t size;
                    if (!fastfile::u32(h, 0x2c, size, operation_failure)) {
                        return false;
                    }
                    std::uint64_t storage;
                    if (!fastfile::u64(h, 0x20, storage, operation_failure)) {
                        return false;
                    }
                    const auto stage = slot == 0x38 ? std::optional<std::string>("vs")
                        : slot == 0x40              ? std::optional<std::string>("ps")
                                                    : std::nullopt;
                    const auto label = slot == 0x38 ? "vs" : slot == 0x40 ? "ps" : std::format("slot_{:04x}", slot);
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
                    if (!reader.program(graph, h, sources, program, operation_failure)) {
                        return false;
                    }
                    auto data = std::make_shared<Bytes>(std::move(program.bytes));
                    std::filesystem::path read_18;
                    if (!io::decode_path(name + ".bin", read_18, operation_failure)) {
                        return false;
                    }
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
                                24,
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
                            24,
                            size,
                            SubrangeMetadata{"original_subrange", name + ".bin", 24},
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
