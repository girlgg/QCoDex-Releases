#include <qcodex/localization/message.hpp>
#include <qcodex/materials/instance.hpp>

namespace qcodex::materials {
    namespace {
        bool compare(material::Compare op, VkCompareOp &operation_output, diagnostics::Failure &operation_failure) {
            switch (op) {
            case material::Compare::never: {
                operation_output = VK_COMPARE_OP_NEVER;
                return true;
            }
            case material::Compare::less: {
                operation_output = VK_COMPARE_OP_LESS;
                return true;
            }
            case material::Compare::equal: {
                operation_output = VK_COMPARE_OP_EQUAL;
                return true;
            }
            case material::Compare::less_equal: {
                operation_output = VK_COMPARE_OP_LESS_OR_EQUAL;
                return true;
            }
            case material::Compare::greater: {
                operation_output = VK_COMPARE_OP_GREATER;
                return true;
            }
            case material::Compare::not_equal: {
                operation_output = VK_COMPARE_OP_NOT_EQUAL;
                return true;
            }
            case material::Compare::greater_equal: {
                operation_output = VK_COMPARE_OP_GREATER_OR_EQUAL;
                return true;
            }
            case material::Compare::always: {
                operation_output = VK_COMPARE_OP_ALWAYS;
                return true;
            }
            }
            operation_failure = diagnostics::Failure{"invalid_material_state",
                qcodex::localization::message("message.render-state.unknown_depth_stencil_comparison")};
            return false;
        }
        bool stencil_op(
            material::StencilOp op, VkStencilOp &operation_output, diagnostics::Failure &operation_failure) {
            switch (op) {
            case material::StencilOp::keep: {
                operation_output = VK_STENCIL_OP_KEEP;
                return true;
            }
            case material::StencilOp::zero: {
                operation_output = VK_STENCIL_OP_ZERO;
                return true;
            }
            case material::StencilOp::replace: {
                operation_output = VK_STENCIL_OP_REPLACE;
                return true;
            }
            case material::StencilOp::increment_clamp: {
                operation_output = VK_STENCIL_OP_INCREMENT_AND_CLAMP;
                return true;
            }
            case material::StencilOp::decrement_clamp: {
                operation_output = VK_STENCIL_OP_DECREMENT_AND_CLAMP;
                return true;
            }
            case material::StencilOp::invert: {
                operation_output = VK_STENCIL_OP_INVERT;
                return true;
            }
            case material::StencilOp::increment_wrap: {
                operation_output = VK_STENCIL_OP_INCREMENT_AND_WRAP;
                return true;
            }
            case material::StencilOp::decrement_wrap: {
                operation_output = VK_STENCIL_OP_DECREMENT_AND_WRAP;
                return true;
            }
            }
            operation_failure = diagnostics::Failure{"invalid_material_state",
                qcodex::localization::message("message.render-state.unknown_stencil_operation")};
            return false;
        }
        bool stencil_face(const material::StencilFace &face,
            render::StencilFace &operation_output,
            diagnostics::Failure &operation_failure) {
            VkStencilOp read_1;
            if (!stencil_op(face.fail, read_1, operation_failure)) {
                return false;
            }
            VkStencilOp read_2;
            if (!stencil_op(face.pass, read_2, operation_failure)) {
                return false;
            }
            VkStencilOp read_3;
            if (!stencil_op(face.depth_fail, read_3, operation_failure)) {
                return false;
            }
            VkCompareOp read_4;
            if (!compare(face.compare, read_4, operation_failure)) {
                return false;
            }
            operation_output =
                render::StencilFace{std::move(read_1), std::move(read_2), std::move(read_3), std::move(read_4)};
            return true;
        }
        material::DepthStencilState legacy_depth(material::DepthMode mode) {
            return {mode != material::DepthMode::disabled,
                mode == material::DepthMode::read_write,
                mode == material::DepthMode::disabled ? material::Compare::always : material::Compare::less_equal,
                {}};
        }
    } // namespace
    bool graphics_depth_stencil(const material::DepthStencilState &depth,
        render::GraphicsState &target,
        diagnostics::Failure &operation_failure) {
        target.depth_test = depth.depth_test;
        target.depth_write = depth.depth_write;
        VkCompareOp read_1;
        if (!compare(depth.compare, read_1, operation_failure)) {
            return false;
        }
        target.depth_compare = read_1;
        target.stencil.reset();
        if (depth.stencil) {
            render::StencilFace read_2;
            if (!stencil_face(depth.stencil->front, read_2, operation_failure)) {
                return false;
            }
            render::StencilFace read_3;
            if (!stencil_face(depth.stencil->back, read_3, operation_failure)) {
                return false;
            }
            target.stencil = render::StencilState{
                std::move(read_2), std::move(read_3), depth.stencil->read_mask, depth.stencil->write_mask};
        }
        return true;
    }
    bool graphics_state(const Instance &instance,
        render::GraphicsState target,
        render::GraphicsState &operation_output,
        diagnostics::Failure &operation_failure,
        MaterialPass pass) {
        auto blend = instance.state.blend;
        auto depth = instance.state.depth_stencil.value_or(legacy_depth(instance.state.depth));
        bool two_sided = instance.state.two_sided;
        const auto accumulation = instance.program->instance_schema.accumulation_mode;
        const bool debug_surface = accumulation &&
            (*accumulation == AccumulationMode::additive || *accumulation == AccumulationMode::additive_surface);
        if (pass == MaterialPass::wire) {
            blend = BlendEquation::alpha;
            two_sided = true;
            depth = legacy_depth(material::DepthMode::read_only);
        } else if (pass == MaterialPass::accumulation) {
            if (!accumulation) {
                operation_failure = diagnostics::Failure{"invalid_material_state",
                    qcodex::localization::message("message.render-state.material_has_no_mrt_processing_stage")};
                return false;
            }
            blend = *accumulation == AccumulationMode::opaque_processing ? BlendEquation::disabled
                                                                         : BlendEquation::additive;
            depth = legacy_depth(material::DepthMode::read_only);
        } else if (debug_surface) {
            blend = BlendEquation::disabled;
            if (!instance.state.depth_stencil) {
                depth = legacy_depth(material::DepthMode::read_write);
            }
        }
        target.cull = two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
        if (!graphics_depth_stencil(depth, target, operation_failure)) {
            return false;
        }
        // Material depth declarations describe conventional near=0 ordering.
        // Convert only the main-view depth comparison; stencil remains integer ordering.
        switch (target.depth_compare) {
        case VK_COMPARE_OP_LESS:
            target.depth_compare = VK_COMPARE_OP_GREATER;
            break;
        case VK_COMPARE_OP_LESS_OR_EQUAL:
            target.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
            break;
        case VK_COMPARE_OP_GREATER:
            target.depth_compare = VK_COMPARE_OP_LESS;
            break;
        case VK_COMPARE_OP_GREATER_OR_EQUAL:
            target.depth_compare = VK_COMPARE_OP_LESS_OR_EQUAL;
            break;
        default:
            break;
        }

        for (auto &color : target.colors) {
            auto &attachment = color.blend;
            attachment.blendEnable = blend != BlendEquation::disabled;
            attachment.colorBlendOp = attachment.alphaBlendOp = VK_BLEND_OP_ADD;
            attachment.srcColorBlendFactor =
                blend == BlendEquation::alpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
            attachment.dstColorBlendFactor = blend == BlendEquation::disabled ? VK_BLEND_FACTOR_ZERO
                : blend == BlendEquation::additive                            ? VK_BLEND_FACTOR_ONE
                                                                              : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            attachment.dstAlphaBlendFactor = attachment.dstColorBlendFactor;
        }
        operation_output = target;
        return true;
    }
    bool sampler_description(
        const SamplerState &state, VkSamplerCreateInfo &operation_output, diagnostics::Failure &operation_failure) {
        const auto address = [](material::Address value,
                                 VkSamplerAddressMode &callback_output,
                                 diagnostics::Failure &callback_failure) -> bool {
            switch (value) {
            case material::Address::clamp: {
                callback_output = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                return true;
            }
            case material::Address::repeat: {
                callback_output = VK_SAMPLER_ADDRESS_MODE_REPEAT;
                return true;
            }
            case material::Address::mirror: {
                callback_output = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
                return true;
            }
            case material::Address::border_white: {
                callback_output = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
                return true;
            }
            }
            callback_failure = diagnostics::Failure{"invalid_material_state",
                qcodex::localization::message("message.render-state.unknown_sampler_address")};
            return false;
        };
        VkSamplerCreateInfo description{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        VkSamplerAddressMode read_1;
        if (!address(state.address_u, read_1, operation_failure)) {
            return false;
        }
        description.addressModeU = std::move(read_1);
        VkSamplerAddressMode read_2;
        if (!address(state.address_v, read_2, operation_failure)) {
            return false;
        }
        description.addressModeV = std::move(read_2);
        VkSamplerAddressMode read_3;
        if (!address(state.address_w, read_3, operation_failure)) {
            return false;
        }
        description.addressModeW = std::move(read_3);
        if (state.address_u == material::Address::border_white || state.address_v == material::Address::border_white ||
            state.address_w == material::Address::border_white) {
            description.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        }
        description.minFilter = state.min_filter == material::Filter::nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        description.magFilter = state.mag_filter == material::Filter::nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        description.mipmapMode = state.mip_filter == material::Filter::nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST
                                                                               : VK_SAMPLER_MIPMAP_MODE_LINEAR;
        if (state.max_anisotropy > 1) {
            description.anisotropyEnable = VK_TRUE;
            description.maxAnisotropy = static_cast<float>(state.max_anisotropy);
        }
        description.maxLod = 32.f;
        operation_output = std::move(description);
        return true;
    }
} // namespace qcodex::materials
