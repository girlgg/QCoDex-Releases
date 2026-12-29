#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/source/library.hpp>
namespace qcodex::database {
    class VersionRepository;
}

namespace qcodex::sources {
    /**
     * @brief 组织提供方来源发现、登记查询和选择；持久登记及条件变更由 VersionRepository 拥有。
     * @note 借用 Repository 和 ResourceService，二者须存活至 Library 销毁；扫描在状态锁外执行，
     * 发布时核验本进程代次及数据库期望 ID/根。发现发布不与其他进程后续修改共同原子。
     */
    class Library final {
    public:
        Library(database::VersionRepository &, const ResourceService &resources);
        ~Library();
        /// @brief 只读取登记和本进程已发布的发现状态，不访问游戏目录；未发现根标记 discovered=false。
        bool snapshot(source::LibrarySnapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        /// @brief 查询已发布登记，不隐式发现或核验资源。
        bool registration(std::string_view id,
            source::Registration &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        /// @brief 浏览已提交目录，按安装根和目录修订复用绑定，不切换选择。缺少索引时执行正常核验。
        bool catalog_registration(
            std::string_view, source::Registration &, diagnostics::Failure &, std::stop_token) const;
        /** @brief 首次仅发现目标登记并核验每个成员；至少一个成员可用即成功，逐成员失败留在 diagnostics。
         * @note 同步 IO 由实际调用者的后台入口调度；输出仅在成功时有效。
         */
        bool inspect(std::string_view id,
            source::Registration &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const source::LibraryProgressSink &progress = {}) const;
        /// @brief 文件输入先确定根再完整发现；登记提交后取消或读取失败仍保留 committed。
        source::RegistrationChange add(const std::filesystem::path &,
            std::stop_token cancel = {},
            const source::LibraryProgressSink &progress = {}) const;
        source::RegistrationChange select(
            std::string_view, std::stop_token cancel = {}, const source::LibraryProgressSink &progress = {}) const;
        /**
         * @brief 只用已提交的目录绑定激活登记根，不访问游戏目录或发布物理发现状态。
         * @note 无可恢复索引时 game 为空且无失败，调用方可以执行正常发现。登记变更时拒绝过期选择。
         */
        source::RegistrationChange select_indexed(std::string_view id, std::stop_token cancel = {}) const;
        /// @brief 明确重新发现；失败保留此前发布值，成功返回已提交旧根范围以交由缓存拥有方处理。
        source::RegistrationChange update(
            std::string_view, std::stop_token cancel = {}, const source::LibraryProgressSink &progress = {}) const;
        /// @brief 只读准备新根，在数据库短事务内条件迁移；旧根无需可读。
        source::RegistrationChange relocate(std::string_view,
            const std::filesystem::path &,
            std::stop_token cancel = {},
            const source::LibraryProgressSink &progress = {}) const;
        source::RegistrationChange rename(std::string_view, std::string, std::stop_token cancel = {}) const;
        /// @brief 不读游戏来源，条件移除持久登记并清理本进程选择、名称与发现值。
        source::RegistrationChange remove(std::string_view, std::stop_token cancel = {}) const;
        /// @brief 明确发现尚未发布的登记；用于既有后台加载，不属于快照查询。
        source::LibraryUpdates discover_missing(
            std::stop_token cancel = {}, const source::LibraryProgressSink &progress = {}) const;
        source::LibraryUpdates update_all(const std::optional<std::string> &id = {},
            std::stop_token cancel = {},
            const source::LibraryProgressSink &progress = {}) const;

    private:
        /// @brief 同次操作复用已捕获登记状态；首次目标发现后再捕获新的发布代次。
        bool inspect_registration(source::LibrarySnapshot,
            std::string_view,
            source::Registration &,
            diagnostics::Failure &,
            std::stop_token,
            const source::LibraryProgressSink &,
            bool select_installation) const;
        bool probe(const std::filesystem::path &,
            source::SourceContext &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const source::LibraryProgressSink &) const;
        struct Impl;
        std::unique_ptr<Impl> impl;
        database::VersionRepository &version_repository;
        const ResourceService &resources;
    };
} // namespace qcodex::sources
