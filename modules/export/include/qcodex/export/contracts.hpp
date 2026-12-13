#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/export/settings.hpp>
#include <functional>
#include <stop_token>
#include <qcodex/export/options.hpp>

namespace qcodex::exporting {
    /**
     * @brief 既有目标的跳过、报错、覆盖或重命名策略。
     */
    enum class ExistingFiles {
        skip,
        error,
        overwrite,
        rename
    };
    /**
     * @brief 每次导出的文件冲突与失败停止策略。
     */
    struct TaskSettings {
        ExistingFiles existing = ExistingFiles::skip;
        bool stop_on_failure = false;
    };
    /**
     * @brief 提供方声明的格式身份、资产类型及可用导出器绑定。
     */
    struct Binding {
        source::FormatIdentity identity;
        std::string id;
        localization::Text name;
        std::vector<std::string> type_ids;
        std::string default_exporter;
        std::vector<std::string> exporters;
        std::string input_contract;
        std::uint32_t input_version = 1;
    };
    /**
     * @brief 导出格式稳定身份、输入合同、版本与参数 schema。
     */
    struct ExporterInfo {
        std::string id;
        localization::Text name;
        std::string contract, format;
        std::uint32_t version = 1, contract_version = 1;
        SettingsSchema settings;
        bool numbered_lods = false;
    };
    /**
     * @brief 一个提供方绑定选择的导出器及其不可变强类型参数。
     */
    struct Selection {
        std::string binding_id, exporter_id;
        Options configuration = ImageConfiguration{};
    };
    /**
     * @brief 冻结原始 AssetRef、显示名称和实际导出绑定的规划项。
     */
    struct PlannedAsset {
        asset::AssetRef ref;
        std::string name;
        std::optional<Binding> binding;
        std::optional<Selection> selection;
        std::string output_name;
    };
    /**
     * @brief 按资产标识、完整冻结引用或目录筛选选择导出范围。
     */
    enum class ScopeKind {
        assets,
        references,
        filter
    };
    /**
     * @brief 导出规划范围及可选期望目录代次。
     */
    struct Scope {
        ScopeKind kind = ScopeKind::filter;
        std::vector<std::string> assets;
        std::vector<asset::AssetRef> references;
        catalog::CatalogQuery query;
        std::optional<std::uint64_t> generation;
    };
    /**
     * @brief 一次完整导出请求，按值捕获来源上下文、范围、输出和格式参数。
     */
    struct Request {
        source::SourceContext installation;
        Scope scope;
        std::filesystem::path output;
        TaskSettings settings;
        std::vector<Selection> selections;
        std::string filename = "{name}";
        bool individual_directories = false;
    };
    /**
     * @brief 能力检查中同一绑定的分组、样例引用和可用导出器。
     */
    struct Group {
        Binding binding;
        asset::AssetRef sample;
        std::uint64_t count = 0;
        std::vector<ExporterInfo> exporters;
        std::string sample_name;
        /// @brief 首个样本在完整导出范围内的命名序号，从 1 开始。
        std::uint64_t sample_sequence = 1;
    };
    /// @brief 按导出命名顺序抽取的模型引用和目录名称，供窗口读取 LOD 和预览文件名。
    struct ModelOutputSample {
        asset::AssetRef ref;
        std::string name;
    };
    /**
     * @brief 规划前的绑定 / 参数能力检查及实际选择的冻结引用。
     */
    struct Inspection {
        std::uint64_t total = 0, unsupported = 0;
        std::optional<std::uint64_t> generation;
        std::vector<Group> groups;
        std::vector<asset::AssetRef> selected_references;
        /// @brief 纯模型范围的前若干项，批量预览可以根据 total 标明省略项。
        std::vector<ModelOutputSample> model_output_samples;
    };
    /**
     * @brief 冻结计划摘要、目录代次及用于核验的摘要。
     */
    struct PlanInfo {
        Request request;
        std::uint64_t total = 0, unsupported = 0;
        std::optional<std::uint64_t> generation;
        std::string sha256;
    };
    /**
     * @brief 导出阶段和数量进度，total 可未知。
     */
    struct Progress {
        std::string stage, current;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::string unit = "assets";
    };
    using ProgressSink = std::function<void(const Progress &)>;
    /**
     * @brief 单资产实际成功、失败、跳过、未支持或取消状态。
     */
    enum class ItemStatus {
        succeeded,
        failed,
        skipped,
        unsupported,
        cancelled
    };
    /**
     * @brief 一个原始资产的实际导出结果、目标与诊断。
     */
    struct Item {
        asset::AssetRef asset;
        std::string name;
        std::optional<std::string> exporter_id;
        ItemStatus status = ItemStatus::unsupported;
        std::optional<std::filesystem::path> output;
        std::optional<std::string> code;
        std::vector<localization::Text> diagnostics;
        /// @brief 本次执行的原始失败，供消费边界记录系统错误和消息身份；未尝试 / 取消项不记录。
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 批量导出实际成果与取消状态，已写出文件不因迟到取消被伪装为回滚。
     */
    struct Report {
        std::uint64_t total = 0, succeeded = 0, failed = 0, skipped = 0, unsupported = 0, cancelled_items = 0;
        bool cancelled = false;
        std::filesystem::path report_path;
        std::vector<Item> items;
    };
}
