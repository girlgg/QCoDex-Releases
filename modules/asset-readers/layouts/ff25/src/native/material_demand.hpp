#pragma once
#include "material_packet.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <array>
#include <map>

namespace qcodex::asset_readers::ff25::native {
    bool material_input_data(
        const std::optional<material::ProviderInputs> &, materials::Declaration &, MaterialError &);
    bool material_selected_resource(std::uint8_t,
        std::uint32_t declared_layer,
        std::uint32_t selected_layer,
        bool texture,
        std::uint8_t &operation_output,
        MaterialError &operation_failure);
    struct MaterialSurfaceControls {
        std::uint32_t layer_partition;
        bool opaque, visibility, optical_accumulation, depth_response, bindless_texture_mix;
        bool albedo_diffusion, backface_tangent_flip, coverage_vertex_fade, coverage_alpha_override;
    };
    // Demand from one explicit provider input contract. The caller must supply
    // the effective compiled-source contract before publishing a final instance.
    class MaterialDemand final {
    public:
        MaterialDemand(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            bool validate_unconsumed_base_gate = true)
            : raw(raw), packet(packet), validate_unconsumed_base_gate(validate_unconsumed_base_gate) {}
        bool initialize(const std::optional<material::ProviderInputs> &inputs, MaterialError &operation_failure);
        bool texture_active(
            std::uint32_t layer, std::string_view role, bool &operation_output, MaterialError &operation_failure) const;
        bool word_active(std::uint8_t resource, bool &operation_output, MaterialError &operation_failure) const;
        bool layer_active(std::uint32_t, bool &operation_output, MaterialError &operation_failure) const;
        /** @brief 当前启用层的 MFP 系数是否非零；bit16 与 R86.z 的独立缩放字节共同决定有效需求。 */
        bool mean_free_path_nonzero(std::uint32_t layer, bool &output, MaterialError &failure) const;
        bool guarded_layers() const {
            return activation != "execution_enabled";
        }
        bool control_words(std::uint32_t layer,
            std::array<std::uint32_t, 4> &operation_output,
            MaterialError &operation_failure) const {
            std::array<std::uint32_t, 4> validation_value;
            if (!words(layer, validation_value, operation_failure)) {
                return false;
            }
            operation_output = std::move(validation_value);
            return true;
        }
        const materials::Declaration &contract() const {
            return input_contract;
        }
        bool requires_record(bool &operation_output, MaterialError &operation_failure) const;
        std::uint32_t layer_count() const {
            return layers;
        }
        /** @brief 已选原生程序是否要求核对未启用的底层门控图预读取。 */
        bool validates_unconsumed_base_gate() const {
            return validate_unconsumed_base_gate;
        }
        bool emission(std::uint32_t, bool &operation_output, MaterialError &operation_failure) const;
        bool side_colour(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {
            const std::vector<MaterialDemand::Side> *values;
            if (!side(values, operation_failure)) {
                return false;
            }
            if (layer >= values->size()) {
                operation_failure = MaterialError(MaterialInputError{
                    MaterialFailure::invalid_operand, "side_layer", "Layer is outside the material side plan"});
                return false;
            }
            operation_output = (*values)[layer].colour;
            return true;
        }
        bool side_shape_consumed(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {
            const std::vector<MaterialDemand::Side> *values;
            if (!side(values, operation_failure)) {
                return false;
            }
            if (layer >= values->size()) {
                operation_failure = MaterialError(MaterialInputError{
                    MaterialFailure::invalid_operand, "side_layer", "Layer is outside the material side plan"});
                return false;
            }
            operation_output = (*values)[layer].shape;
            return true;
        }
        bool weight_height(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {
            std::optional<MaterialDemand::Weight> input;
            if (!weight(layer, input, operation_failure)) {
                return false;
            }
            operation_output = input && input->height;
            return true;
        }
        bool height_affine(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const;
        bool local_uv_sampled(
            std::uint32_t layer, std::string_view role, bool &operation_output, MaterialError &operation_failure) const;
        bool uv_consumed(std::uint32_t, bool &operation_output, MaterialError &operation_failure) const;
        bool atlas_phase(std::uint32_t, bool &operation_output, MaterialError &operation_failure) const;
        bool partition_layer(std::optional<std::uint32_t> &operation_output, MaterialError &operation_failure) const;
        bool coverage_kind(std::optional<std::uint32_t> &operation_output, MaterialError &operation_failure) const;
        bool image_input_active(
            const materials::Declaration &image, bool &operation_output, MaterialError &operation_failure) const {
            return image_active(image, operation_output, operation_failure);
        }
        bool surface_controls(MaterialSurfaceControls &operation_output, MaterialError &operation_failure) const;
        struct Weight {
            bool initial = false, mask = false, height = false, instance_scale = false, thresholded_mask = false,
                 view = false;
        };
        struct Transport {
            bool ready = false, thickness = false, mfp = false;
        };
        bool weight_controls(
            std::uint32_t layer, std::optional<Weight> &operation_output, MaterialError &operation_failure) const {
            return weight(layer, operation_output, operation_failure);
        }
        bool transport_plan(const std::vector<Transport> *&operation_output, MaterialError &operation_failure) const {
            return transport(operation_output, operation_failure);
        }
        bool transport_ready_possible(bool &operation_output, MaterialError &operation_failure) const {

            const std::vector<MaterialDemand::Transport> *transport_values;
            if (!transport(transport_values, operation_failure)) {
                return false;
            }

            operation_output = can_prepare_transport;
            return true;
        }
        bool side_output_possible(bool &operation_output, MaterialError &operation_failure) const {

            const std::vector<MaterialDemand::Side> *side_values;
            if (!side(side_values, operation_failure)) {
                return false;
            }

            operation_output = can_produce_side_output;
            return true;
        }
        bool smoothness_consumed(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {
            if (surface_demand.empty()) {
                operation_output = bool(true);
                return true;
            }
            MaterialDemand::Surface value;
            if (!surface(layer, value, operation_failure)) {
                return false;
            }
            operation_output = value.smoothness;
            return true;
        }
        bool frame_consumed(std::uint32_t layer, bool &operation_output, MaterialError &operation_failure) const {
            if (surface_demand.empty()) {
                operation_output = bool(true);
                return true;
            }
            MaterialDemand::Surface value;
            if (!surface(layer, value, operation_failure)) {
                return false;
            }
            operation_output = value.frame;
            return true;
        }
        bool side_shape(
            std::uint32_t layer, std::optional<float> &operation_output, MaterialError &operation_failure) const;

    private:
        struct Surface {
            bool colour = false, normal = false, smoothness = false, tint = false, emission = false, frame = false;
        };
        struct Side {
            bool colour = false, shape = false, amount = false, retro = false, sampled = false;
        };
        bool words(
            std::uint32_t, std::array<std::uint32_t, 4> &operation_output, MaterialError &operation_failure) const;
        bool active(std::uint32_t material, std::uint32_t execution) const;
        bool image_active(
            const materials::Declaration &, bool &operation_output, MaterialError &operation_failure) const;
        bool surface(std::uint32_t, Surface &operation_output, MaterialError &operation_failure) const;
        bool weight(std::uint32_t, std::optional<Weight> &operation_output, MaterialError &operation_failure) const;
        bool encoded_diffusion(bool &operation_output, MaterialError &operation_failure) const;
        bool transport(const std::vector<Transport> *&operation_output, MaterialError &operation_failure) const;
        bool side(const std::vector<Side> *&operation_output, MaterialError &operation_failure) const;
        const material_evidence::MaterialSnapshot &raw;
        const MaterialPacket &packet;
        bool validate_unconsumed_base_gate;
        materials::Declaration input_contract;
        std::uint32_t layers, execution_bit = 13;
        /// @brief 第一层控制字的原常量编号，其余层沿此格式的常量步长取值。
        std::uint8_t layer_control_resource = 85;
        std::string activation, surface_demand;
        mutable std::map<std::uint32_t, std::array<std::uint32_t, 4>> controls;
        mutable std::optional<std::vector<Transport>> transport_demand;
        mutable std::optional<std::vector<Side>> side_demand;
        mutable bool can_prepare_transport = false, can_produce_side_output = false;
    };
} // namespace qcodex::asset_readers::ff25::native
