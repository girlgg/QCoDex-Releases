#pragma once

#include "native_data.hpp"
#include <qcodex/asset/source.hpp>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 提供方核验的 Mayhem 根、记录、通知和映射布局。
    struct MayhemLayout {
        std::span<const SourceWord> root, animation, mapping;
        std::size_t notification_stride;
        bool nonzero_compression;
        bool wrapped_count_products;
        std::size_t buffer_alignment = 0, record_alignment = 0, u16_alignment = 0;
    };

    /** @brief 从已物化的 Mayhem 读取原始字段和本地绑定，保持变体及各载荷的字节边界。
     * @note 只解释两侧读取器已证相同的描述符布局。压缩分支、乘法和通知规则由提供方选择。
     */
    template<class Access, class Position> struct MayhemProjection {
        using Reader = NativeData<Access, Position>;
        using Bytes = std::span<const std::uint8_t>;
        using Object = asset::DataValue::Object;
        using Value = asset::DataValue;

        const Access &access;
        const MayhemLayout &layout;
        std::shared_ptr<const asset::ISourceLease> lease;
        std::stop_token stop;

        bool project(Reader root, Bytes wire, Value &output, diagnostics::Failure &failure) const {
            auto fields = root.fields(wire, layout.root);
            for (const auto offset : {8u, 16u}) {
                auto &slot = native_slot(fields, offset);
                Value reference;
                if (!access.mayhem_model_reference(
                        access.at(root.base, offset, 8), wire.subspan(offset, 8), reference, failure)) {
                    return false;
                }
                slot.value = std::move(reference.value);
                slot.summary = std::move(reference.summary);
                slot.state = reference.state;
                slot.diagnostic = std::move(reference.diagnostic);
            }
            if (!array(root,
                    native_slot(fields, 32),
                    u32(wire, 24),
                    8,
                    {.count_offset = 24, .count_width = 4, .alignment = 8},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &issue) {
                return access.mayhem_model_reference(row.base, raw, value, issue);
            }) ||
                !array(root,
                    native_slot(fields, 48),
                    u32(wire, 40),
                    56,
                    {.count_offset = 40, .count_width = 4, .alignment = 8},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &issue) {
                return animation(row, raw, value, issue);
            }) ||
                !array(root,
                    native_slot(fields, 64),
                    u32(wire, 56),
                    8,
                    {.count_offset = 56, .count_width = 4, .alignment = 4},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &) {
                value.value = row.fields(raw, layout.mapping);
                return true;
            })) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }

    private:
        static std::uint32_t u32(Bytes wire, std::size_t offset) {
            return static_cast<std::uint32_t>(data_word(wire.subspan(offset, 4)));
        }

        /// @brief 与提供方的物理读入保持相同的 u32 回绕或拒绝行为。
        bool product(const Value &slot,
            std::uint32_t first,
            std::uint32_t second,
            std::uint32_t &count,
            diagnostics::Failure &failure) const {
            if (!data_word(slot.encoding->bytes)) {
                count = 0;
                return true;
            }
            const auto value = std::uint64_t{first} * second;
            if (!layout.wrapped_count_products && value > UINT32_MAX) {
                failure = {"invalid_content", "Mayhem byte length exceeds the native u32 product"};
                return false;
            }
            count = static_cast<std::uint32_t>(value);
            return true;
        }

        void finish_rule(Value &slot, std::optional<Position> target, asset::DataReadRule rule) const {
            if (target) {
                rule.target = access.position(*target);
                if (rule.target) {
                    rule.stream = rule.target->stream;
                }
            }
            slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
        }

        template<class Element>
        bool array(const Reader &reader,
            Value &slot,
            std::size_t count,
            std::size_t width,
            asset::DataReadRule rule,
            diagnostics::Failure &failure,
            Element &&element) const {
            return reader.array(slot, count, width, stop, failure, std::forward<Element>(element), std::move(rule));
        }

        /// @brief 保留有界载荷并按页读取实字节，读取期间复核拥有该绑定的来源。
        bool bytes(const Reader &reader,
            Value &slot,
            std::size_t count,
            std::size_t width,
            std::string expression,
            diagnostics::Failure &failure,
            std::size_t alignment = 0) const {
            if (count > SIZE_MAX / width) {
                failure = {"invalid_content", "Mayhem source extent overflows"};
                return false;
            }
            const auto size = count * width;
            std::optional<Position> target;
            if (!reader.target(slot, size, target, failure)) {
                return false;
            }
            finish_rule(slot,
                target,
                {.count = count,
                    .stride = width,
                    .alignment = alignment,
                    .condition = std::move(expression),
                    .offset_base = "Bound FastFile reference"});
            if (target) {
                asset::DataEncoding encoding{0, "bytes", {}, access.position(*target)};
                if (size) {
                    decltype(encoding.read_page) original;
                    diagnostics::Failure issue;
                    if (!access.open_original(*target, size, original, issue)) {
                        if (issue.kind == diagnostics::FailureKind::cancelled) {
                            failure = std::move(issue);
                            return false;
                        }
                        slot.state = asset::DataFieldState::read_failed;
                        slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                        return true;
                    }
                    encoding.deferred_size = size;
                    encoding.read_page = [owner = lease, original = std::move(original)](
                                             std::size_t at, std::span<std::uint8_t> output, auto &issue) {
                        return owner->verify(issue) && original(at, output, issue) && owner->verify(issue);
                    };
                }
                Value raw{asset::DataRawRange{size}, std::make_shared<const asset::DataEncoding>(std::move(encoding))};
                raw.state = asset::DataFieldState::unknown_bytes;
                slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
                slot.value = Object{{"Bytes", std::move(raw)}};
            }
            return true;
        }

        bool animation(const Reader &reader, Bytes wire, Value &output, diagnostics::Failure &failure) const {
            const auto compressed = layout.nonzero_compression ? wire[33] != 0 : wire[33] == 1;
            const auto first_count = u32(wire, 8);
            const auto second_count = u32(wire, 12);
            auto fields = reader.fields(wire, layout.animation);
            const auto condition = layout.nonzero_compression ? "selector +0x21 != 0" : "selector +0x21 == 1";
            const auto branch = compressed ? "compressed" : "uncompressed";
            if (!array(reader,
                    native_slot(fields, 0),
                    1,
                    compressed ? 72 : 32,
                    {.alignment = 8, .condition = condition, .branch = branch},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &issue) {
                return bone_descriptor(row, raw, compressed, first_count, second_count, wire[35], value, issue);
            }) ||
                !array(reader,
                    native_slot(fields, 40),
                    u32(wire, 24),
                    layout.notification_stride,
                    {.count_offset = 24, .count_width = 4, .alignment = 8},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &issue) {
                return access.mayhem_notification(row, raw, value, issue, stop);
            }) ||
                !array(reader,
                    native_slot(fields, 48),
                    1,
                    compressed ? 40 : 24,
                    {.alignment = 8, .condition = condition, .branch = branch},
                    failure,
                    [&](const Reader &row, Bytes raw, Value &value, auto &issue) {
                return channel_descriptor(row, raw, compressed, second_count, value, issue);
            })) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }

        bool bone_descriptor(const Reader &reader,
            Bytes wire,
            bool compressed,
            std::uint32_t first_count,
            std::uint32_t second_count,
            std::uint8_t factor,
            Value &output,
            diagnostics::Failure &failure) const {
            constexpr SourceWord compressed_layout[] = {{"factor_00", 0, 4, "u32 LE"},
                {"factor_04", 4, 4, "u32 LE"},
                {"count_08", 8, 4, "u32 LE"},
                {"count_0c", 12, 4, "u32 LE"},
                {"buffer_10", 16, 8, "bytes token", true},
                {"buffer_18", 24, 8, "bytes token", true},
                {"nodes_20", 32, 8, "u16[] token", true},
                {"nodes_28", 40, 8, "u16[] token", true},
                {"counts_30", 48, 8, "u16[] token", true},
                {"counts_38", 56, 8, "u16[] token", true},
                {"records_40", 64, 8, "24 B record[] token", true}};
            constexpr SourceWord plain_layout[] = {{"factor_00", 0, 4, "u32 LE"},
                {"factor_04", 4, 4, "u32 LE"},
                {"buffer_08", 8, 8, "bytes token", true},
                {"buffer_10", 16, 8, "bytes token", true},
                {"records_18", 24, 8, "24 B record[] token", true}};
            auto fields = reader.fields(wire,
                compressed ? std::span<const SourceWord>{compressed_layout}
                           : std::span<const SourceWord>{plain_layout});
            const auto data_alignment = layout.buffer_alignment;
            std::uint32_t count;
            if (compressed) {
                if (!product(native_slot(fields, 16), u32(wire, 0), u32(wire, 8), count, failure) ||
                    !bytes(reader, native_slot(fields, 16), count, 1, "+0x00 × +0x08", failure, data_alignment) ||
                    !product(native_slot(fields, 24), u32(wire, 4), u32(wire, 12), count, failure) ||
                    !bytes(reader, native_slot(fields, 24), count, 1, "+0x04 × +0x0c", failure, data_alignment) ||
                    !u16_array(reader, fields, 32, u32(wire, 8) / 3, "floor(+0x08 / 3)", failure) ||
                    !u16_array(reader, fields, 40, u32(wire, 12) / 3, "floor(+0x0c / 3)", failure) ||
                    !u16_array(reader, fields, 48, first_count, "Parent record +0x08", failure) ||
                    !u16_array(reader, fields, 56, first_count, "Parent record +0x08", failure)) {
                    return false;
                }
            } else if (!product(native_slot(fields, 8), second_count, u32(wire, 0), count, failure) ||
                !bytes(reader, native_slot(fields, 8), count, 1, "Parent +0x0c × +0x00", failure, data_alignment) ||
                !product(native_slot(fields, 16), second_count, u32(wire, 4), count, failure) ||
                !bytes(reader, native_slot(fields, 16), count, 1, "Parent +0x0c × +0x04", failure, data_alignment)) {
                return false;
            }
            auto &records = native_slot(fields, compressed ? 64 : 24);
            if (!product(records, first_count, factor, count, failure) ||
                !bytes(reader, records, count, 24, "Parent +0x08 × +0x23", failure, layout.record_alignment)) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }

        bool channel_descriptor(const Reader &reader,
            Bytes wire,
            bool compressed,
            std::uint32_t parent_count,
            Value &output,
            diagnostics::Failure &failure) const {
            constexpr SourceWord compressed_layout[] = {{"buffer_00", 0, 8, "bytes token", true},
                {"counts_08", 8, 8, "u16[] token", true},
                {"nodes_10", 16, 8, "u16[] token", true},
                {"count_18", 24, 4, "u32 LE"},
                {"count_1c", 28, 4, "u32 LE"},
                {"factor_20", 32, 4, "u32 LE"}};
            constexpr SourceWord plain_layout[] = {{"buffer_00", 0, 8, "bytes token", true},
                {"factor_08", 8, 4, "u32 LE"},
                {"factor_0c", 12, 4, "u32 LE"}};
            auto fields = reader.fields(wire,
                compressed ? std::span<const SourceWord>{compressed_layout}
                           : std::span<const SourceWord>{plain_layout});
            const auto alignment = layout.buffer_alignment;
            auto &buffer = native_slot(fields, 0);
            std::uint32_t count;
            if (compressed) {
                if (!product(buffer, u32(wire, 24), u32(wire, 32), count, failure) ||
                    !bytes(reader, buffer, count, 1, "+0x18 × +0x20", failure, alignment) ||
                    !u16_array(reader, fields, 8, u32(wire, 28), "+0x1c", failure) ||
                    !u16_array(reader, fields, 16, u32(wire, 24) / 3, "floor(+0x18 / 3)", failure)) {
                    return false;
                }
            } else if (!product(buffer, u32(wire, 8), u32(wire, 12), count, failure) ||
                !product(buffer, count, parent_count, count, failure) ||
                !bytes(reader, buffer, count, 1, "+0x08 × +0x0c × parent +0x0c", failure, alignment)) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }

        bool u16_array(const Reader &reader,
            Object &fields,
            std::size_t slot,
            std::size_t count,
            std::string source,
            diagnostics::Failure &failure) const {
            return array(reader,
                native_slot(fields, slot),
                count,
                2,
                {.alignment = layout.u16_alignment, .condition = std::move(source)},
                failure,
                [](const Reader &, Bytes wire, Value &value, diagnostics::Failure &) {
                value = with_encoding({data_word(wire)}, 0, "u16 LE", wire);
                return true;
            });
        }
    };
}
