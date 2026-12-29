#pragma once
#include <qcodex/diagnostics/failure.hpp>

#include <qcodex/source/library.hpp>
#include <qcodex/memory/budget.hpp>
#include <memory>
#include <span>
#include <map>

namespace qcodex::sources {
    /** @brief 复用本次 Sources 清单列出物理文件；无清单的一次性来源只在指定范围枚举。 */
    bool files(const source::SourceContext &,
        bool recursive,
        std::vector<std::filesystem::directory_entry> &,
        diagnostics::Failure &,
        std::stop_token = {});
    /// @brief 从明确发现的平面成员分别绑定上层来源和其他共享候选，不扫描或递归复制关系。
    void bind_installation_sources(source::SourceContext &, std::span<const source::SourceContext>);
    /**
     * @brief 仅聚合本次明确发现 / 登记的成员，包装路径为安装根，成员保留完整物理身份。
     * @note identity / adapter_revision 仅为提供方优先级选出的导航代表；实际读取按成员分派。
     */
    bool aggregate_installation(const std::filesystem::path &,
        std::vector<source::SourceContext>,
        std::span<const source::FormatDescriptor>,
        source::SourceContext &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 目录持久化的已绑定输入。仅在本次枚举核对主文件和配对文件后标记为可复用。
    struct DiscoveryInput {
        source::FormatIdentity identity;
        std::string adapter_revision;
        source::ObservedFile primary;
        std::optional<source::ObservedFile> companion;
        bool verified = false;
    };
    using DiscoveryInputs = std::map<std::filesystem::path, DiscoveryInput>;
    /**
     * @brief 持有格式适配器并组织只读探测、明确根扫描与来源复核。
     */
    class ResourceService final {
    public:
        explicit ResourceService(std::vector<std::unique_ptr<source::IFormatAdapter>> adapters,
            std::shared_ptr<memory::Budget>,
            std::map<std::string, std::string> text_encodings = {},
            std::shared_ptr<const source::IndexedRevision> indexed_revision = {});
        [[nodiscard]] bool probe(const std::filesystem::path &location,
            source::SourceContext &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const source::ProbeProgressSink &progress = {},
            const std::filesystem::path &installation_root = {}) const;
        [[nodiscard]] bool scan(const std::filesystem::path &,
            source::FolderDiscovery &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const source::LibraryProgressSink &progress = {},
            DiscoveryInputs *prior = nullptr) const;
        [[nodiscard]] std::span<const source::FormatDescriptor> formats() const noexcept {
            return format_service;
        }
        /** @brief 恢复与当前适配器修订匹配的已索引物理范围；未知绑定返回空输出，全程无游戏目录 IO。 */
        bool indexed_member(const source::FormatIdentity &,
            std::string_view adapter_revision,
            const std::filesystem::path &installation_root,
            const std::filesystem::path &source_path,
            const std::filesystem::path &first_dependency,
            std::optional<source::SourceContext> &,
            diagnostics::Failure &) const;
        bool validate_record(const source::SourceContext &, diagnostics::Failure &operation_failure) const;
        bool verify(const source::SourceContext &,
            const std::filesystem::path &installation_root,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;

    private:
        /// @brief 将文本设置和目录修订查询绑定到实际来源。
        bool bind_context(source::SourceContext &, const source::IFormatAdapter &, diagnostics::Failure &) const;
        std::map<std::string, std::string> text_encodings;
        std::shared_ptr<const source::IndexedRevision> indexed_revision;
        std::shared_ptr<memory::Budget> cpu;
        std::vector<std::unique_ptr<source::IFormatAdapter>> adapters;
        std::vector<source::FormatDescriptor> format_service;
    };
} // namespace qcodex::sources
