#include "animation_references.hpp"
#include "model_geometry.hpp"
#include "serialization/structured_layouts.hpp"
#include "types.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>

namespace qcodex::asset_readers::ff24::native {
    namespace {
        /** @brief 保留本次原生行坐标与分支，在 Memory 中核验 typed 目标后才发布引用。 */
        struct References {
            const serialization::Memory &memory;
            std::vector<AnimationReference> values;
            std::stop_token stop;

            bool add(std::size_t slot,
                std::uint32_t kind,
                std::string field,
                ByteSpan row,
                std::string condition,
                diagnostics::Failure &failure) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &type = memory.root_layout(kind);
                std::optional<std::size_t> target;
                if (!memory.resolve_asset(slot, kind, type.size, target, failure)) {
                    return false;
                }
                if (!target) {
                    return true;
                }
                ByteSpan target_header;
                if (!memory.bytes(*target, type.size, target_header, failure)) {
                    return false;
                }
                std::uint64_t key = type.fixed_key.value_or(0);
                if (type.key_offset && !u64(target_header, *type.key_offset, key, failure)) {
                    return false;
                }
                values.push_back(
                    {std::move(field), kind, key, *target, std::move(condition), Bytes(row.begin(), row.end()), true});
                return true;
            }

            bool fixed(std::size_t first,
                std::size_t count,
                std::uint32_t kind,
                std::string_view field,
                std::string_view condition,
                diagnostics::Failure &failure) {
                ByteSpan rows;
                if (!memory.bytes(first, count * 8, rows, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    if (!add(first + index * 8,
                            kind,
                            std::format("{}[{}]", field, index),
                            rows.subspan(index * 8, 8),
                            std::string(condition),
                            failure)) {
                        return false;
                    }
                }
                return true;
            }

            bool slots(std::size_t slot,
                std::size_t count,
                std::uint32_t kind,
                std::string_view field,
                std::string_view condition,
                diagnostics::Failure &failure) {
                std::optional<std::size_t> rows;
                if (!memory.resolve(slot, count * 8, rows, failure)) {
                    return false;
                }
                return !rows || fixed(*rows, count, kind, field, condition, failure);
            }

            /** @brief 依照布局读取每个 typed 槽，同时保存整行中的原始选择字段。 */
            bool configured_slots(std::size_t header,
                ByteSpan parent,
                const serialization::StructuredField &field,
                std::string_view label,
                std::string_view condition,
                diagnostics::Failure &failure) {
                std::size_t count;
                if (field.fixed_count) {
                    count = *field.fixed_count;
                } else {
                    if (field.count_offset > parent.size() || field.count_width > parent.size() - field.count_offset) {
                        failure = {"invalid_content", "FF24 animation reference count exceeds its record"};
                        return false;
                    }
                    count = iw_fastfile::data_word(parent.subspan(field.count_offset, field.count_width));
                }
                std::optional<std::size_t> first = header + field.offset;
                if (field.action == serialization::StructuredAction::array &&
                    !memory.resolve(*first, count * field.stride, first, failure)) {
                    return false;
                }
                const auto &slot = field.element->fields.front();
                for (std::size_t index = 0; first && index < count; ++index) {
                    const auto at = *first + index * field.stride;
                    ByteSpan row;
                    if (!memory.bytes(at, field.stride, row, failure) ||
                        !add(at + slot.offset,
                            slot.kind,
                            std::format("{}[{}]", label, index),
                            row,
                            std::string(condition),
                            failure)) {
                        return false;
                    }
                }
                return true;
            }

            bool suit(std::size_t header, diagnostics::Failure &failure) {
                const auto &record = *memory.root_layout(87).structured;
                const auto &groups = *record.child("groups");
                const auto count = *groups.fixed_count;
                const auto &animations = *groups.element->child("animations");
                const auto &gestures = *groups.element->child("gestures");
                const auto &motion = *groups.element->child("cinematicmotion");
                std::optional<std::size_t> rows;
                if (!memory.resolve(header + groups.offset, count * groups.stride, rows, failure)) {
                    return false;
                }
                for (std::size_t group = 0; rows && group < count; ++group) {
                    const auto row_at = *rows + group * groups.stride;
                    const auto label = std::format("header+{}[{}]", groups.offset, group);
                    ByteSpan row;
                    if (!memory.bytes(row_at, groups.stride, row, failure) ||
                        !configured_slots(row_at,
                            row,
                            animations,
                            label + ".animations",
                            "suit row native selector fields retained",
                            failure) ||
                        !configured_slots(row_at,
                            row,
                            gestures,
                            label + ".gestures",
                            "suit row parallel gesture selectors retained",
                            failure) ||
                        !add(row_at + motion.offset, motion.kind, label + ".cinematicmotion", row, {}, failure)) {
                        return false;
                    }
                }
                const auto &root_gestures = *record.child("gestures");
                return configured_slots(
                    header, {}, root_gestures, std::format("header+{}.gestures", root_gestures.offset), {}, failure);
            }

            /** @brief 03afffd0 的两层普通指针数组；非空来源的数量按原 MOVSXD 解释。 */
            bool animset_rows(std::size_t header,
                const serialization::StructuredField &field,
                std::optional<std::size_t> &rows,
                std::size_t &count,
                diagnostics::Failure &failure) {
                const auto slot = header + field.offset;
                if (!memory.resolve(slot, 0, rows, failure)) {
                    return false;
                }
                if (!rows) {
                    count = 0;
                    return true;
                }
                ByteSpan raw;
                std::uint32_t count_bits;
                if (!memory.bytes(header + field.count_offset, field.count_width, raw, failure) ||
                    !u32(raw, 0, count_bits, failure)) {
                    return false;
                }
                const auto signed_count = std::bit_cast<std::int32_t>(count_bits);
                if (signed_count < 0) {
                    failure = {"invalid_content", "FF24 Animset mode1 declares a negative array count"};
                    return false;
                }
                count = static_cast<std::size_t>(signed_count);
                return memory.resolve(slot, count * field.stride, rows, failure);
            }

            /** @brief 03add4b0 以根 mode 选择 03ad9760/03afffd0；只发布实际 typed7 槽。 */
            bool animset(std::size_t header, ByteSpan root, diagnostics::Failure &failure) {
                const auto &record = *memory.root_layout(100).structured;
                const auto &mode_payload = *record.child("mode_payload");
                std::uint32_t mode;
                if (!u32(root, record.root_selector->offset, mode, failure)) {
                    return false;
                }
                const auto *branch = mode_payload.payload_for(mode);
                if (!branch) {
                    return true;
                }
                std::optional<std::size_t> variant;
                if (!memory.resolve(header + mode_payload.offset, branch->element->layout.size, variant, failure)) {
                    return false;
                }
                if (!variant) {
                    return true;
                }
                if (const auto *animations = branch->element->child("animations")) {
                    ByteSpan raw;
                    std::uint32_t count;
                    if (!memory.bytes(*variant, branch->element->layout.size, raw, failure) ||
                        !u32(raw, animations->count_offset, count, failure)) {
                        return false;
                    }
                    return configured_slots(*variant,
                        raw,
                        *animations,
                        std::format("header+{}.mode{}+{}", mode_payload.offset, mode, animations->offset),
                        std::format("header+{}={};variant+{}={};native declaration only",
                            record.root_selector->offset,
                            mode,
                            animations->count_offset,
                            count),
                        failure);
                }
                const auto &groups = *branch->element->child("groups");
                const auto &group_rows = *groups.element->child("rows");
                const auto &animation_rows = *group_rows.element->child("animations");
                const auto &animation_slot = *animation_rows.element->child("animation");
                for (std::size_t group = 0; group < *groups.fixed_count; ++group) {
                    const auto descriptor = *variant + groups.offset + group * groups.stride;
                    std::optional<std::size_t> rows;
                    std::size_t count;
                    if (!animset_rows(descriptor, group_rows, rows, count, failure)) {
                        return false;
                    }
                    for (std::size_t index = 0; rows && index < count; ++index) {
                        const auto row_at = *rows + index * group_rows.stride;
                        ByteSpan row;
                        std::optional<std::size_t> animations;
                        std::size_t animation_count;
                        if (!memory.bytes(row_at, group_rows.stride, row, failure) ||
                            !animset_rows(row_at, animation_rows, animations, animation_count, failure)) {
                            return false;
                        }
                        for (std::size_t animation = 0; animations && animation < animation_count; ++animation) {
                            if (!add(*animations + animation * animation_rows.stride + animation_slot.offset,
                                    animation_slot.kind,
                                    std::format("header+{}.mode{}.groups[{}]+{}.rows[{}]+{}[{}]",
                                        mode_payload.offset,
                                        mode,
                                        group,
                                        group_rows.offset,
                                        index,
                                        animation_rows.offset,
                                        animation),
                                    row,
                                    std::format("header+{}={};group_count={};row+{}={};native declaration only",
                                        record.root_selector->offset,
                                        mode,
                                        count,
                                        animation_rows.count_offset,
                                        animation_count),
                                    failure)) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            }

            bool node(std::size_t header, ByteSpan root, diagnostics::Failure &failure) {
                std::uint32_t tag;
                if (!u32(root, 8, tag, failure)) {
                    return false;
                }
                std::size_t pointer_offset = 0, count_offset = 0, stride = 24, name_offset = 0;
                switch (tag) {
                case 7:
                    pointer_offset = 64;
                    count_offset = 56;
                    stride = 32;
                    name_offset = 8;
                    break;
                case 8:
                    pointer_offset = 80;
                    count_offset = 72;
                    stride = 40;
                    name_offset = 16;
                    break;
                case 44:
                    pointer_offset = 64;
                    count_offset = 56;
                    break;
                case 46:
                    pointer_offset = 72;
                    count_offset = 64;
                    if (!add(header + 24 + 48, 106, "header+24.curve@48", root, "tag=46", failure)) {
                        return false;
                    }
                    break;
                case 47:
                    pointer_offset = 48;
                    count_offset = 40;
                    if (!add(header + 24 + 24, 106, "header+24.curve@24", root, "tag=47", failure)) {
                        return false;
                    }
                    break;
                default:
                    return true;
                }
                std::uint32_t count;
                if (!u32(root, 24 + count_offset, count, failure)) {
                    return false;
                }
                std::optional<std::size_t> rows;
                if (!memory.resolve(header + 24 + pointer_offset, std::size_t(count) * stride, rows, failure)) {
                    return false;
                }
                if (!rows) {
                    return true;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    const auto at = *rows + index * stride;
                    ByteSpan row;
                    if (!memory.bytes(at, stride, row, failure) ||
                        !add(at + name_offset + 8,
                            7,
                            std::format("header+24.children[{}].animation", index),
                            row,
                            std::format("tag={}", tag),
                            failure) ||
                        !add(at + name_offset + 16,
                            225,
                            std::format("header+24.children[{}].node", index),
                            row,
                            std::format("tag={}", tag),
                            failure)) {
                        return false;
                    }
                }
                return true;
            }
        };
    }

    bool animation_references(const serialization::Memory &memory,
        std::size_t header,
        std::uint32_t kind,
        std::vector<AnimationReference> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (kind >= asset_types.size()) {
            failure = {"unsupported_asset", "FF24 animation reference kind is outside the native type table"};
            return false;
        }
        ByteSpan root;
        if (!memory.bytes(header, memory.root_layout(kind).size, root, failure)) {
            return false;
        }
        References reader{memory, {}, stop};
        switch (kind) {
        case 7:
        case 106:
            break;
        case 56: {
            const auto &slot = *memory.root_layout(kind).structured->child("conditional_vfx");
            if (!reader.configured_slots(header,
                    root,
                    slot,
                    std::format("header+{}.conditional_vfx", slot.offset),
                    std::format("native count=u{}(header+{}); runtime condition not evaluated",
                        slot.count_width * 8,
                        slot.count_offset),
                    failure)) {
                return false;
            }
            break;
        }
        case 57: {
            const auto &slot = *memory.root_layout(kind).structured->child("animations");
            if (!reader.configured_slots(
                    header, root, slot, std::format("header+{}.animations", slot.offset), {}, failure)) {
                return false;
            }
            break;
        }
        case 58: {
            const auto &bank = *memory.root_layout(kind).structured->child("animation_bank");
            if (!reader.configured_slots(
                    header, root, bank, std::format("header+{}.animation_bank", bank.offset), {}, failure)) {
                return false;
            }
            break;
        }
        case 86: {
            const auto &slot = *memory.root_layout(kind).structured->child("animation_packages");
            if (!reader.configured_slots(
                    header, root, slot, std::format("header+{}.suit_animation_packages", slot.offset), {}, failure)) {
                return false;
            }
            break;
        }
        case 87:
            if (!reader.suit(header, failure)) {
                return false;
            }
            break;
        case 92: {
            const auto &record = *memory.root_layout(kind).structured;
            const auto &animations = *record.child("animations");
            const auto &gestures = *record.child("gestures");
            const auto &motion = *record.child("field_68");
            const auto &blendspaces = *record.child("blendspaces");
            if (!reader.configured_slots(
                    header, root, animations, std::format("header+{}.animations", animations.offset), {}, failure) ||
                !reader.configured_slots(
                    header, root, gestures, std::format("header+{}.gestures", gestures.offset), {}, failure) ||
                !reader.add(
                    header + motion.offset, motion.kind, std::format("header+{}", motion.offset), root, {}, failure) ||
                !reader.configured_slots(
                    header, root, blendspaces, std::format("header+{}.blendspaces", blendspaces.offset), {}, failure)) {
                return false;
            }
            break;
        }
        case 100:
            if (!reader.animset(header, root, failure)) {
                return false;
            }
            break;
        case 116: {
            const auto &entries = *memory.root_layout(kind).structured->child("entries");
            std::uint32_t count, flags;
            if (!u32(root, entries.count_offset, count, failure) ||
                !u32(root, entries.selector_offset, flags, failure)) {
                return false;
            }
            const auto &slot = *entries.array_element(flags)->child("asset");
            std::optional<std::size_t> rows;
            if (!memory.resolve(header + entries.offset, std::size_t(count) * entries.stride, rows, failure)) {
                return false;
            }
            if (rows) {
                const auto condition = std::format("header+{}=0x{:08x};bit{}={}",
                    entries.selector_offset,
                    flags,
                    std::countr_zero(entries.selector_mask),
                    (flags & entries.selector_mask) != 0);
                for (std::size_t index = 0; index < count; ++index) {
                    const auto at = *rows + index * entries.stride;
                    ByteSpan row;
                    if (!memory.bytes(at, entries.stride, row, failure) ||
                        !reader.add(at + slot.offset,
                            slot.kind,
                            std::format("header+{}.entries[{}]", entries.offset, index),
                            row,
                            condition,
                            failure)) {
                        return false;
                    }
                }
            }
            break;
        }
        case 225:
            if (!reader.node(header, root, failure)) {
                return false;
            }
            break;
        default:
            failure = {
                "unsupported_asset", std::format("FF24 kind {} has no animation package reference projection", kind)};
            return false;
        }
        output = std::move(reader.values);
        return true;
    }
}
