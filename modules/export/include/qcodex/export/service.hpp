#pragma once
#include <qcodex/export/contracts.hpp>
#include <qcodex/jobs/executor.hpp>
#include <memory>
#include <qcodex/export/exporter.hpp>
namespace qcodex::catalog {
    class Service;
}

namespace qcodex::exporting {
    /**
     * @brief 拥有冻结读取视图、命名与原始引用的可移动导出计划。
     */
    class Plan final {
    public:
        Plan() = default;
        ~Plan();
        Plan(Plan &&) noexcept;
        Plan &operator=(Plan &&) noexcept;
        const PlanInfo &info() const;

    private:
        struct Impl;
        std::shared_ptr<Impl> impl;
        explicit Plan(std::unique_ptr<Impl>);
        friend class Service;
        friend class Execution;
    };
    /**
     * @brief 导出批次游标，负责 Jobs 编排、进度、取消及实际报告；文件发布归输出事务。
     */
    class Execution final {
    public:
        Execution() = default;
        ~Execution();
        Execution(Execution &&) noexcept;
        Execution &operator=(Execution &&) noexcept;
        bool step(bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const ProgressSink & = {});
        /**
         * @brief IO 根任务串行准备来源，与一个 CPU 编码任务重叠；最多保留当前及下一项输入。
         * @note executor 和本游标须存活至工作结清；每项发布后提供暂停边界，取消与停止策略禁止预取输入继续发布。
         * @note 参数按值进入可恢复帧；报告按计划顺序记录，失败仍保留已提交成果，不限制单项原始来源的大小。
         */
        jobs::Work<Report> run_async(jobs::Executor *, jobs::TaskContext, std::stop_token, ProgressSink);
        Report report() const;

    private:
        struct Impl;
        std::shared_ptr<Impl> impl;
        explicit Execution(std::shared_ptr<Impl>);
        friend class Service;
    };
    /** @brief 导出规划摘要及实际发布报告；失败仍保留已经提交的成果。 */
    struct RunResult {
        PlanInfo plan;
        Report report;
    };
    /**
     * @brief 确认格式参数、检查能力绑定并冻结规划，向执行层交付只读计划。
     */
    class Service final {
    public:
        Service(std::filesystem::path staging,
            std::filesystem::path configuration,
            const catalog::Service &,
            jobs::Executor &,
            std::vector<Binding>,
            std::vector<ExportFactory>);
        /** @brief 使用装配时绑定的 Executor 启动完整导出；结果仅消费一次，面板观察 TaskView。 */
        jobs::Task<RunResult> start_export(Request) const;
        /** @brief 外部参数交互完成后推进同一导出根任务，保留实际报告及取消语义。 */
        jobs::Task<RunResult> invoke_export(Request, Inspection, InvokeContext) const;
        bool create(std::string_view id,
            std::unique_ptr<Exporter> &operation_output,
            diagnostics::Failure &operation_failure) const {
            return registry.create(id, operation_output, operation_failure);
        }

        const std::vector<ExporterInfo> &exporters() const {
            return exporter_list;
        }
        std::vector<Binding> bindings(const source::FormatIdentity &) const;
        bool settings_values(std::string_view exporter,
            const Options &,
            SettingsValue &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool parse_settings(std::string_view exporter,
            const SettingsValue &values,
            Options &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t version = 1) const;
        bool default_settings(
            std::string_view exporter, Options &operation_output, diagnostics::Failure &operation_failure) const;
        bool saved_settings(std::string_view,
            Options &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool remember_settings(std::string_view,
            const SettingsValue &,
            diagnostics::Failure &operation_failure,
            std::uint32_t version = 1,
            std::stop_token = {}) const;
        bool validate_settings(std::string_view exporter,
            const Options &,
            const asset::AssetRef &sample,
            diagnostics::Failure &operation_failure) const;
        /// @brief 按完整组装合同列出单个模型可用的导出器。
        bool inspect_assembly(const composition::GraphSnapshot &, Inspection &, diagnostics::Failure &) const;
        bool inspect(const source::SourceContext &,
            const Scope &,
            Inspection &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool plan(const Request &,
            Plan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const ProgressSink &progress = {}) const;
        /// @note 最多返回前 100 行不可变元数据，不读取资产正文。
        bool preview(const Plan &,
            std::vector<PlannedAsset> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool execute_one(const source::SourceContext &,
            const asset::AssetRef &,
            std::string name,
            std::string_view exporter,
            const std::filesystem::path &output,
            Options,
            Exported &operation_output,
            diagnostics::Failure &operation_failure,
            TaskSettings = {},
            std::stop_token = {}) const;
        bool begin_execution(const Plan &,
            Execution &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool execute(const Plan &,
            Report &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const ProgressSink &progress = {}) const;

    private:
        bool visit(const source::SourceContext &,
            const Scope &,
            const std::function<bool(const catalog::CatalogEntry &, diagnostics::Failure &)> &,
            std::optional<std::uint64_t> &,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        jobs::Executor &executor;
        std::filesystem::path staging;
        std::filesystem::path configuration_root;
        const catalog::Service &catalog;
        std::vector<Binding> declared_bindings;
        Registry registry;
        std::vector<ExporterInfo> exporter_list;
        jobs::TaskScope tasks;
    };
    bool inspection_json(const Inspection &, std::string &operation_output, diagnostics::Failure &operation_failure);
    /** @brief 编码格式描述；defaults 非空时附带该格式已解析的默认参数，借用只覆盖本次同步调用。 */
    bool exporter_json(const ExporterInfo &,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        const Options *defaults = nullptr);
    bool binding_json(const Binding &, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool planned_json(const PlannedAsset &, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool plan_json(const PlanInfo &, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool report_json(const Report &, std::string &operation_output, diagnostics::Failure &operation_failure);
    /// @brief 编码冻结计划及本次实际能力分组和有界预览，不修改计划摘要或执行数据。
    bool plan_json(
        const PlanInfo &, const Inspection &, std::span<const PlannedAsset>, std::string &, diagnostics::Failure &);
} // namespace qcodex::exporting
