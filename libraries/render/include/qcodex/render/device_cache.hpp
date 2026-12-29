#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/graphics_pipeline.hpp>
#include <stop_token>
#include <qcodex/render/denoise.hpp>

namespace qcodex::render {
    class PassResource;
    class PassRenderer;
    struct ImmutableResourceAllocation;
    /**
     * @brief 原生设备对象缓存计数；build_ns/wait_ns 为纳秒，entries/pending 为当前数量。
     */
    struct NativeCacheStatistics {
        std::uint64_t hits = 0, misses = 0, builds = 0, failed = 0, cancelled = 0, waits = 0, build_ns = 0, wait_ns = 0,
                      retired = 0;
        std::size_t entries = 0, pending = 0;
    };
    /**
     * @brief shader、program、graphics 与 compute 各类不可变设备对象的缓存统计。
     */
    struct DeviceCacheStatistics {
        NativeCacheStatistics shaders, programs, graphics, compute;
    };
    /**
     * @brief 按实际 Vulkan Context 显式装配并共享不可变设备对象。
     * @note 缓存对象保留 Context，不保留本缓存；Context 不反向持有缓存。
     * 可变 descriptor、图像状态和帧上传仍由各文档持有，不能经本缓存混用。
     */
    class DeviceCache final {
    public:
        explicit DeviceCache(std::shared_ptr<vulkan::Context>);
        ~DeviceCache();
        DeviceCache(const DeviceCache &) = delete;
        const std::shared_ptr<vulkan::Context> &context() const;
        /**
         * @brief 获取或构造本 Context 的 shader module，失败或取消通过诊断报告。
         */
        bool shader(const shader::SharedArtifact &,
            std::shared_ptr<ShaderModule> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /**
         * @brief 按实际编译产物获取共享 program，保留其所依赖的 shader 所有权。
         */
        bool program(std::vector<shader::SharedArtifact>,
            std::shared_ptr<Program> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /**
         * @brief 按 program 和完整 GraphicsState 获取共享 graphics pipeline。
         */
        bool graphics(std::shared_ptr<const Program>,
            GraphicsState,
            std::shared_ptr<GraphicsPipeline> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /**
         * @brief 获取 program 对应的共享 compute pipeline。
         */
        bool compute(std::shared_ptr<const Program>,
            std::shared_ptr<ComputePipeline> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /**
         * @brief 首次实际降噪准备时探测并缓存本 Context 的能力；线程间串行探测。
         * @note 返回副本不借用设备；缓存随实际 Context 的缓存所有者销毁，不用于设置属性读取。
         */
        std::array<DenoiserCapability, 2> denoisers();
        DeviceCacheStatistics statistics() const;

    private:
        friend class PassRenderer;
        friend struct PreparedPassPlan;
        bool immutable_resource_key(const PassResource &, std::string &, diagnostics::Failure &, std::stop_token);
        std::shared_ptr<const ImmutableResourceAllocation> reuse_resource(const std::string &);
        void share_resource(const std::string &, std::shared_ptr<const ImmutableResourceAllocation>);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::render
