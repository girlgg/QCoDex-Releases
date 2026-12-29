#pragma once
#include <qcodex/export/contracts.hpp>
#include <qcodex/render/rendered_frame.hpp>
#include <memory>
#include <any>
#include <qcodex/jobs/task.hpp>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting {
    struct GenericInput;
    struct ExportInputs;
    /**
     * @brief 冻结资产引用、来源和名称，保留只读重读能力的导出输入。
     * @note catalog 为借用，须覆盖导出寿命；仅在本次参数确定后读取正文与依赖，不使用预览快照。
     */
    struct SourceData {
        const catalog::Service &catalog;
        source::SourceContext installation;
        asset::AssetRef ref;
        std::string name;
        std::shared_ptr<const GenericInput> body;
        std::function<bool(diagnostics::Failure &)> verify;
    };
    /**
     * @brief 显式捕获完成的帧及发布前核验回调，独立于原始资产导出合同。
     */
    struct FrameData {
        std::shared_ptr<const render::RenderedFrame> frame;
        std::function<bool(diagnostics::Failure &)> verify;
    };
    /**
     * @brief 一次导出的输出路径、不可变参数与进度；index/total 表示批次位置与总数。
     */
    struct ExecuteRequest {
        std::filesystem::path staging, output;
        std::string stem;
        TaskSettings settings;
        bool individual_directory = false;
        Options options;
        ProgressSink progress;
        std::uint64_t index = 0, total = 1;
    };
    /// @brief 同步准备期间借用冻结输入、单项目标和同一输入的读源状态。编码只持有选中的只读正文。
    struct PrepareRequest {
        const SourceData &source;
        const ExecuteRequest &target;
        ExportInputs &inputs;
        /// @brief 仅组合输入具有此图，编码阶段按需持有只读快照。
        std::shared_ptr<const composition::GraphSnapshot> assembly;
    };
    /**
     * @brief 已完成导出的目标路径、警告和格式专属详情。
     */
    struct Exported {
        std::filesystem::path output;
        std::vector<localization::Text> warnings;
        /// @brief 格式拥有的可复制明细，调用方只解释已选择格式的实际合同，不建立全格式 union。
        std::any details;
        /// @brief 因已有文件策略跳过，output 指向实际既有目标。
        bool skipped = false;
        std::optional<ProjectReceipt> project;
    };
    /**
     * @brief 已核验的格式输入，独占本项准备数据，编码时再次核验来源并完成事务发布。
     * @note 不持有调度器；每实例只由一个调用者编码，销毁未编码输入不发布文件。
     */
    class PreparedExport {
    public:
        virtual ~PreparedExport() = default;
        virtual bool encode(Exported &, diagnostics::Failure &, std::stop_token) = 0;
    };
    /**
     * @brief 导出参数交互适配，借助注入的 GUI 分发器返回决定，不读取资产正文。
     */
    class Interaction {
    public:
        using Decision = std::function<void(tasks::Result<Options>)>;
        virtual ~Interaction() = default;
        /// @note 在注入 GUI 分发器上运行；批次宿主可集中展示并确认全部参数组，不读取资源正文。
        virtual void configure(const ExporterInfo &, const asset::AssetRef &, Options, jobs::TaskView, Decision) = 0;
    };
    /** @brief 参数交互只借用 GUI 分发器，后台执行由 Service 统一启动。 */
    struct InvokeContext {
        jobs::Dispatch gui;
        std::shared_ptr<Interaction> interaction;
        /// @brief 协调线程直接交付阶段和实际计数；回调必须线程安全，返回前不持有领域状态锁。
        ProgressSink progress;
    };
    /**
     * @brief 格式自己的参数校验、原始来源准备、编码和发布入口。
     * @note 模型与材质读取 native_fields；提交后的文件不能因迟到取消被报告为回滚。
     */
    class Exporter {
    public:
        virtual ~Exporter() = default;
        virtual const ExporterInfo &descriptor() const = 0;
        virtual bool parse(const SettingsValue &,
            Options &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t version = 1) const = 0;
        virtual bool serialize(
            const Options &, SettingsValue &operation_output, diagnostics::Failure &operation_failure) const = 0;
        virtual bool validate(const Options &, const asset::AssetRef &, diagnostics::Failure &operation_failure) const;
        /// @brief 同步准备原始来源；成功才发布独占输入，不接收 Jobs 上下文。
        virtual bool prepare(
            const PrepareRequest &, std::unique_ptr<PreparedExport> &, diagnostics::Failure &, std::stop_token = {});
        bool execute(const SourceData &,
            const ExecuteRequest &,
            Exported &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /// @note 完成渲染的帧采用独立强类型合同，不伪造原始来源身份。
        virtual bool validate(
            const Options &, const render::RenderedFrame &, diagnostics::Failure &operation_failure) const;
        virtual bool execute(const FrameData &,
            const ExecuteRequest &,
            Exported &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
    };
    /**
     * @brief 稳定格式描述与创建函数，登记表不保存当前导出数据。
     */
    struct ExportFactory {
        ExporterInfo descriptor;
        std::function<std::unique_ptr<Exporter>()> create;
    };
    /**
     * @brief 拥有导出格式描述与创建函数，按稳定 ID 创建独立导出器。
     */
    class Registry {
    public:
        explicit Registry(std::vector<ExportFactory>);
        const std::vector<ExporterInfo> &descriptors() const {
            return descriptions;
        }
        bool create(std::string_view id,
            std::unique_ptr<Exporter> &operation_output,
            diagnostics::Failure &operation_failure) const;

    private:
        std::vector<ExportFactory> factories;
        std::vector<ExporterInfo> descriptions;
    };
    std::vector<ExportFactory> builtin_export_factories();
} // namespace qcodex::exporting
