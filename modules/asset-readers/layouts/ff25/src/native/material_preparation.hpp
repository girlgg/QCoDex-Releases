#pragma once
#include <qcodex/materials/declaration_values.hpp>
#include "material_demand.hpp"
namespace qcodex::asset_readers::ff25::native {
    bool validate_material_program_inputs(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_record(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        std::optional<std::uint32_t> technique,
        std::span<const std::uint32_t> formats,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
