#pragma once
#include "native_data.hpp"
#include "physics_asset_layout.hpp"
#include <algorithm>
#include <format>
#include <limits>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 原生结构按偏移列出声明字段并标记结构内未解释的实际字节。
    inline asset::DataValue::Object physics_fields(
        std::span<const std::uint8_t> bytes, std::span<const SourceWord> layout) {
        auto fields = source_words(bytes, layout);
        for (auto &field : fields) {
            if (const auto *range = std::get_if<asset::DataRawRange>(&field.data.value); range && !range->padding) {
                field.name = std::format("unknown_{:02x}", *field.data.encoding->offset);
            }
        }
        return fields;
    }

    /// @brief 返回调用方已在布局中声明的引用槽。
    inline asset::DataValue &physics_slot(asset::DataValue::Object &fields, std::size_t offset) {
        return std::ranges::find_if(fields, [offset](const auto &field) {
            return field.data.encoding->offset == offset;
        })->data;
    }

    /// @brief 给原始引用槽绑定实际目标；槽自身的偏移、宽度与字节仍属于父结构。
    inline void physics_target(asset::DataValue &slot, std::string label, asset::DataValue target) {
        slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
        slot.value = asset::DataValue::Object{{std::move(label), std::move(target), {}, asset::DataFieldRole::view}};
        slot.navigation_field = 0;
    }

    inline std::int32_t physics_i32(std::span<const std::uint8_t> bytes, std::size_t offset) {
        return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(bytes.subspan(offset, 4))));
    }

    /** @brief 按原计数、步长和实际绑定读取数组。原字节从提供方的未修补视图读取。
     * @note project 接收原元素位置和字节，负责需要进一步解释的字段或已绑定引用。
     */
    template<class Access, class View, class Project>
    bool physics_array(const Access &access,
        View owner,
        asset::DataValue &slot,
        std::int64_t count,
        std::size_t stride,
        std::string_view encoding,
        Project &&project,
        diagnostics::Failure &failure,
        std::stop_token stop,
        asset::DataReadRule rule) {
        rule.count = count < 0 ? 0 : static_cast<std::size_t>(count);
        rule.stride = stride;
        if (!data_word(slot.encoding->bytes)) {
            slot.value = std::monostate{};
            slot.state = asset::DataFieldState::empty_reference;
            slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
            return true;
        }
        if (count < 0 || static_cast<std::uint64_t>(count) > (std::numeric_limits<std::size_t>::max)() / stride) {
            failure = {"invalid_content", "Physics array has an invalid source count"};
            return false;
        }
        const auto size = static_cast<std::size_t>(count) * stride;
        auto table = std::make_shared<asset::DataTable>();
        table->columns = {{"Index", {}, {}}, {"Value", {}, {}}};
        std::vector<std::uint8_t> original;
        if (size) {
            std::optional<View> target;
            if (!access.resolve(owner, *slot.encoding->offset, size, target, failure)) {
                return false;
            }
            if (!target) {
                failure = {"dependency_unresolved", "Physics array source is not bound"};
                return false;
            }
            rule.target = access.position(*target);
            if (rule.target) {
                rule.stream = rule.target->stream;
            }
            original.resize(size);
            if (!access.original(*target, original, failure)) {
                return false;
            }
            for (std::size_t offset = 0; offset < size; offset += stride) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto bytes = std::span<const std::uint8_t>(original).subspan(offset, stride);
                asset::DataValue value;
                if (!project(access.at(*target, offset, stride), bytes, value, failure)) {
                    return false;
                }
                if (std::holds_alternative<std::shared_ptr<const asset::AssetRef>>(value.value)) {
                    value.summary = asset::DataSymbol{data_word(bytes), {}};
                }
                table->columns[0].values.push_back({std::uint64_t(table->rows)});
                table->columns[1].values.push_back(
                    located(with_encoding(std::move(value), offset, std::string(encoding), bytes),
                        access.position(access.at(*target, offset, stride))));
                ++table->rows;
            }
        }
        asset::DataValue elements{std::shared_ptr<const asset::DataTable>(std::move(table))};
        if (!original.empty()) {
            elements.encoding =
                std::make_shared<const asset::DataEncoding>(asset::DataEncoding{0, "array bytes", std::move(original)});
        }
        physics_target(slot, "Elements", std::move(elements));
        slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
        return true;
    }

    inline constexpr auto physics_raw_element =
        [](auto, std::span<const std::uint8_t> bytes, asset::DataValue &value, diagnostics::Failure &) {
        value.value = asset::DataRawRange{bytes.size()};
        return true;
    };

    /// @brief 读取两种来源的效果计数与引用，行坐标取自原生遍历使用的布局。
    template<class Access, class View>
    bool physics_effect_record(const Access &access,
        View row,
        std::span<const std::uint8_t> bytes,
        const PhysicsAssetLayouts &layouts,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &layout = layouts.effect;
        const auto &array = layouts.effect_array;
        auto fields = physics_fields(bytes, layout.words);
        locate_fields(fields, access.position(row));
        const auto effect =
            [&](View slot, std::span<const std::uint8_t> raw, asset::DataValue &value, diagnostics::Failure &issue) {
            return access.effect_reference(slot, raw, value, issue);
        };
        const auto array_effect =
            [&](View element, std::span<const std::uint8_t> raw, asset::DataValue &value, diagnostics::Failure &issue) {
            const auto offset = array.row->at("asset");
            return effect(access.at(element, offset, 8), raw.subspan(offset, 8), value, issue);
        };
        if (!physics_array(access,
                row,
                physics_slot(fields, array.slot),
                physics_i32(bytes, *array.count_at),
                array.row->size,
                "effect token",
                array_effect,
                failure,
                stop,
                {.count_offset = *array.count_at, .count_width = 4, .alignment = array.alignment})) {
            return false;
        }
        for (const auto name : {"effect_10", "effect_18"}) {
            const auto offset = layout.at(name);
            auto &slot = physics_slot(fields, offset);
            const auto wire = bytes.subspan(offset, 8);
            asset::DataValue value;
            if (!effect(access.at(row, offset, 8), wire, value, failure)) {
                return false;
            }
            slot.value = std::move(value.value);
            slot.state = value.state;
            slot.diagnostic = std::move(value.diagnostic);
            if (std::holds_alternative<std::shared_ptr<const asset::AssetRef>>(slot.value)) {
                slot.summary = asset::DataSymbol{data_word(wire), {}};
            }
        }
        output.value = std::move(fields);
        return true;
    }
}
