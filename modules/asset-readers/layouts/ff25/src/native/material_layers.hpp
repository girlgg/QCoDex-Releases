#pragma once
#include <qcodex/materials/programs.hpp>
#include "material_bindings.hpp"
#include <qcodex/asset/material.hpp>

namespace qcodex::asset_readers::ff25::native {
    struct MaterialCurveLayer {
        std::uint32_t flags = 0, execution = 0, shape = 0;
        bool curve_needed = false, body_possible = false;
        std::optional<float> constant;
    };
    struct MaterialCurvePlan {
        std::vector<MaterialCurveLayer> layers;
        std::array<bool, 4> colour_lanes{};
    };
    bool validate_material_layer_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool material_curve_plan(const MaterialPacket &,
        const MaterialDemand &,
        std::span<const std::uint32_t> formats,
        MaterialCurvePlan &operation_output,
        MaterialError &operation_failure);
    bool validate_material_curve_record(const MaterialPacket &,
        const MaterialDemand &,
        std::span<const std::uint32_t> formats,
        MaterialError &operation_failure);
    bool project_material_layer_images(const MaterialPacket &,
        const MaterialDemand &,
        std::span<const std::uint32_t> formats,
        std::optional<std::span<const asset::MaterialImage>> images,
        NativeMaterialBindings &,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
