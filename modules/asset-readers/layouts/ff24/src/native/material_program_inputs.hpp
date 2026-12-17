#pragma once
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <qcodex/localization/message.hpp>
#include "bytes.hpp"
#include <variant>
#include "material_evidence.hpp"
#include <array>
#include <optional>
namespace qcodex::asset_readers::ff24::native::preview_inputs {
    using Block = std::array<std::uint8_t, 16>;
    struct Input {
        bool initialize(diagnostics::Failure &);
        const MaterialTechnique *technique(std::uint32_t kind) const;
        explicit Input(const MaterialSnapshot &value) : fields(value) {}
        const MaterialSnapshot &fields;
        std::vector<std::uint16_t> table28, table38;
        std::vector<Block> values;
    };
    struct State {
        std::string blend;
        bool two_sided = false, depth_test = false, depth_write = false;
        /// @brief 原生比较表下标，独立于深度写开关。
        std::uint8_t depth_function = 0;
        bool sun_bias = false;
        std::uint8_t color_mask = 0;
    };
    /**
     * @brief 从 FF24 模型或世界的原生绑定准备普通表面、覆盖和可验证的第二层，不依赖 shader 程序命中。
     * @param[in] fields 当前材质的来源快照。
     * @param[in] source 与快照对应的外观材质，保留原图槽。
     * @param[in] image_count 外观图像表的条目数。
     * @param[in] world 世界绘制仅接收已核实的预通道与主色组合。
     * @param[out] diagnostic 无法准备时的原生原因。
     * @return 可读取基础色时返回预览输入及未覆盖的原生行为。
     */
    std::optional<model::BasicMaterialInput> basic_preview_input(const MaterialSnapshot &fields,
        const asset::MaterialData &source,
        std::size_t image_count,
        bool world,
        asset::DataDiagnostic &diagnostic);
    bool state(const MaterialTechnique &technique, State &operation_output, diagnostics::Failure &operation_failure);
    bool words(const Block &, std::array<std::uint32_t, 4> &operation_output, diagnostics::Failure &operation_failure);
    std::array<float, 3> squared_rgb(const Block &);
}
