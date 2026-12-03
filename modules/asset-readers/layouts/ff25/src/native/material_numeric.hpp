#pragma once
#include <qcodex/materials/declaration_values.hpp>
#include "material_bindings.hpp"
namespace qcodex::asset_readers::ff25::native {
    // Implemented numeric part of native preparation; other programme inputs
    // must also be prepared before the caller publishes a drawable instance.
    enum class MaterialFloatEncoding {
        f32,
        half,
        packed3,
        u8,
        unorm8,
        affine
    };
    bool material_float_value(fastfile::ByteSpan,
        std::size_t lane,
        MaterialFloatEncoding,
        float &operation_output,
        MaterialError &operation_failure);
    bool validate_material_numeric_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_numeric_record(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        MaterialError &operation_failure);
    bool validate_material_float_record(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool project_material_numeric(const materials::Declaration &schema,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        NativeMaterialBindings &,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
