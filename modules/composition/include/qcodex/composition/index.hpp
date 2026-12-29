#pragma once
#include <qcodex/composition/definitions.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <functional>
#include <stop_token>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::assets {
    class SourceService;
}
namespace qcodex::database {
    class Database;
    struct DefinitionInputs;
}
namespace qcodex::composition {
    /** @brief 请求的定义处理结算；unsupported 保留实际原因，不代表几何、场景或 GPU 已准备。 */
    struct IndexReport {
        std::uint64_t requested = 0, processed = 0, reused = 0, unavailable = 0, failed = 0;
        bool ready = false, cancelled = false, names_ready = true;
        std::uint64_t names_read = 0, names_reused = 0, names_failed = 0;
        /// @brief 规划时冻结的唯一名称目标数；来源组失败单列，不再加入目标完成数。
        std::uint64_t names_requested = 0, names_source_failures = 0;
        double names_ms = 0, definitions_ms = 0;
        /// @brief 来源任务累计发布和末尾输入核验毫秒；包含于 definitions_ms。
        double publish_ms = 0, verify_ms = 0;
        /// @brief 实际来源批次及预算不足后继续未完成步骤的次数。
        std::uint64_t source_batches = 0, budget_retries = 0;
        /// @brief 来源任务累计准备毫秒；并行时与名称、定义累计时间均不等于业务墙钟。
        std::optional<double> source_prepare_ms;
        std::vector<catalog::CatalogFailure> failures;
        /// @brief 失败或取消保留已提交成果与实际失败。
        std::optional<diagnostics::Failure> failure;
    };
    /** @brief 下一来源准备工作的业务准入状态。 */
    enum class PreparationNext {
        ready,
        blocked,
        done
    };
    /** @brief 一个来源的普通投影步骤；完成消费在调用者线程串行执行。 */
    struct SourcePreparation {
        std::uint64_t bytes = 0;
        std::function<void(std::stop_token)> prepare;
        std::function<void(const std::optional<diagnostics::Failure> &, bool)> complete;
    };
    /** @brief 来源流水的普通回调合同；原生输入及其实际内存租约由业务持有。 */
    struct SourcePreparations {
        std::uint64_t byte_limit = 0;
        std::function<PreparationNext(std::uint64_t, SourcePreparation &)> next;
        std::function<std::uint64_t()> retained_bytes;
        std::function<bool()> safe_point;
    };
    /** @brief 调用者选择来源执行策略；未提供时按来源顺序执行。 */
    struct IndexExecution {
        /// @brief 目录提交后的扫描可让名称和浏览关系共用来源读取器。
        bool prepare_browser = false;
        std::function<bool(const SourcePreparations &, diagnostics::Failure &, std::stop_token)> prepare_sources;
        RosterProgressSink progress;
        std::function<bool()> safe_point;
    };
    /** @brief 以普通函数准备名称和完整定义；来源内部串行，数据库在发布时核验并提交。 */
    class IndexService final {
    public:
        IndexService(database::Database &,
            const catalog::Service &,
            const assets::SourceService &,
            const ICharacters &,
            const IWeapons &,
            const IDefinitions &);
        /** @brief 补齐来源显示名称，可显式预处理完整定义；失败保留已提交计数和限制。
         * @param[in] include_definitions 为 false 时不读取或发布完整组装 / 地图关系。
         * @note 取消不将已提交名称或关系解释为整体回滚。
         */
        IndexReport index(source::SourceContext,
            catalog::SourceSelection sources,
            bool include_definitions,
            const IndexExecution &execution = {},
            std::stop_token = {}) const;

        /// @brief 目录稳定后补齐角色和武器浏览关系，强制模式仅重新投影所选范围，不准备预览资源。
        bool prepare_rosters(const source::SourceContext &,
            const catalog::SourceSelection &,
            const IndexExecution &,
            diagnostics::Failure &,
            std::stop_token,
            bool force = false) const;

    private:
        /// @brief 首次扫描和独立补齐共用的来源在途额度估计，计入解压和关系工作区。
        std::uint64_t source_cost(const std::filesystem::path &, bool browser) const;
        /// @brief 同一来源沿用目录冻结后的名称读取器，按批核验输入并发布浏览关系。
        bool publish_browser(const source::SourceContext &,
            const database::DefinitionInputs &,
            IDefinitionReader &,
            std::span<const asset::AssetRef>,
            const RosterProgressSink &,
            diagnostics::Failure &,
            std::stop_token) const;
        struct Plan;
        struct PreparedSource;
        bool plan(const source::SourceContext &,
            const catalog::SourceSelection &,
            bool,
            Plan &,
            diagnostics::Failure &,
            std::stop_token) const;
        bool prepare_source(const source::SourceContext &,
            const Plan &,
            std::span<const catalog::CatalogEntry>,
            bool,
            PreparedSource &,
            diagnostics::Failure &,
            std::stop_token,
            const RosterProgressSink &) const;
        bool index_source(const source::SourceContext &,
            const Plan &,
            std::span<const catalog::CatalogEntry>,
            bool,
            PreparedSource &,
            diagnostics::Failure &,
            std::stop_token,
            const RosterProgressSink &) const;
        database::Database &database;
        const catalog::Service &catalog;
        const assets::SourceService &sources;
        const ICharacters &characters;
        const IWeapons &weapons;
        const IDefinitions &definitions;
    };
}
