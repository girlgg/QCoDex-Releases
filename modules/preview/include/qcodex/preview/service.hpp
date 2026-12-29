#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/jobs/task.hpp>
#include <qcodex/preview/binding.hpp>
#include <qcodex/preview/session.hpp>
#include <qcodex/preview/names.hpp>
#include <qcodex/preview/image_loading.hpp>
#include <span>
#include <stop_token>

namespace qcodex::catalog {
    class Service;
}
namespace qcodex::jobs {
    class Executor;
}
namespace qcodex::preview {
    struct RenderInput;
    CompositionOrigin composition_origin(std::string registration, const composition::ModelDocument &);
    /**
     * @brief 按实际强类型来源复核 lease 与依赖，失败时提供诊断。
     */
    bool verify_source(const Source &, diagnostics::Failure &operation_failure);
    namespace detail {
        struct Core;
        struct SessionState;
    } // namespace detail
    /**
     * @brief 预览会话的共享控制句柄；状态、快照和实际异步任务使用同一读取代次。
     */
    class Session {
    public:
        Session() = default;
        std::uint64_t id() const;
        std::uint64_t generation() const;
        Status status() const;
        /// @brief 按原始顺序和完整资产身份比较本会话的显式来源选择，准备期间也可查询。
        bool matches_dependencies(std::span<const asset::AssetRef> dependencies) const;
        std::optional<diagnostics::Failure> error() const;
        std::shared_ptr<const Snapshot> snapshot() const;
        jobs::Task<std::shared_ptr<const Snapshot>> task() const;
        std::vector<Event> events() const;
        /** @brief 订阅并排空已有来源事件；后续在来源线程锁外同步调用，不与 events() 同时消费。回调不得阻塞。 */
        delegates::Connection ObserveEvents(delegates::Delegate<void(const Event &)>) const;
        /**
         * @brief 更新来源读取参数；相同规范化配置保留代次及快照。派生来源变化须重组后 adopt。
         */
        bool update(Configuration, diagnostics::Failure &operation_failure) const;
        /// @brief 使用本会话原有来源选择重试失败或取消的读取。
        bool retry(diagnostics::Failure &) const;
        /**
         * @brief 请求取消当前预览工作，不同步等待 worker。
         */
        void cancel() const;
        /**
         * @brief 关闭会话并使后续迟到结果失去发布资格。
         */
        void close() const;
        bool settled() const;
        /// @warning 只在服务所需 Executor worker 之外等待；close/cancel 仅请求停止。
        void wait_idle() const;
        /// @warning 同步等待时不能占用此服务需要的 Executor 通道。
        bool wait(std::shared_ptr<const Snapshot> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const asset::StreamProgressSink &progress = {}) const;

    private:
        friend class Service;
        struct Handle;
        explicit Session(std::shared_ptr<detail::SessionState>);
        std::shared_ptr<Handle> handle;
    };
    /**
     * @brief 组织提供方绑定、异步读取、来源核验与快照发布，构造依赖由调用方持有。
     */
    class Service {
    public:
        Service(const catalog::Service &, jobs::Executor &, std::vector<Binding>, const names::IDictionary &);
        ~Service();
        Service(const Service &) = delete;
        Service &operator=(const Service &) = delete;
        std::vector<PreviewerInfo> previewers() const;
        /// @brief 汇总提供方声明的粒子检查类型，不代表已支持播放。
        std::vector<std::string> particle_types(const source::SourceContext &) const;
        std::vector<Binding> bindings(const source::FormatIdentity &) const;
        std::vector<std::string> native_types(const source::FormatIdentity &, const PreviewContract &) const;
        /// @brief 汇总实际安装成员声明的原生类型，单文件继续只返回自身格式的类型。
        std::vector<std::string> native_types(
            const source::SourceContext &context, const PreviewContract &contract) const {
            std::vector<std::string> result;
            for (const auto &format : context.formats()) {
                for (const auto &type : native_types(format, contract)) {
                    if (std::ranges::find(result, type) == result.end()) {
                        result.push_back(type);
                    }
                }
            }
            return result;
        }
        /**
         * @brief 分别报告绑定与输入支持情况；unsupported 保留具体提供方原因。
         */
        bool inspect(const source::SourceContext &,
            const asset::AssetRef &,
            Support &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /**
         * @brief 建立预览会话并启动来源读取；函数成功表示已建立会话，不等同于内容已就绪。
         */
        bool open(const source::SourceContext &,
            Request,
            Session &operation_output,
            diagnostics::Failure &operation_failure) const;
        /** @brief 在预览工作线程构建组装来源，完成时由会话核验实际来源和所有部件。 */
        using AssemblyReader = std::function<bool(const source::SourceContext &, Request &,
            std::shared_ptr<const composition::ModelDocument> &, diagnostics::Failure &, std::stop_token, const ReadProgressSink &)>;
        /// @brief 与普通资产共用任务代次、取消及进度。读取器借用的服务须覆盖会话生命周期。
        bool start_assembly(const source::SourceContext &, Request, AssemblyReader, Session &, diagnostics::Failure &) const;
        /// @brief 接纳派生来源，保留其不可变场景及文档所有者，并核验完整绑定。
        bool adopt(const source::SourceContext &,
            Request,
            Source,
            Session &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool refresh_names(const source::SourceContext &,
            const Source &,
            std::shared_ptr<const NameView> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;

        /** @brief 按预览策略启动 mip 0 补载，结清所有子任务后返回报告；发布资格仍由文档代次核验。 */
        jobs::Task<MaterialImagePatch> start_material_images(MaterialImageRequest) const;
        /// @brief 模型、组装和材质共用的高清窗口。流回调可能来自多个读取线程，参数为窗口内序号。
        jobs::Task<std::shared_ptr<const RenderInput>> start_material_upgrade(const source::SourceContext &,
            std::shared_ptr<const RenderInput>,
            UpgradeBatch,
            std::function<void(std::size_t, const asset::StreamProgress &)>) const;
        /// @brief 地图按相机调档。无变化时返回原输入或空任务。
        jobs::Task<std::shared_ptr<const RenderInput>> start_map_image_upgrade(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const RenderInput>,
            MapMipView map) const;

    private:
        bool start_session(const source::SourceContext &, Request, AssemblyReader, Session &, diagnostics::Failure &) const;
        std::shared_ptr<detail::Core> core;
    };
} // namespace qcodex::preview
