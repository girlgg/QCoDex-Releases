#pragma once
#include <qcodex/catalog/service.hpp>
#include <qcodex/composition/index.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/localization/message.hpp>
#include <array>
#include <chrono>
#include <mutex>
#include <set>
namespace qcodex::application {
    /// @brief 将目录阶段与实际处理计数转换为本地化说明。
    localization::Text catalog_progress_text(const catalog::CatalogProgress &);

    /** @brief 发现核对、来源入库、查询索引及名称并行段的实际墙钟时间（毫秒）。 */
    using CatalogLoadDurations = std::array<double, 4>;

    CatalogLoadDurations catalog_load_durations(const catalog::CatalogRefresh &);

    /** @brief 根据真实阶段计数和耗时估算一次加载的总进度。最终列表刷新由桌面收尾。 */
    class CatalogLoadEstimate final {
    public:
        explicit CatalogLoadEstimate(std::optional<CatalogLoadDurations> previous);
        unsigned observe(const catalog::CatalogProgress &);

    private:
        const CatalogLoadDurations estimates;
        std::mutex mutex;
        double files = 0, business = 0;
        unsigned percent = 0;
    };

    /** @brief 普通完整加载操作；调用者决定直接运行或在后台执行，文件处理策略由应用拥有。 */
    class CatalogLoading final {
    public:
        CatalogLoading(jobs::Executor &, const catalog::Service &, const composition::IndexService &);
        /// @brief 对已有目录补齐未结算的根，显式强制时重新投影所选范围，不重建原始目录。
        bool prepare_assembly(const source::SourceContext &,
            diagnostics::Failure &,
            std::stop_token,
            const composition::RosterProgressSink & = {},
            const catalog::SourceSelection & = {},
            bool force = false) const;
        /** @brief 结清目录、名称及请求的定义索引，取消保留实际提交的成果。
         * @param[in] overlap_names 允许桌面全量刷新在资产行稳定后并行补齐显示名称。此时使用 stop 取消后台读取。
         * @param[in] safe_point 新来源准入与阶段边界调用；false 表示停止继续准入。
         */
        catalog::CatalogRefresh refresh(catalog::RefreshRequest,
            std::stop_token = {},
            const catalog::CatalogProgressSink &progress = {},
            const std::function<bool()> &safe_point = {},
            bool overlap_names = false) const;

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
