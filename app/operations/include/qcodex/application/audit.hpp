#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <map>
#include <set>
#include <qcodex/catalog/service.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/preview/capture.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
namespace qcodex::exporting {
    class Service;
}
namespace qcodex::application {
    /**
     * @brief 批量预览检查的资产选择、LOD、输出目录。
     */
    struct PreviewAuditRequest {
        std::string registration;

        std::filesystem::path output_directory, capture_settings, performance_settings;
        std::vector<std::string> assets;
        std::vector<std::uint32_t> lods;
        std::optional<std::uint64_t> limit;
        std::uint32_t max_edge = 256;
        bool particles = false, resume = false, retry_failed = false, gpu = false, validation = false;
    };

    /**
     * @brief 性能配置文本及其只读文件所有者，配置在使用期间仍可核验。
     */
    struct PerformanceInput {
        std::unique_ptr<io::ReadOnlyFile> file;
        std::string text;
        preview::CompilationOptions compilation;
    };
    bool read_performance_input(const std::filesystem::path &, PerformanceInput &, diagnostics::Failure &);
    /**
     * @brief 检查中的资产与尝试计数及当前状态。
     */
    struct AuditProgress {
        std::uint64_t assets = 0, attempts = 0;
        std::string asset, status;
        std::uint32_t lod = 0;
    };
    using AuditProgressSink = std::function<void(const AuditProgress &)>;
    /// @brief 实际 Vulkan validation 消息；不把离屏完成解释为桌面呈现验收。
    struct AuditValidationMessage {
        bool error = false;
        std::string id, message;
    };
    /// @brief 审计固定范围、已尝试 LOD 和重叠诊断统计，耗时单位为纳秒。
    struct AuditSummary {
        std::string schema = "qcodex.preview-audit-summary/1", content_kind;
        std::uint64_t denominator = 0, assets_attempted_total = 0, unchecked_assets = 0;
        std::set<std::uint32_t> selected_lods;
        std::uint64_t lod_attempts_total = 0, excluded_discovered_lods = 0, discovered_unattempted_lods = 0,
                      incomplete_lods = 0, cancelled_lods = 0;
        std::map<std::string, std::uint64_t> statuses, overlapping_categories;
        std::uint64_t new_asset_attempts = 0, new_lod_attempts = 0;
        bool cancelled = false;
        std::string full_material_acceptance = "pending", visual_acceptance = "pending";
        std::vector<AuditValidationMessage> gpu_validation_messages;
        std::uint64_t device_initialization_ns = 0, total_ns = 0;
        std::string output_dir;
    };
    /**
     * @brief 实际检查摘要与取消标记，不把启动成功视作完整工作流验收。
     */
    struct AuditReport {
        AuditSummary summary;
        bool cancelled = false;
    };
    bool audit_preview(const exporting::Service &,
        const catalog::Service &,
        const preview::Service &,
        const sources::Library &,
        jobs::Executor &,
        const application::MaterialServices &,
        const PreviewAuditRequest &,
        const PerformanceInput *,
        AuditReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const AuditProgressSink & = {});
} // namespace qcodex::application
