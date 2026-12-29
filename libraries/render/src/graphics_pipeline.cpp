#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/graphics_pipeline.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <algorithm>
#include <bit>
#include <cmath>

namespace qcodex::render {
    namespace {
        void integer(std::string &key, std::uint64_t value) {
            for (int index = 0; index < 8; ++index) {
                key += static_cast<char>(value & 255);
                value >>= 8;
            }
        }
        void number(std::string &key, float value) {
            integer(key, std::bit_cast<std::uint32_t>(value));
        }
        void stencil_key(std::string &key, const StencilFace &face) {
            integer(key, face.fail);
            integer(key, face.pass);
            integer(key, face.depth_fail);
            integer(key, face.compare);
        }
        bool identity(const Program &program,
            const GraphicsState &state,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            std::string key = "qcodex-graphics/2;";
            key += program.key();
            integer(key, state.vertices.size());
            for (const auto &value : state.vertices) {
                integer(key, value.binding);
                integer(key, value.stride);
                integer(key, value.inputRate);
            }
            integer(key, state.attributes.size());
            for (const auto &value : state.attributes) {
                integer(key, value.location);
                integer(key, value.binding);
                integer(key, value.format);
                integer(key, value.offset);
            }
            integer(key, state.topology);
            integer(key, state.primitive_restart);
            integer(key, state.polygon);
            integer(key, state.cull);
            integer(key, state.front);
            integer(key, state.depth_format);
            integer(key, state.stencil_format);
            integer(key, state.depth_test);
            integer(key, state.depth_write);
            integer(key, state.depth_compare);
            number(key, state.depth_bias_constant);
            number(key, state.depth_bias_slope);
            integer(key, state.stencil.has_value());
            if (state.stencil) {
                stencil_key(key, state.stencil->front);
                stencil_key(key, state.stencil->back);
                integer(key, state.stencil->read_mask);
                integer(key, state.stencil->write_mask);
            }
            integer(key, state.colors.size());
            for (const auto &target : state.colors) {
                integer(key, target.format);
                const auto &blend = target.blend;
                integer(key, blend.blendEnable);
                integer(key, blend.srcColorBlendFactor);
                integer(key, blend.dstColorBlendFactor);
                integer(key, blend.colorBlendOp);
                integer(key, blend.srcAlphaBlendFactor);
                integer(key, blend.dstAlphaBlendFactor);
                integer(key, blend.alphaBlendOp);
                integer(key, blend.colorWriteMask);
            }
            integer(key, state.samples);
            for (auto mask : state.sample_mask) {
                integer(key, mask);
            }
            integer(key, state.sample_shading);
            number(key, state.minimum_sample_shading);
            integer(key, state.alpha_to_coverage);
            for (auto value : state.blend_constants) {
                number(key, value);
            }
            std::string read_1;
            if (!crypto::sha256(std::as_bytes(std::span(key)), read_1, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        bool dual_factor(VkBlendFactor value) {
            return value >= VK_BLEND_FACTOR_SRC1_COLOR && value <= VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
        }
        VkStencilOpState stencil_face(const StencilFace &value, const StencilState &state) {
            return {value.fail, value.pass, value.depth_fail, value.compare, state.read_mask, state.write_mask, 0};
        }
        bool vertex_interface(const Program &program, GraphicsState &state, diagnostics::Failure &operation_failure) {
            const shader::Reflection *read_1;
            if (!program.reflection(shader::Stage::vertex, read_1, operation_failure)) {
                return false;
            }
            const auto &inputs = read_1->inputs;
            std::erase_if(state.attributes, [&](const auto &attribute) {
                return std::ranges::none_of(inputs, [&](const auto &input) {
                    return input.location && *input.location == attribute.location;
                });
            });
            std::erase_if(state.vertices, [&](const auto &binding) {
                return std::ranges::none_of(state.attributes, [&](const auto &attribute) {
                    return attribute.binding == binding.binding;
                });
            });
            std::ranges::sort(state.vertices, {}, &VkVertexInputBindingDescription::binding);
            std::ranges::sort(state.attributes, {}, &VkVertexInputAttributeDescription::location);

            return true;
        }
    } // namespace
    bool graphics_pipeline_key(const Program &program,
        GraphicsState state,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Render::GraphicsKey);
        if (!vertex_interface(program, state, operation_failure)) {
            return false;
        }

        std::string read_1;
        if (!identity(program, state, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    GraphicsPipeline::GraphicsPipeline() {}
    bool GraphicsPipeline::open(std::shared_ptr<const Program> program,
        GraphicsState state,
        std::shared_ptr<GraphicsPipeline> &operation_output,
        diagnostics::Failure &operation_failure) {
        auto value = std::shared_ptr<GraphicsPipeline>(new GraphicsPipeline());
        if (!value->initialize(std::move(program), std::move(state), operation_failure)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool GraphicsPipeline::initialize(
        std::shared_ptr<const Program> program, GraphicsState state, diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Render::InitializeGraphics);
        this->program = std::move(program);
        pipeline_state = std::move(state);
        auto &value = pipeline_state;
        if (!this->program || this->program->is_compute() ||
            (this->program->is_vertex_only() &&
                (!value.colors.empty() || value.depth_format == VK_FORMAT_UNDEFINED || !value.depth_write ||
                    value.alpha_to_coverage))) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.graphics-pipeline.invalid_attachment_shader_stages")};
            return false;
        }
        const auto context = this->program->context();
        const auto &limits = context->info().limits;
        const auto &features = context->info().features;
        // SampleId and Sample interpolation in SPIR-V already require sample-rate
        // invocations. Preserve the caller's fixed state, matching the original
        // Vulkan pipeline instead of additionally forcing sampleShadingEnable.
        if (!std::has_single_bit(static_cast<std::uint32_t>(value.samples)) ||
            value.colors.size() > limits.maxColorAttachments || !std::isfinite(value.minimum_sample_shading) ||
            value.minimum_sample_shading < 0 || value.minimum_sample_shading > 1) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.graphics-pipeline.invalid_graphics_attachment_sample_state")};
            return false;
        }
        if ((value.depth_test || value.depth_write) && value.depth_format == VK_FORMAT_UNDEFINED) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.graphics-pipeline.depth_state_requires_a_depth_attachment_format")};
            return false;
        }
        if (value.stencil && value.stencil_format == VK_FORMAT_UNDEFINED) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.graphics-pipeline.stencil_state_requires_a_stencil_attachment_format")};
            return false;
        }
        if ((value.sample_shading && !features.sampleRateShading) ||
            (value.polygon != VK_POLYGON_MODE_FILL && !features.fillModeNonSolid)) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.graphics-pipeline.required_native_rasterization_feature_is_unavailable")};
            return false;
        }
        for (const auto &target : value.colors) {
            const auto &blend = target.blend;
            if (blend.blendEnable &&
                !(context->format_properties(target.format).optimalTilingFeatures &
                    VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message(
                        "message.graphics-pipeline.native_color_format_does_not_support_attachment_blending")};
                return false;
            }
            if (blend.blendEnable && !features.dualSrcBlend &&
                (dual_factor(blend.srcColorBlendFactor) || dual_factor(blend.dstColorBlendFactor) ||
                    dual_factor(blend.srcAlphaBlendFactor) || dual_factor(blend.dstAlphaBlendFactor))) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.graphics-pipeline.dual_source_blending_is_unavailable")};
                return false;
            }
        }
        if (!vertex_interface(*this->program, value, operation_failure)) {
            return false;
        }

