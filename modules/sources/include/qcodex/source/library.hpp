#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/source/context.hpp>

namespace qcodex::source {
    /**
     * @brief 一个候选路径实际探测失败的错误码与说明。
     */
    struct DiscoveryDiagnostic {
        std::filesystem::path path;
        std::string code;
        localization::Text message;
        bool operator==(const DiscoveryDiagnostic &) const = default;
    };
    /**
     * @brief 明确安装根的已发现来源及逐路径诊断。
     */
    struct FolderDiscovery {
        std::filesystem::path root;
        std::vector<SourceContext> sources;
        std::vector<DiscoveryDiagnostic> diagnostics;
    };
    /**
     * @brief 已登记安装根、显示名称及发现修订，不保存进程输入。
     */
    struct InstallationFolder {
        std::string id, display_name;
        std::filesystem::path root;
        std::vector<DiscoveryDiagnostic> diagnostics;
        std::string revision;
        /// @brief 仅表示本进程已有发现结果，不保证资源当前可读；失败发现可显式重试。
        bool discovered = false;
    };
    /**
     * @brief 来源登记的稳定 ID、修订和安装上下文；created_unix_ms 为 Unix 毫秒。
     */
    struct Registration {
        std::string id, revision;
        SourceContext installation;
        std::uint64_t created_unix_ms = 0;
        std::string folder_id;
        /// @brief 本次逐成员复核的真实失败；聚合成功仅表示仍有可用成员。
        std::vector<DiscoveryDiagnostic> diagnostics;
        /// @brief 本次选择仅从已提交目录恢复，尚未在本进程通过来源发现和逐成员复核。
        bool indexed_only = false;
    };
    /**
     * @brief 来源库的登记、选中项与安装文件夹快照，generation 表示发布代次。
     */
    struct LibrarySnapshot {
        std::vector<Registration> games;
        std::optional<std::string> selected;
        std::uint64_t generation = 0;
        std::vector<InstallationFolder> folders;
    };
    /**
     * @brief 登记变更的领域结果，区分 changed、committed 与最终失败。
     * @note 已提交变更不会因后续读取失败或迟到取消而丢失。
     */
    struct RegistrationChange {
        std::optional<Registration> game;
        bool changed = false, committed = false;
        std::optional<diagnostics::Failure> failure;
        /// @brief 已提交刷新、迁移或移除影响的旧根；缓存拥有方自行处理，不代表外部对象已销毁。
        std::vector<std::filesystem::path> retired_roots;
    };
    /**
     * @brief 来源登记操作的阶段与数量进度。
     */
    struct LibraryProgress {
        std::string stage;
        std::uint64_t completed = 0, total = 0;
    };
    using LibraryProgressSink = std::function<void(const LibraryProgress &)>;
    /**
     * @brief 某登记刷新得到的变更或错误。
     */
    struct LibraryUpdate {
        std::string id;
        std::optional<RegistrationChange> change;
        std::string error_code;
        localization::Text error_message;
    };
    /**
     * @brief 逐登记刷新报告，保留实际成果与取消终态。
     */
    struct LibraryUpdates {
        std::vector<LibraryUpdate> entries;
        bool cancelled = false;
        std::optional<diagnostics::Failure> failure;
    };
} // namespace qcodex::source
