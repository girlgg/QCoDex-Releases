#pragma once
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <qcodex/localization/message.hpp>
#include "bytes.hpp"
#include <variant>
#include "material_evidence.hpp"
#include <array>
#include <optional>
namespace qcodex::asset_readers::ff24::native::rules {
    using Block = std::array<std::uint8_t, 16>;
    struct Issue {
        std::string gate;
        localization::Text detail;
        std::string rule_id = "ff24.ps077a-basic", state = "near_miss";
    };
    using RuleFailure = std::variant<diagnostics::Failure, Issue>;
    struct Input {
        bool initialize(diagnostics::Failure &);
        bool constant(
            std::uint8_t resource, std::size_t offset, Block &operation_output, RuleFailure &operation_failure) const;
        bool texture(std::uint8_t resource,
            std::size_t offset,
            std::uint32_t &operation_output,
            RuleFailure &operation_failure) const;
        const MaterialTechnique *technique(std::uint32_t kind) const;
        explicit Input(const MaterialSnapshot &value) : fields(value) {}
        const MaterialSnapshot &fields;
        Bytes header;
        std::vector<std::uint16_t> table28, table38;
        std::vector<Block> values;
    };
    struct State {
        std::string blend;
        bool two_sided = false, depth_test = false, depth_write = false;
        std::uint8_t color_mask = 0;
    };
    /**
     * @brief 从 FF24 普通模型的原生绑定准备首层基础预览，不依赖 shader 程序命中。
     * @param[in] fields 当前材质的来源快照。
     * @param[in] source 与快照对应的外观材质，保留原图槽。
     * @param[in] image_count 外观图像表的条目数。
     * @return 可读取基础色时返回预览输入及未覆盖的原生行为。
     */
    std::optional<model::BasicMaterialInput> basic_model_preview_input(
        const MaterialSnapshot &fields, const asset::MaterialData &source, std::size_t image_count);
    bool state(const MaterialTechnique &technique, State &operation_output, RuleFailure &operation_failure);
    /// @brief 读取私有 shader 描述符起始处的原生键，零表示未声明有效键。
    std::uint64_t shader_native_key(const MaterialShader &);
    /// @brief 读取 technique 中唯一指定阶段的原生键，阶段缺失、重复或描述符无效时返回零。
    std::uint64_t native_stage_key(const MaterialTechnique &, std::string_view stage);
    /// @brief 核对材质键指定的阶段程序及当前原生 technique 中的阶段声明。
    bool stage_matches(const MaterialTechnique &, std::string_view stage, std::string_view program);
    bool positive_half(std::uint32_t, float &operation_output, RuleFailure &operation_failure);
    bool finite_half(std::uint32_t, float &operation_output, RuleFailure &operation_failure);
    bool words(const Block &, std::array<std::uint32_t, 4> &operation_output, RuleFailure &operation_failure);
    bool emission(const Input &,
        std::uint8_t layer,
        std::uint32_t word,
        std::optional<MaterialEmission> &operation_output,
        RuleFailure &operation_failure);
    bool layers(const Input &,
        std::size_t mask_offset,
        bool height,
        std::optional<MaterialLayers> &operation_output,
        RuleFailure &operation_failure,
        bool transmission = false);
    bool height_weights(const Input &,
        bool view,
        std::size_t image_offset,
        std::optional<MaterialHeightWeights> &operation_output,
        RuleFailure &operation_failure);
    bool distortion(const Input &, std::optional<MaterialDistortion> &operation_output, RuleFailure &operation_failure);
    std::array<float, 3> squared_rgb(const Block &);
    bool projection(const Input &, std::optional<std::string> &operation_output, RuleFailure &operation_failure);
} // namespace qcodex::asset_readers::ff24::native::rules
