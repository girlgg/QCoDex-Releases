#include <qcodex/materials/declaration_values.hpp>
// Instance and source preparation remain separate; a valid record alone does not publish a drawable material.
#include "material_preparation.hpp"
#include "material_coordinates.hpp"
#include "material_geometry.hpp"
#include "material_images.hpp"
#include "material_layers.hpp"
#include "material_numeric.hpp"
#include "material_operands.hpp"
#include "material_outputs.hpp"
#include "material_passes.hpp"
#include "material_words.hpp"

namespace qcodex::asset_readers::ff25::native {
    bool validate_material_program_inputs(const materials::Declaration &schema,
        const materials::Declaration &contract,
        MaterialError &operation_failure) {
        if (!validate_material_uv_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_geometry_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_output_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_image_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_pass_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_layer_plan(schema, contract, operation_failure)) {
            return false;
        }
        if (!validate_material_word_plan(schema, contract, operation_failure)) {
            return false;
        }
        return validate_material_numeric_plan(schema, contract, operation_failure);
    }
    bool validate_material_record(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialDemand &demand,
        std::optional<std::uint32_t> technique,
        std::span<const std::uint32_t> formats,
        MaterialError &operation_failure) {
        if (!validate_material_passes(raw, demand.contract(), technique, operation_failure)) {
            return false;
        }
        if (!validate_material_lobes(demand, operation_failure)) {
            return false;
        }
        bool read_1;
        if (!demand.requires_record(read_1, operation_failure)) {
            return false;
        }

        if (!std::move(read_1)) {
            return true;
        }
        if (!validate_material_layer_extent(demand, operation_failure)) {
            return false;
        }
        if (!validate_material_coverage_selector(demand, operation_failure)) {
            return false;
        }
        if (!packet.validate_record(operation_failure)) {
            return false;
        }
        if (!validate_material_scalar_inputs(raw, packet, demand, technique, operation_failure)) {
            return false;
        }
        if (!validate_material_curve_record(packet, demand, formats, operation_failure)) {
            return false;
        }
        if (!validate_material_numeric_record(raw, packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_file_uv(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_float_record(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_vertex_passes(raw, packet, demand, technique, operation_failure)) {
            return false;
        }
        if (!validate_material_surface_fade(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_coverage_uv(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_uv_transform(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_layer_outputs(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_auxiliary(packet, demand, operation_failure)) {
            return false;
        }
        if (!validate_material_pass_outputs(demand, operation_failure)) {
            return false;
        }
        if (!validate_material_lobe_operands(packet, demand, operation_failure)) {
            return false;
        }
        return validate_material_local_operands(packet, demand, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native
