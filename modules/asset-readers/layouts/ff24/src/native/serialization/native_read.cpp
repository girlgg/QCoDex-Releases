#include <qcodex/localization/message.hpp>
#include "native_capture.hpp"
#include "source_state.hpp"
#include "../types.hpp"
#include "../shader_layouts.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <algorithm>
namespace qcodex::asset_readers::ff24::native::serialization {
    bool read_native(Reader &reader,
        const Directory &directory,
        std::size_t ordinal,
        NativeSerialization &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (ordinal >= directory.entries.size()) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.native-read.native_asset_ordinal_out_of_bounds")};
            return false;
        }
        std::set<std::size_t> required;
        // 规划状态先析构，第二遍只捕获当前原始根真正需要的记录；不累计整个目录前缀的写入。
        {
            SourceState planning(reader, directory, stop, true, true);
            planning.native->planning = true;
            if (!planning.initialize(directory, operation_failure)) {
                return false;
            }
            for (std::size_t index = 0; index <= ordinal; ++index) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                planning.native->record = index;
                std::uint64_t entry;
                if (!address(15, directory.table_virtual + index * 16, entry, operation_failure) ||
                    !planning.read_entry(entry, operation_failure) ||
                    !planning.close_scope(directory.entries[index], entry, operation_failure)) {
                    return false;
                }
            }
            std::uint64_t table_entry, header;
            if (!address(15, directory.table_virtual + ordinal * 16 + 8, table_entry, operation_failure) ||
                !planning.value(table_entry, 8, header, operation_failure)) {
                return false;
            }
            required = planning.native->required_records(ordinal, header);
        }
        SourceState source_state(reader, directory, stop, true, true);
        source_state.native->selected_records = std::move(required);
        if (!source_state.initialize(directory, operation_failure)) {
            return false;
        }

        for (std::size_t i = 0; i <= ordinal; ++i) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            source_state.native->record = i;
            std::uint64_t entry;
            if (!address(15, directory.table_virtual + i * 16, entry, operation_failure)) {
                return false;
            }
            if (!source_state.read_entry(entry, operation_failure)) {
                return false;
            }

            if (!source_state.close_scope(directory.entries[i], entry, operation_failure)) {
                return false;
            }
        }
        if (!source_state.close_size(operation_failure)) {
            return false;
        }

        const auto kind = directory.entries[ordinal].kind;
        if (kind >= asset_types.size()) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.native-read.native_type_out_of_bounds")};
            return false;
        }
        std::uint64_t table_entry;
        if (!address(15, directory.table_virtual + ordinal * 16 + 8, table_entry, operation_failure)) {
            return false;
        }
        std::uint64_t at;
        if (!source_state.value(table_entry, 8, at, operation_failure)) {
            return false;
        }
        const auto found = source_state.kinds.find(at);
        if (found == source_state.kinds.end() || found->second != kind) {
            operation_failure =
                unknown(localization::message("message.native-read.native_asset_has_no_matching_load_record"));
            return false;
        }
        const auto size = reader.root_layout(kind).size;
        ByteSpan header;
        if (!source_state.memory(at, size, header, operation_failure)) {
            return false;
        }
        NativeSerialization out;
        out.header.assign(header.begin(), header.end());
        auto capture = std::move(*source_state.native);
        source_state.native.reset();
        std::pair<std::size_t, std::size_t> header_range;
        if (!capture.range(at, size, header_range, operation_failure)) {
            return false;
        }
        out.header_range = std::move(header_range);
        for (std::size_t slot = 0; slot + 8 <= size; slot += 8) {
            std::uint64_t pointer;
            if (!source_state.value(at + slot, 8, pointer, operation_failure)) {
                return false;
            }
            if (const auto range = capture.extent(pointer)) {
                out.payloads.emplace(slot, *range);
            }
        }
        const auto &layouts = reader.shader_layouts();
        const auto &shader_layout = layouts.shader;
        const auto shader =
            [&](std::uint64_t view, std::string label, diagnostics::Failure &operation_failure) -> bool {
            ByteSpan header;
            if (!source_state.memory(view, shader_layout.size, header, operation_failure)) {
                return false;
            }
            NativeShader value;
            value.label = std::move(label);
            value.header.assign(header.begin(), header.end());
            std::uint32_t flags;
            if (!u32(header, shader_layout.at("bytecode_flags"), flags, operation_failure)) {
                return false;
            }
            if (flags & layouts.resident_mask) {
                std::uint32_t length;
                if (!u32(header, shader_layout.count_at("bytecode"), length, operation_failure)) {
                    return false;
                }
                if (length > 64 * 1024 * 1024) {
                    operation_failure = diagnostics::Failure{"invalid_fastfile",
                        localization::message("message.native-read.resident_shader_program_limit_exceeded")};
                    return false;
                }
                if (length) {
                    std::uint64_t pointer;
                    if (!source_state.value(view + shader_layout.at("bytecode"), 8, pointer, operation_failure)) {
                        return false;
                    }
                    std::pair<std::size_t, std::size_t> range;
                    if (!capture.range(pointer, length, range, operation_failure)) {
                        return false;
                    }
                    value.resident = std::move(range);
                } else {
                    value.resident = std::pair<std::size_t, std::size_t>{0, 0};
                }
            }
            out.shaders.push_back(std::move(value));
            return true;
        };
        if (kind >= 15 && kind <= 18) {
            if (!shader(at, "shader", operation_failure)) {
                return false;
            }
        }
        if (kind == 20) {
            const auto &root = layouts.techset;
            const auto &slot = layouts.technique_slot;
            std::uint64_t first;
            if (!source_state.value(at + root.at("mask_0_63"), 8, first, operation_failure)) {
                return false;
            }
            std::uint64_t second;
            if (!source_state.value(at + root.at("mask_64_127"), 8, second, operation_failure)) {
                return false;
            }
            const std::array<std::uint64_t, 2> masks = {first, second};
            const auto count = std::size_t(std::popcount(masks[0]) + std::popcount(masks[1]));
            if (count) {
                std::uint64_t table;
                if (!source_state.value(at + root.at("techniques"), 8, table, operation_failure)) {
                    return false;
                }
                if (ByteSpan validated_bytes;
                    !source_state.memory(table, count * slot.size, validated_bytes, operation_failure)) {
                    return false;
                }
                std::size_t compact = 0;
                for (std::size_t technique_kind = 0; technique_kind < 128; ++technique_kind) {
                    if (masks[technique_kind / 64] & (1ull << (technique_kind % 64))) {
                        std::uint64_t technique;
                        if (!source_state.value(
                                table + compact++ * slot.size + slot.at("record"), 8, technique, operation_failure)) {
                            return false;
                        }
                        if (!technique) {
                            continue;
                        }
                        if (ByteSpan validated_bytes; !source_state.memory(
                                technique, layouts.technique.size, validated_bytes, operation_failure)) {
                            return false;
                        }
                        for (const auto stage : technique_stages) {
                            std::uint64_t target;
                            if (!source_state.value(
                                    technique + layouts.technique.at(stage), 8, target, operation_failure)) {
                                return false;
                            }
                            if (target) {
                                if (!shader(target,
                                        std::format("shaders/technique_{:03}_{}", technique_kind, stage),
                                        operation_failure)) {
                                    return false;
                                }
                            }
                        }
                    }
                }
            }
        }
        auto [blocks, links] = std::move(capture).finish(ordinal, at);
        for (const auto &link : links) {
            if (link.pointer_binding && !link.target) {
                const auto owner = std::ranges::find(blocks, link.source, [](const auto &block) {
                    return block.first;
                });
                const auto record = owner == blocks.end() ? std::optional<std::size_t>{} : owner->second.record;
                operation_failure = {"incomplete_native_reference",
                    std::format(
                        "FF24 native capture has an unresolved internal loader pointer: root ordinal={}, source block={}, record={}, slot={}, value=0x{:016x}",
                        ordinal,
                        link.source,
                        record ? std::to_string(*record) : "global",
                        link.slot,
                        link.loader_value)};
                return false;
            }
        }
        out.blocks = std::move(blocks);
        out.links = std::move(links);
        for (const auto &field : capture.script_string_fields) {
            if (std::ranges::binary_search(out.blocks, field.block, {}, &decltype(out.blocks)::value_type::first)) {
                out.script_string_fields.push_back(field);
            }
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
