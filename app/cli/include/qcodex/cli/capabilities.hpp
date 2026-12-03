#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/preview/binding.hpp>
#include <iosfwd>

namespace qcodex::cli {
    /**
     * @brief 汇集一个格式的来源、类型、预览及导出声明，供 CLI 能力呈现。
     * @note 应用从当前实际服务登记装配这些能力值。
     */
    struct CapabilityFormat {
        source::FormatDescriptor format;
        std::optional<asset::SourceAdapterDescription> source;
        std::vector<asset::SourceTypeCount> types;
        std::vector<asset::DomainDeclaration> domains;
        std::vector<preview::Binding> previews;
        std::vector<exporting::Binding> exports;
    };
    /// @brief 写出完整能力报告；编码或终端失败时返回诊断。
    bool write_capabilities(std::ostream &,
        std::span<const source::ProviderDescriptor>,
        std::span<const CapabilityFormat>,
        diagnostics::Failure &);
    /// @brief 写出所选格式的领域声明，保留无来源和无原因时的显式 null。
    bool write_domains(std::ostream &, const CapabilityFormat &, diagnostics::Failure &);
}
