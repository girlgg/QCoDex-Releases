#pragma once
#include <qcodex/render/pass_renderer.hpp>
namespace qcodex::render {
    /**
     * @brief 每个完整路径样本的相机屏幕处理：材料方提供真实发布和 resolve，Render 随后提交历史均值。
     * @note 资源仅属本视图；处理阶段复用本次成功记录的帧序号，不重释路径样本序号。
     */
    struct RaySampleProcessing {
        /// @brief 与 path_common.hlsl 对应的真实 GPU 结构步长；不含原生私有 packet。
        static constexpr std::uint64_t split_state_bytes = 48, sample_bytes = 96;
        /// @brief 材料方声明的真实共享处理组，不解析来源游戏的私有选择器。
        std::string group;
        /// @brief 48 字节每 tile 像素分量状态、96 字节每视口像素载荷、正显示深度及 resolve 四层图像的资源键。
        std::string split_states, samples, depth, resolved;
        /// @brief 全部 tile 完成后的 typed 发布、深度准备及 resolve；由调度者为每个路径样本标记预算边界。
        std::vector<RenderPass> complete;
    };
    /** @brief 收集实际入口，重建入口在材质反射确认资源需求后准备；名称只用于诊断。 */
    enum class ViewShaderSelection {
        surfaces,
        opaque_reconstruction
    };
    bool view_shader_requests(const PassPlan &,
        std::vector<shader::Request> &,
        diagnostics::Failure &,
        std::stop_token,
        ViewShaderSelection = ViewShaderSelection::surfaces);
} // namespace qcodex::render
