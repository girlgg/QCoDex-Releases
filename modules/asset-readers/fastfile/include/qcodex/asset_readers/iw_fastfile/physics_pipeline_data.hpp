#pragma once

#include "structured_data.hpp"
#include <algorithm>
#include <array>
#include <bit>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 投影已确认为小端单精度值的管线参数，保留原始编码。
    inline asset::DataField pipeline_float(std::span<const std::uint8_t> root, const char *name, std::size_t offset) {
        const auto bytes = root.subspan(offset, 4);
        const auto bits = static_cast<std::uint32_t>(data_word(bytes));
        return {name, with_encoding({double(std::bit_cast<float>(bits))}, offset, "f32 LE", bytes)};
    }

    /** @brief 追加依次排列的积分器选择和五个参数。各格式从自己的字段证据指定该组起点。 */
    inline void append_pipeline_integrator(
        asset::DataValue::Object &fields, std::span<const std::uint8_t> root, std::size_t offset) {
        constexpr std::array<std::string_view, 4> integrators{
            "BasicIntegrator", "LinAngDampingIntegrator", "VectorFieldInteractor", "FakeDrag"};
        const auto bytes = root.subspan(offset, 4);
        const auto selector = data_word(bytes);
        const auto name = selector < integrators.size() ? std::string(integrators[selector]) : std::string{};
        fields.push_back({"integrator", with_encoding({asset::DataSymbol{selector, name}}, offset, "u32 LE", bytes)});
        fields.push_back(pipeline_float(root, "axis_linear_damping", offset + 4));
        fields.push_back(pipeline_float(root, "linear_damping", offset + 8));
        fields.push_back(pipeline_float(root, "angular_damping", offset + 12));
        fields.push_back(pipeline_float(root, "angular_coupling", offset + 16));
        fields.push_back(pipeline_float(root, "angular_coupling_speed_cap", offset + 20));
    }

    /// @brief 从本次投影判断是否仍有只能按原始字节查看的范围。
    inline bool pipeline_has_raw_fields(const asset::DataValue::Object &fields) {
        return std::ranges::any_of(fields, [](const asset::DataField &field) {
            const auto *range = std::get_if<asset::DataRawRange>(&field.data.value);
            return range && !range->padding;
        });
    }
}
