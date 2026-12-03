#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/factory.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/preview/windows.hpp>
#include <qcodex/asset/source.hpp>
#include <span>
#include <string_view>

namespace qcodex::preview {
    std::span<const PreviewerDescriptor> window_previewers();

    /**
     * @brief 文本、结构化或二进制有界窗口的预览工厂，拥有读取参数合同。
     */
    class WindowPreviewer {
    public:
        WindowPreviewer() = default;
        static bool open(std::string_view id,
            WindowPreviewer &operation_output,
            diagnostics::Failure &operation_failure,
            Configuration configuration = {});
        /** @brief 按本工厂配置读取原生来源；调用方核验绑定、引用、依赖及发布代次。 */
        bool read_source(const catalog::Service &catalog_service,
            const source::SourceContext &installation,
            const Request &request,
            Snapshot &snapshot,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const ReadProgressSink &progress) const;
        const PreviewerDescriptor &descriptor() const;
        WindowSettingsSchema settings_schema() const;
        bool validate_settings(
            const Configuration &, Configuration &operation_output, diagnostics::Failure &operation_failure) const;
        const Configuration &read_configuration() const {
            return this->configuration;
        }

        bool prepare(
            const TextWindow &, TextPresentation &operation_output, diagnostics::Failure &operation_failure) const;
        bool prepare(const StructuredWindow &,
            TextPresentation &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool prepare(
            const BinaryWindow &, TextPresentation &operation_output, diagnostics::Failure &operation_failure) const;
        bool prepare(const asset::SourceRecord &,
            TextPresentation &operation_output,
            diagnostics::Failure &operation_failure) const;

    private:
        bool require(std::size_t kind, diagnostics::Failure &operation_failure) const;
        std::size_t kind = 0;
        Configuration configuration;
    };
} // namespace qcodex::preview
