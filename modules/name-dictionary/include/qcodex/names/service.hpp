#pragma once
#include <qcodex/names/dictionary.hpp>
#include <qcodex/delegates/event.hpp>
namespace qcodex::database {
    class Database;
    class ReadSession;
    struct DictionarySource;
}
#include <atomic>
#include <filesystem>
#include <memory>
#include <shared_mutex>

namespace qcodex::names {
    /**
     * @brief 词库来源变更的实际提交结果与可选失败。
     */
    struct SourceChange {
        std::optional<Sources> sources;
        bool committed = false;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 同一次浏览得到的词库来源、状态与分页结果。
     */
    struct Browse {
        Sources sources;
        Status status;
        Page page;
    };
    /**
     * @brief 绑定词库身份的候选标签与当前选择。
     */
    struct CandidateView {
        Identity identity;
        std::vector<std::string> candidates;
        std::optional<Name> selection;
    };
    /**
     * @brief 人工选择的实际提交与同一后续读取视图；刷新失败不撤销提交。
     */
    struct ChoiceUpdate {
        std::optional<Name> selection;
        std::optional<Status> status;
        bool committed = false;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 组织词库下载、CSV 准备、候选选择与发布，持久化经 DictionaryRepository。
     * @note 组织仓库元数据、下载、CSV 校验与提供方哈希规则；全部持久化归 Database 的 Repository。
     */
    class DictionaryService final : public IDictionary {
    public:
        DictionaryService(database::Database &, std::filesystem::path cache, std::vector<DictionaryFile>);
        /// @brief 校验候选与目录，按冻结的来源身份原子添加，提交后通知显示层。
        Addition add_candidates(const Identity &, std::span<const Candidate>, std::stop_token = {}) const;
        bool initialize(diagnostics::Failure &);
        /** @brief 词库选择或持久内容成功提交后同步通知；回调只排队刷新，不读取游戏来源。 */
        delegates::SubscriptionView<void()> changed() const {
            return changes.Subscriptions();
        }
        /** @brief 在调用方的冻结事务内解析当前来源；已删除时回退首项，无来源时返回 0。 */
        bool selected_source_id(database::ReadSession &, std::uint64_t &, diagnostics::Failure &) const;
        /** @brief 将名称发布和进程内词库切换串行化。publish 只写数据库，不调用词库变更方法。 */
        bool publish_with_source(
            std::uint64_t, const std::function<bool()> &publish, diagnostics::Failure &, std::stop_token) const;
        bool sources(Sources &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        SourceChange select_source(std::string_view, std::stop_token = {}) const;
        SourceChange add_source(std::string_view repository,
            std::string_view branch,
            std::stop_token = {},
            const ProgressSink &progress = {}) const;
        SourceChange update_source(
            std::string_view id, std::string_view repository, std::string_view branch, std::stop_token = {}) const;
        SourceChange remove_source(std::string_view id, std::stop_token = {}) const;
        /** @brief 在同一读取视图加载页面；复用来源、代次与提交修订仍匹配的已知统计。 */
        bool browse(const Query &,
            Browse &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const Status *known_status = nullptr) const;
        bool inspect(Key,
            CandidateView &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            std::string_view domain = "asset") const;
        bool status(Status &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool snapshot(std::span<const Key>,
            Snapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const override;
        bool lookup(std::span<const LookupKey>,
            Snapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const override;
        bool page(
            const Query &, Page &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool candidates(Key,
            std::vector<std::string> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            std::string_view domain = "asset") const;
        bool choose(Key,
            const std::optional<std::string> &,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            std::string_view domain = "asset") const;
        /** @brief 在写事务内核验完整词库身份后选择；提交后忽略迟到取消，分页由前端重新查询首页。 */
        ChoiceUpdate choose_and_refresh(Key,
            const std::optional<std::string> &,
            const Identity &,
            std::stop_token = {},
            std::string_view domain = "asset") const;
        /// @brief 导入已配置的 CSV 或同名 Saluki CDB。两者同在时使用 CSV。
        ImportReport import_directory(const std::filesystem::path &,
            std::string_view commit,
            std::stop_token = {},
            const ProgressSink &progress = {}) const;
        ImportReport sync(std::stop_token = {}, const ProgressSink &progress = {}, const SyncOptions & = {}) const;

    private:
        bool selected(database::ReadSession &, std::uint64_t &, Sources &, diagnostics::Failure &) const;
        struct Input;
        using PrepareInputs = std::function<bool(std::vector<Input> &, diagnostics::Failure &)>;
        bool selected(database::DictionarySource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        ImportReport merge(database::DictionarySource source,
            std::vector<Input>,
            std::string commit,
            std::vector<std::string> unknown,
            std::stop_token,
            const ProgressSink &,
            const PrepareInputs & = {},
            const SyncTarget *review = nullptr) const;
        database::Database &database;
        std::filesystem::path root;
        std::vector<DictionaryFile> files;
        mutable std::atomic_uint64_t selected_source{0};
        mutable std::shared_mutex selection_mutex;
        mutable delegates::Event<void()> changes;
    };
} // namespace qcodex::names
