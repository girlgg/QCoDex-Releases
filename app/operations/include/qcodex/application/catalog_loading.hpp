#pragma once
#include <qcodex/catalog/service.hpp>
#include <qcodex/composition/index.hpp>
#include <qcodex/jobs/executor.hpp>
#include <mutex>
#include <set>
namespace qcodex::application {
    /** @brief 普通完整加载操作；调用者决定直接运行或在后台执行，文件处理策略由应用拥有。 */
    class CatalogLoading final {
    public:
        CatalogLoading(jobs::Executor &, const catalog::Service &, const composition::IndexService &);
        /** @brief 结清目录、名称及请求的定义索引，取消保留实际提交的成果。
         * @param[in] safe_point 新来源准入与阶段边界调用；false 表示停止继续准入。
         */
        catalog::CatalogRefresh refresh(catalog::RefreshRequest,
            std::stop_token = {},
            const catalog::CatalogProgressSink &progress = {},
            const std::function<bool()> &safe_point = {}) const;

    private:
        const catalog::Service &catalog;
        const composition::IndexService &definitions;
        jobs::Executor &executor;
        mutable std::mutex load_mutex, mutex;
        mutable std::set<std::filesystem::path> committed_sources, named_sources;
        delegates::Connection index_connection, names_connection;
    };
}
namespace qcodex::jobs {
    /** @brief 应用异步边界使用领域报告的真实结算诊断，保留报告中的部分成果。 */
    template<> struct CompletionTraits<catalog::CatalogRefresh> {
        static std::optional<diagnostics::Failure> failure(const catalog::CatalogRefresh &report) {
            return report.failure;
        }
    };
    /** @brief 名称索引的异步呈现与普通业务共用实际诊断。 */
    template<> struct CompletionTraits<asset::NameIndexReport> {
        static std::optional<diagnostics::Failure> failure(const asset::NameIndexReport &report) {
            return report.failure;
        }
    };
}
