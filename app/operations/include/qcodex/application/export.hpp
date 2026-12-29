#pragma once
#include <qcodex/export/service.hpp>
#include <qcodex/export/results.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/jobs/executor.hpp>
namespace qcodex::application {
    /**
     * @brief CLI / Desktop 共用的导出范围、格式参数与规划选择。
     */
    struct ExportFormat {
        std::string exporter;
        std::filesystem::path options_file;
    };
    /// @brief 同一范围内按命令行声明顺序配置文件目标。
    struct ExportOptions {
        exporting::Scope scope;
        exporting::TaskSettings settings;
        exporting::ImageConfiguration configuration;
        exporting::ModelConfiguration model;
        exporting::MaterialConfiguration material;
        exporting::AnimationConfiguration animation;
        std::string filename = "{name}";
        bool individual_directories = false;
        std::string format, model_format, animation_format, audio_format, bind_model;
        std::vector<ExportFormat> formats;
        std::filesystem::path profile;
        bool plan_only = false, all = false, configuration_flags = false;
    };

    /**
     * @brief 已配置的导出请求及可选能力检查，尚不代表已写出文件。
     */
    struct ConfiguredExport {
        exporting::Request request;
        std::optional<exporting::Inspection> inspection;
    };
    /**
     * @brief 解析并核验导出参数及合同，生成可 review 的完整请求；不执行资源写出。
     */
    bool configure_export(const exporting::Service &,
        const catalog::Service &,
        const source::SourceContext &,
        const ExportOptions &,
        const std::filesystem::path &,
        ConfiguredExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 冻结规划摘要及实际执行报告；报告保留已提交成果和失败。
     */
    using ExportResult = exporting::RunResult;
    /**
     * @brief 同步组织规划与执行，保留报告中的实际提交结果，失败时提供诊断。
     */
    bool execute_export(const exporting::Service &,
        const exporting::Request &,
        ExportResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        const exporting::ProgressSink & = {});
    /**
     * @brief 原始图像导出请求，含 mip 选择。
     */
    struct ImageExportRequest {
        std::string asset;
        std::filesystem::path output;
        std::optional<std::uint32_t> mip;
    };
    /**
     * @brief 图像导出的格式详情及实际写出字节数。
     */
    struct ImageExportResult {
        exporting::ImageExportDetails details;
        std::uint64_t bytes = 0;
    };
    bool export_image(const exporting::Service &,
        const catalog::Service &,
        const source::SourceContext &,
        const ImageExportRequest &,
        ImageExportResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
