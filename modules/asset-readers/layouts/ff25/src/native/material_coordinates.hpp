#pragma once
#include <qcodex/materials/programs.hpp>
#include "material_demand.hpp"

namespace qcodex::asset_readers::ff25::native {
    enum class MaterialUvScaleSource {
        packed,
        unit_when_execution22,
        packed_when_flags22
    };
    enum class MaterialUvOperand {
        scale_x,
        scale_y,
        angle,
        offset_x,
        offset_y,
        center_x,
        center_y,
        spin,
        scroll_x,
        scroll_y
    };
    struct MaterialLocalUv {
        bool active, alternate, parallax, clamp, pass_transform, unit_scale, atlas;
        std::array<std::uint8_t, 2> dimensions;
        std::array<float, 2> scale, offset, stretch;
        float angle;
        std::array<float, 3> rates;
    };
    /// @brief 解码层描述 +8 的两个 UV 缩放分量。
    /// @note 原生 4AFAA、5CE1、78B3 和 6696 的层取样路径均核实了现装双轴读法。
    std::array<float, 2> material_layer_uv_scale(const MaterialPacket &, std::uint32_t word);
    /// @brief 核对原生布局所编码的单位主 UV 缩放，以及旧字中同时打包的零角度。
    bool material_unit_layer_uv_scale(const MaterialPacket &, std::uint32_t word);
    bool material_local_uv(const MaterialPacket &,
        const MaterialDemand &,
        std::uint32_t layer,
        MaterialLocalUv &operation_output,
        MaterialError &operation_failure);
    bool material_uv_scale_source(
        std::string_view, MaterialUvScaleSource &operation_output, MaterialError &operation_failure);
    bool material_uv_operand(const MaterialPacket &,
        std::uint32_t layer,
        MaterialUvOperand,
        float &operation_output,
        MaterialError &operation_failure,
        std::optional<MaterialUvScaleSource> scale_source = {});
    bool validate_material_uv_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_file_uv(const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_coverage_uv(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_uv_transform(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
