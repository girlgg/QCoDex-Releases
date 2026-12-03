#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/render/graphics_pipeline.hpp>

namespace qcodex::materials {
    using SamplerState = material::SamplerState;
    /**
     * @brief 可选场景纹理、明确视图 / 维度及声明 fallback 值。
     */
    struct TextureInput {
        std::optional<material::SceneTextureId> texture;
        material::TextureView view;
        material::TextureDimension dimension;
        std::array<std::uint8_t, 4> fallback;
        bool operator==(const TextureInput &) const = default;
    };
    /**
     * @brief 一个材质 binding 的 uniform 字节、纹理或 sampler 值。
     */
    struct Binding {
        std::uint32_t binding = 0;
        std::variant<std::vector<std::byte>, TextureInput, SamplerState> value;
        bool operator==(const Binding &) const = default;
    };
    /**
     * @brief 材质实际准备的覆盖 / 合成执行类别。
     */
    enum class AlphaMode {
        opaque,
        cutout,
        blended,
        scene_composite,
        accumulation
    };
    /**
     * @brief 原生 pipeline 使用的明确混合方程。
     */
    enum class BlendEquation {
        disabled,
        alpha,
        premultiplied_alpha,
        additive
    };
    /**
     * @brief 材质实际使用的 alpha、混合、深度及双面状态。
     */
    struct RenderState {
        AlphaMode alpha = AlphaMode::opaque;
        BlendEquation blend = BlendEquation::disabled;
        bool two_sided = false;
        material::DepthMode depth = material::DepthMode::read_write;
        std::optional<float> cutoff;
        std::optional<material::DepthStencilState> depth_stencil;
        std::uint32_t stencil_reference = 0;
    };
    /**
     * @brief 准备后的实例、共享 MaterialProgram 与实际绑定值。
     */
    struct Instance {
        material::InstanceDesc description;
        std::shared_ptr<const MaterialProgram> program;
        std::vector<Binding> bindings;
        RenderState state;
        bool accumulation_enabled = true;
        std::optional<std::vector<std::byte>> resolve_uniform, preparation_uniform;
    };
    /**
     * @brief 实例准备结果及可用的领域诊断，部分信息不冒充完整支持。
     */
    struct ResolvedInstance {
        Instance instance;
        std::optional<InstanceError> error;
    };
    /**
     * @brief 材质用于主绘制、线框或累积 pass 的明确选择。
     */
    enum class MaterialPass {
        primary,
        wire,
        accumulation
    };
    /// @note 附件 / 顶点格式和采样数仍由场景所有者提供。
    /** @brief 按准备后程序与实例合同核验射线材质；不读取几何 / 纹理、不编译 shader、不访问 GPU。
     * @param[in] path_tracing 为 false 时只要求 AO 遮挡合同，为 true 时另要求真实射线表面。
     * @param[out] failure 仅失败时有效；保留未实现的覆盖、输入或变形原因。
     */
    bool ray_material_supported(const Instance &, bool path_tracing, diagnostics::Failure &failure);
    bool graphics_state(const Instance &,
        render::GraphicsState,
        render::GraphicsState &operation_output,
        diagnostics::Failure &operation_failure,
        MaterialPass = MaterialPass::primary);
    /**
     * @brief 原样映射已解释的深度 / 模板动作，不转换深度方向。
     * @param[in,out] target 保留其它图形状态；不推断附件内容或动态参考值。
     * @param[out] operation_failure 仅失败时有效。
     */
    bool graphics_depth_stencil(
        const material::DepthStencilState &, render::GraphicsState &, diagnostics::Failure &operation_failure);
    bool sampler_description(
        const SamplerState &, VkSamplerCreateInfo &operation_output, diagnostics::Failure &operation_failure);
} // namespace qcodex::materials
