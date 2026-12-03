#pragma once
#include "material_numeric.hpp"
namespace qcodex::asset_readers::ff25::native {
    bool validate_material_lobe_operands(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_local_operands(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
