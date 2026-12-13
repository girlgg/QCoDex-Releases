#pragma once
#include <qcodex/names/service.hpp>
namespace qcodex::application {
    /**
     * @brief 名称词库的具体业务动作，前端呈现与业务请求分离。
     */
    enum class DictionaryOperation {
        status,
        import_directory,
        sync,
        query,
        lookup,
        candidates,
        choose,
        sources,
        select_source,
        add_source,
        update_source,
        remove_source
    };
    /**
     * @brief 词库操作的来源、修订与查询参数。
     */
    struct DictionaryRequest {
        DictionaryOperation operation = DictionaryOperation::status;
        std::filesystem::path directory;
        std::string commit;
        std::string source_id, repository, branch;
        names::Query query;
        std::vector<names::Key> keys;
        std::optional<std::string> choice;
        bool restore_default = false;
        names::SyncOptions sync;
    };

    /**
     * @brief 按实际动作填充的词库领域结果，包含可选失败信息。
     */
    struct DictionaryResult {
        std::optional<names::Sources> sources;
        std::optional<names::Status> status;
        std::optional<names::ImportReport> imported;
        std::optional<names::Page> page;
        std::optional<names::Snapshot> snapshot;
        std::optional<std::vector<std::string>> candidates;
        std::optional<names::Browse> browse;
        std::optional<names::ChoiceUpdate> choice;
        std::optional<diagnostics::Failure> failure, refresh_failure;
        bool committed = false;
    };
    /**
     * @brief 绑定期望词库身份与查询条件的视图；分页历史归前端。
     */
    struct DictionaryView {
        names::Query query;
        std::optional<names::Identity> expected;
    };
    DictionaryResult dictionary(const names::DictionaryService &,
        const DictionaryRequest &,
        std::stop_token = {},
        const names::ProgressSink & = {},
        const std::optional<DictionaryView> & = {});
} // namespace qcodex::application
