#pragma once

#include "physics_fx_layout.hpp"
#include <algorithm>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 使用已选来源声明显示管线参数和已知积分器选择。
    inline asset::DataValue::Object physics_pipeline_fields(
        std::span<const std::uint8_t> root, const PhysicsFxLayouts &layouts) {
        auto fields = source_words(root, layouts.pipeline.words);
        const auto offset = layouts.pipeline.at("integrator");
        const auto bytes = root.subspan(offset, 4);
        const auto selector = data_word(bytes);
        const auto name = selector < layouts.integrators.size() ? layouts.integrators[selector] : std::string{};
        const auto field = std::ranges::find(fields, "integrator", &asset::DataField::name);
        field->data = with_encoding({asset::DataSymbol{selector, name}}, offset, "u32 LE", bytes);
        return fields;
    }

    /// @brief 从本次投影判断是否仍有只能按原始字节查看的范围。
    inline bool pipeline_has_raw_fields(const asset::DataValue::Object &fields) {
        return std::ranges::any_of(fields, [](const asset::DataField &field) {
            const auto *range = std::get_if<asset::DataRawRange>(&field.data.value);
            return range && !range->padding;
        });
    }
}
