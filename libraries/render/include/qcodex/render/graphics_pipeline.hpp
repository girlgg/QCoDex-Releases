#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/program.hpp>

namespace qcodex::render {
    /**
     * @brief 颜色附件格式及其 Vulkan 混合状态。
     */
    struct ColorTarget {
        VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
        VkPipelineColorBlendAttachmentState blend{VK_FALSE,
            VK_BLEND_FACTOR_ONE,
            VK_BLEND_FACTOR_ZERO,
            VK_BLEND_OP_ADD,
            VK_BLEND_FACTOR_ONE,
            VK_BLEND_FACTOR_ZERO,
            VK_BLEND_OP_ADD,
            0xf};
    };
    /**
     * @brief 模板正面或背面的比较与更新操作。
     */
    struct StencilFace {
        VkStencilOp fail = VK_STENCIL_OP_KEEP, pass = VK_STENCIL_OP_KEEP, depth_fail = VK_STENCIL_OP_KEEP;
        VkCompareOp compare = VK_COMPARE_OP_ALWAYS;
    };
    /**
     * @brief 模板两面状态及读写掩码。
     */
    struct StencilState {
        StencilFace front, back;
        std::uint32_t read_mask = 0xff, write_mask = 0xff;
    };
    /**
     * @brief 参与 graphics pipeline 身份的完整顶点、光栅、深度和附件状态。
     */
    struct GraphicsState {
        std::vector<VkVertexInputBindingDescription> vertices;
        std::vector<VkVertexInputAttributeDescription> attributes;
        VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        bool primitive_restart = false;
        VkPolygonMode polygon = VK_POLYGON_MODE_FILL;
        VkCullModeFlags cull = VK_CULL_MODE_NONE;
        VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        VkFormat depth_format = VK_FORMAT_UNDEFINED, stencil_format = VK_FORMAT_UNDEFINED;
        bool depth_test = false, depth_write = false;
        VkCompareOp depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
        /** @brief 固定光栅偏置，常量为深度格式单位，斜率针对实际视图深度方向。 */
        float depth_bias_constant = 0.0f, depth_bias_slope = 0.0f;
        std::optional<StencilState> stencil;
        std::vector<ColorTarget> colors;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
        std::array<VkSampleMask, 2> sample_mask{~0u, ~0u};
        bool sample_shading = false, alpha_to_coverage = false;
        float minimum_sample_shading = 1.0f;
        std::array<float, 4> blend_constants{};
    };
    bool graphics_pipeline_key(
        const Program &, GraphicsState, std::string &operation_output, diagnostics::Failure &operation_failure);
    /**
     * @brief 共享不可变原生 graphics pipeline，保持 program 及实际 Context 的寿命。
     * @note 不可变 dynamic-rendering pipeline；键包含源码、入口、ABI 和全部有效固定状态，顶点输入采用已编译接口，原生对象绑定实际设备。
     */
    class GraphicsPipeline final {
    public:
        static bool open(std::shared_ptr<const Program> program,
            GraphicsState state,
            std::shared_ptr<GraphicsPipeline> &operation_output,
            diagnostics::Failure &operation_failure);
        ~GraphicsPipeline();
        GraphicsPipeline(const GraphicsPipeline &) = delete;
        GraphicsPipeline &operator=(const GraphicsPipeline &) = delete;
        bool bind(VkCommandBuffer commands,
            const Bindings &bindings,
            VkExtent2D size,
            diagnostics::Failure &operation_failure,
            std::uint32_t stencil_reference = 0) const;
        /** @brief 录制固定 pipeline 及动态视口；descriptor 由调用方在同一命令内另行绑定。 */
        void bind_state(VkCommandBuffer commands, VkExtent2D size, std::uint32_t stencil_reference = 0) const;
        std::string_view key() const {
            return pipeline_key;
        }
        const GraphicsState &state() const {
            return pipeline_state;
        }

    private:
        GraphicsPipeline();
        bool initialize(
            std::shared_ptr<const Program> program, GraphicsState state, diagnostics::Failure &operation_failure);
        std::shared_ptr<const Program> program;
        GraphicsState pipeline_state;
        VkPipeline pipeline = VK_NULL_HANDLE;
        std::string pipeline_key;
    };
} // namespace qcodex::render
