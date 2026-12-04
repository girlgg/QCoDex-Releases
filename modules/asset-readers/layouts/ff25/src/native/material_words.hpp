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
    /// @brief 准备材质声明实际消费的 UV 参数，现装模型直接发布已解码的分层操作数。
    bool project_material_uv_fields(const materials::Declaration &,
        const MaterialPacket &, const MaterialDemand &, NativeMaterialBindings &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
