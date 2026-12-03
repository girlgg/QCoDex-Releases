#pragma once
#include <qcodex/materials/declaration_values.hpp>
#include "material_bindings.hpp"
namespace qcodex::asset_readers::ff25::native {
    bool validate_material_word_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool project_material_word_fields(const materials::Declaration &schema,
        const MaterialPacket &,
        const MaterialDemand &,
        NativeMaterialBindings &,
        MaterialError &operation_failure);
    bool project_material_half_fields(
        const MaterialPacket &, const MaterialDemand &, NativeMaterialBindings &, MaterialError &operation_failure);
    bool project_material_uv_fields(
        const MaterialPacket &, const MaterialDemand &, NativeMaterialBindings &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