        std::string read_1;
        if (!identity(*this->program, value, read_1, operation_failure)) {
            return false;
        }
        pipeline_key = std::move(read_1);
        std::array<VkPipelineShaderStageCreateInfo, 2> stages;
        if (!this->program->stage(shader::Stage::vertex, stages[0], operation_failure)) {
            return false;
        }
        const auto stage_count = this->program->is_vertex_only() ? 1u : 2u;
        if (stage_count == 2 && !this->program->stage(shader::Stage::fragment, stages[1], operation_failure)) {
            return false;
        }
        VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertex.vertexBindingDescriptionCount = static_cast<std::uint32_t>(value.vertices.size());
        vertex.pVertexBindingDescriptions = value.vertices.data();
        vertex.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(value.attributes.size());
        vertex.pVertexAttributeDescriptions = value.attributes.data();
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = value.topology;
        assembly.primitiveRestartEnable = value.primitive_restart;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = value.polygon;
        raster.cullMode = value.cull;
        raster.frontFace = value.front;
        raster.depthBiasEnable = value.depth_bias_constant != 0.0f || value.depth_bias_slope != 0.0f;
        raster.depthBiasConstantFactor = value.depth_bias_constant;
        raster.depthBiasSlopeFactor = value.depth_bias_slope;
        raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = value.samples;
        samples.sampleShadingEnable = value.sample_shading;
        samples.minSampleShading = value.minimum_sample_shading;
        samples.pSampleMask = value.sample_mask.data();
        samples.alphaToCoverageEnable = value.alpha_to_coverage;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = value.depth_test || value.depth_write;
        depth.depthWriteEnable = value.depth_write;
        depth.depthCompareOp = value.depth_test ? value.depth_compare : VK_COMPARE_OP_ALWAYS;
        if (value.stencil) {
            depth.stencilTestEnable = VK_TRUE;
            depth.front = stencil_face(value.stencil->front, *value.stencil);
            depth.back = stencil_face(value.stencil->back, *value.stencil);
        }
        std::vector<VkFormat> formats;
        std::vector<VkPipelineColorBlendAttachmentState> attachments;
        for (const auto &color : value.colors) {
            formats.push_back(color.format);
            attachments.push_back(color.blend);
        }
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = static_cast<std::uint32_t>(attachments.size());
        blend.pAttachments = attachments.data();
        std::ranges::copy(value.blend_constants, blend.blendConstants);
        std::vector<VkDynamicState> dynamic_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        if (value.stencil) {
            dynamic_states.push_back(VK_DYNAMIC_STATE_STENCIL_REFERENCE);
        }
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamic_states.size());
        dynamic.pDynamicStates = dynamic_states.data();
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = static_cast<std::uint32_t>(formats.size());
        rendering.pColorAttachmentFormats = formats.data();
        rendering.depthAttachmentFormat = value.depth_format;
        rendering.stencilAttachmentFormat = value.stencil_format;
        VkGraphicsPipelineCreateInfo create{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        create.pNext = &rendering;
        create.stageCount = stage_count;
        create.pStages = stages.data();
        create.pVertexInputState = &vertex;
        create.pInputAssemblyState = &assembly;
        create.pViewportState = &viewport;
        create.pRasterizationState = &raster;
        create.pMultisampleState = &samples;
        create.pDepthStencilState = &depth;
        create.pColorBlendState = &blend;
        create.pDynamicState = &dynamic;
        create.layout = this->program->layout();
        if (!vulkan::status(context->create_graphics_pipeline(create, this->pipeline),
                qcodex::localization::message("message.graphics-pipeline.create_reflected_graphics_pipeline"),
                operation_failure)) {
            return false;
        }

        context->name_object(VK_OBJECT_TYPE_PIPELINE,
            reinterpret_cast<std::uint64_t>(this->pipeline),
            std::string(this->program->key()).c_str());
        return true;
    }
    GraphicsPipeline::~GraphicsPipeline() {
        if (this->pipeline) {
            this->program->context()->api().vkDestroyPipeline(
                this->program->context()->device(), this->pipeline, nullptr);
        }
    }
    bool GraphicsPipeline::bind(VkCommandBuffer commands,
        const Bindings &bindings,
        VkExtent2D size,
        diagnostics::Failure &operation_failure,
        std::uint32_t reference) const {
        if (&bindings.program() != this->program.get()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.graphics-pipeline.graphics_descriptors_belong_to_a_different_program")};
            return false;
        }
        if (!bindings.bind(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, operation_failure)) {
            return false;
        }

        bind_state(commands, size, reference);
        return true;
    }
    void GraphicsPipeline::bind_state(VkCommandBuffer commands, VkExtent2D size, std::uint32_t reference) const {
        const auto &vk = this->program->context()->api();
        vk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->pipeline);
        VkViewport viewport{
            0, static_cast<float>(size.height), static_cast<float>(size.width), -static_cast<float>(size.height), 0, 1};
        const VkRect2D scissor{{0, 0}, size};
        vk.vkCmdSetViewport(commands, 0, 1, &viewport);
        vk.vkCmdSetScissor(commands, 0, 1, &scissor);
        if (pipeline_state.stencil) {
            vk.vkCmdSetStencilReference(commands, VK_STENCIL_FACE_FRONT_AND_BACK, reference);
        }
    }
} // namespace qcodex::render
