#pragma once
#include <qcodex/materials/programs.hpp>
#include "material_demand.hpp"
namespace qcodex::asset_readers::ff25::native {
    bool validate_material_pass_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_passes(const material_evidence::MaterialSnapshot &raw,
        const materials::Declaration &contract,
        std::optional<std::uint32_t> technique,
        MaterialError &operation_failure);
    bool validate_material_coverage_selector(const MaterialDemand &, MaterialError &operation_failure);
    bool validate_material_scalar_inputs(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        std::optional<std::uint32_t> technique,
        MaterialError &operation_failure);
    bool validate_material_vertex_passes(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        std::optional<std::uint32_t> technique,
        MaterialError &operation_failure);
    bool validate_material_pass_outputs(const MaterialDemand &, MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
