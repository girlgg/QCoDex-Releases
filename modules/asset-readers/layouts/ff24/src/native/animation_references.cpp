#include "animation_references.hpp"
#include "model_geometry.hpp"
#include "types.hpp"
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
                const auto &type = asset_types[kind];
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

            bool suit(std::size_t header, diagnostics::Failure &failure) {
                std::optional<std::size_t> rows;
                if (!memory.resolve(header + 8, 8 * 992, rows, failure)) {
                    return false;
                }
                if (rows) {
                    for (std::size_t group = 0; group < 8; ++group) {
                        const auto row_at = *rows + group * 992;
                        ByteSpan row;
                        std::uint32_t count;
                        if (!memory.bytes(row_at, 992, row, failure) || !u32(row, 8, count, failure)) {
                            return false;
                        }
                        std::optional<std::size_t> animations;
                        if (!memory.resolve(row_at, std::size_t(count) * 24, animations, failure)) {
                            return false;
                        }
                        if (animations) {
                            for (std::size_t index = 0; index < count; ++index) {
                                ByteSpan animation_row;
                                if (!memory.bytes(*animations + index * 24, 24, animation_row, failure) ||
                                    !add(*animations + index * 24,
                                        7,
                                        std::format("header+8[{}].animations[{}]", group, index),
                                        animation_row,
                                        "suit row native selector fields retained",
                                        failure)) {
                                    return false;
                                }
                            }
                        }
                        if (!u32(row, 32, count, failure) ||
                            !slots(row_at + 16,
                                count,
                                58,
                                std::format("header+8[{}].gestures", group),
                                "suit row parallel gesture selectors retained",
                                failure) ||
                            !add(row_at + 40,
                                111,
                                std::format("header+8[{}].cinematicmotion", group),
                                row,
                                {},
                                failure)) {
                            return false;
                        }
                    }
                }
                return fixed(header + 16, 5, 58, "header+16.gestures", {}, failure);
            }

            /** @brief 03afffd0 的两层普通指针数组；非空来源的数量按原 MOVSXD 解释。 */
            bool animset_rows(std::size_t slot,
                std::size_t count_slot,
                std::size_t stride,
                std::optional<std::size_t> &rows,
                std::size_t &count,
                diagnostics::Failure &failure) {
                if (!memory.resolve(slot, 0, rows, failure)) {
                    return false;
                }
                if (!rows) {
                    count = 0;
                    return true;
                }
                ByteSpan raw;
                std::uint32_t count_bits;
                if (!memory.bytes(count_slot, 4, raw, failure) || !u32(raw, 0, count_bits, failure)) {
                    return false;
                }
                const auto signed_count = std::bit_cast<std::int32_t>(count_bits);
                if (signed_count < 0) {
                    failure = {"invalid_content", "FF24 Animset mode1 declares a negative array count"};
                    return false;
                }
                count = static_cast<std::size_t>(signed_count);
                return memory.resolve(slot, count * stride, rows, failure);
            }

            /** @brief 03add4b0 以根 mode 选择 03ad9760/03afffd0；只发布实际 typed7 槽。 */
            bool animset(std::size_t header, ByteSpan root, diagnostics::Failure &failure) {
                std::uint32_t mode;
                if (!u32(root, 48, mode, failure)) {
                    return false;
                }
                if (mode != 0 && mode != 1) {
                    return true;
                }
                std::optional<std::size_t> variant;
                if (!memory.resolve(header + 96, mode == 0 ? 192 : 112, variant, failure)) {
                    return false;
                }
                if (!variant) {
                    return true;
                }
                if (mode == 0) {
                    ByteSpan raw;
                    std::uint32_t count;
                    if (!memory.bytes(*variant, 192, raw, failure) || !u32(raw, 168, count, failure)) {
                        return false;
                    }
                    return slots(*variant + 176,
                        count,
                        7,
                        "header+96.mode0+176",
                        std::format("header+48=0;variant+168={};native declaration only", count),
                        failure);
                }
                for (std::size_t group = 0; group < 2; ++group) {
                    const auto descriptor = *variant + group * 16;
                    std::optional<std::size_t> rows;
                    std::size_t count;
                    if (!animset_rows(descriptor + 8, descriptor, 16, rows, count, failure)) {
                        return false;
                    }
                    for (std::size_t index = 0; rows && index < count; ++index) {
                        const auto row_at = *rows + index * 16;
                        ByteSpan row;
                        std::optional<std::size_t> animations;
                        std::size_t animation_count;
                        if (!memory.bytes(row_at, 16, row, failure) ||
                            !animset_rows(row_at + 8, row_at + 4, 8, animations, animation_count, failure)) {
                            return false;
                        }
                        for (std::size_t animation = 0; animations && animation < animation_count; ++animation) {
                            if (!add(*animations + animation * 8,
                                    7,
                                    std::format("header+96.mode1.groups[{}]+8.rows[{}]+8[{}]", group, index, animation),
                                    row,
                                    std::format("header+48=1;group_count={};row+4={};native declaration only",
                                        count,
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
        if (!memory.bytes(header, asset_types[kind].size, root, failure)) {
            return false;
        }
        References reader{memory, {}, stop};
        switch (kind) {
        case 7:
        case 106:
            break;
        case 56: {
            std::uint16_t count;
            if (!model_geometry::u16(root, 26, count, failure) ||
                !reader.slots(header + 64,
                    count,
                    62,
                    "header+64.conditional_vfx",
                    "native count=u16(header+26); runtime condition not evaluated",
                    failure)) {
                return false;
            }
            break;
        }
        case 57: {
            std::uint32_t count;
            if (!u32(root, 152, count, failure) ||
                !reader.slots(header + 160, count, 7, "header+160.animations", {}, failure)) {
                return false;
            }
            break;
        }
        case 58:
            if (!reader.slots(header + 24, 41, 7, "header+24.animation_bank", {}, failure)) {
                return false;
            }
            break;
        case 86:
            if (!reader.fixed(header + 704, 8, 87, "header+704.suit_animation_packages", {}, failure)) {
                return false;
            }
            break;
        case 87:
            if (!reader.suit(header, failure)) {
                return false;
            }
            break;
        case 92:
            if (!reader.slots(header + 8, 2052, 7, "header+8.animations", {}, failure) ||
                !reader.fixed(header + 24, 5, 58, "header+24.gestures", {}, failure) ||
                !reader.add(header + 104, 127, "header+104", root, {}, failure) ||
                !reader.slots(header + 120, 8, 116, "header+120.blendspaces", {}, failure)) {
                return false;
            }
            break;
        case 100:
            if (!reader.animset(header, root, failure)) {
                return false;
            }
            break;
        case 116: {
            std::uint32_t count, flags;
            if (!u32(root, 40, count, failure) || !u32(root, 76, flags, failure)) {
                return false;
            }
            std::optional<std::size_t> rows;
            if (!memory.resolve(header + 32, std::size_t(count) * 24, rows, failure)) {
                return false;
            }
            if (rows) {
                for (std::size_t index = 0; index < count; ++index) {
                    ByteSpan row;
                    if (!memory.bytes(*rows + index * 24, 24, row, failure) ||
                        !reader.add(*rows + index * 24,
                            flags & 2 ? 116 : 7,
                            std::format("header+32.entries[{}]", index),
                            row,
                            std::format("header+76=0x{:08x};bit1={}", flags, (flags & 2) != 0),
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
