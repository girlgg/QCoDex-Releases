#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/assets/source_service.hpp>
namespace qcodex::application {
    /**
     * @brief 来源路径或登记选择及请求级文本编码与不可用来源策略。
     */
    struct SourceSelection {
        std::filesystem::path path;
        std::string registration, encoding;
        bool allow_unavailable = false;
    };
    /**
     * @brief 按路径或登记解析并核验来源上下文，不把文本编码偏好改成物理身份。
     */
    bool resolve_source(const sources::ResourceService &,
        const sources::Library &,
        const assets::SourceService &,
        const SourceSelection &,
        source::SourceContext &,
        diagnostics::Failure &,
        std::stop_token = {});
    /**
     * @brief 安装来源登记的具体更新动作。
     */
    enum class SourceAction {
        load,
        /// @brief 启动优先恢复本进程选择，其次按历史 ID 或路径匹配现有登记。
        restore,
        add,
        select,
        update,
        relocate,
        rename,
        remove
    };
    /**
     * @brief 来源更新请求，含当前选择和可用的前一登记记录。
     */
    struct SourceUpdate {
        SourceAction action = SourceAction::load;
        std::string id, name;
        std::filesystem::path path;
        std::optional<source::Registration> previous;
    };
    /**
     * @brief 分别报告持久提交、实际变化、可用性与刷新失败；已提交不因后续刷新失败而回滚。
     */
    struct SourceUpdateResult {
        bool committed = false, changed = false, ready = false, activate = false;
        source::LibrarySnapshot snapshot;
        std::optional<source::Registration> active, registration;
        std::optional<diagnostics::Failure> failure, refresh_failure;
        /// @brief 明确加载的逐登记失败；状态列表仍可用，下一次加载可重试未发现根。
        std::vector<source::LibraryUpdate> discovery_failures;
    };
    /// @brief 按 Sources 的已提交旧根事实失效对应缓存作用域，不解释提供方私有键。
    void retire_source_cache(cache::ICache &, const source::RegistrationChange &);
    /**
     * @brief 执行具体登记更新、对应缓存失效及后续刷新，调用方据 committed 判断已提交成果。
     * @note 借用服务和缓存至同步返回；真实异步入口由调用者已有的 Jobs 编排持有。
     */
    SourceUpdateResult update_source(const sources::Library &,
        cache::ICache &,
        const SourceUpdate &,
        std::stop_token = {},
        const source::LibraryProgressSink & = {});
}
