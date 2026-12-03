#pragma once
#include <qcodex/materials/programs.hpp>
#include "material_bindings.hpp"
#include <qcodex/material/support.hpp>
namespace qcodex::asset_readers::ff25::native {
    /** @brief 仅报告当前原生层实际启用且当前输出明确不消费的行为；不从编译或 GPU 结果推断支持程度。 */
    bool collect_unimplemented_material_outputs(
        const MaterialDemand &, bool base_channels_cut, std::vector<material::SupportIssue> &, MaterialError &);
    bool validate_material_output_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_lobes(const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_layer_extent(const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_surface_fade(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_layer_outputs(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_auxiliary(const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
