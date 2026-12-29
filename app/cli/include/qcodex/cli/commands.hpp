#include <qcodex/application/name_exchange.hpp>
#include <qcodex/application/audit.hpp>
#include <qcodex/application/materials.hpp>
#include <qcodex/cli/diagnostics.hpp>
#include <qcodex/application/export.hpp>
#include <qcodex/application/playback.hpp>
#include <qcodex/application/names.hpp>
#pragma once
#include <qcodex/database/maintenance.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>

#include <qcodex/sources/reader_registry.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/source/library.hpp>
#include <qcodex/names/exchange.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/composition/offline_sequence.hpp>
#include <qcodex/composition/graph.hpp>

#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <functional>
namespace qcodex::names {
    class DictionaryService;
}
namespace qcodex::exporting {
    class Service;
}
namespace qcodex::assets {
    class SourceService;
}

namespace qcodex::cli {
    bool write_animation(std::ostream &, const asset::SourceAnimation &, diagnostics::Failure &operation_failure);
    bool write_audio(std::ostream &, const asset::SourceAudio &, diagnostics::Failure &operation_failure);
    bool write_offline_sequence(std::ostream &,
        const composition::VmSequence &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    using DictionaryOperation = application::DictionaryOperation;
    using DictionaryArguments = application::DictionaryRequest;
    /**
     * @brief 名称导入 CLI 的路径、预演与来源修订参数。
     */
    struct NameImportArguments {
        std::filesystem::path file, directory;
        bool dry_run = false;
        std::string envelope;
        std::optional<std::string> revision;
    };
    /**
     * @brief 名称查询的域、原始键及候选标签。
     */
    struct NameLookupArguments {
        std::string domain, key;
        std::vector<std::string> candidates;
    };
    using MaterialScanArguments = application::MaterialScanRequest;
    using PreviewAuditArguments = application::PreviewAuditRequest;
    /**
     * @brief 原生解析检查的文件选择与实际检查选项。
     */
    struct ParseAuditArguments {
        std::filesystem::path file;
        bool list = false;
        asset::ParseAuditOptions options;
    };
    /**
     * @brief CLI 预览动作，解析阶段只确定语法，不执行内容读取。
     */
    enum class PreviewOperation {
        list,
        describe,
        read,
        compose,
        capture,
        render
    };
    /**
     * @brief CLI 预览、组装与显式捕获的请求参数。
     */
    struct PreviewArguments {
        PreviewOperation operation = PreviewOperation::list;
        std::string previewer, material;
        /// @brief 显式本机程序名；缺省只查找算法中确实声明的空名程序。
        std::optional<std::string> material_program;
        int primitive_shape = 1;
        std::int64_t first_frame = 0, last_frame = 0;
        double frame_rate = 30, time_seconds = 0;
        std::uint64_t maximum_render_bytes = 256ull * 1024 * 1024;
        std::string render_filename = "frame_{frame}";
        exporting::ExistingFiles render_existing = exporting::ExistingFiles::error;
        std::filesystem::path configuration, selection, document, capture_settings, animation_document;
        asset::AnimPlaybackMode render_animation_mode = asset::AnimPlaybackMode::lerp_to_target;
        std::uint32_t max_edge = 1024, window_bytes = 64000;
        std::string data_path;
        bool inspect_materials = false, validation = false;
    };
    using ExportArguments = application::ExportOptions;
    using PlaybackArguments = application::PlaybackRequest;

    /**
     * @brief 角色名单的显式配置与手臂来源ID，执行时按安装目录解析完整引用。
     */
    struct RosterArguments {
        std::string customization_profile, viewhands;
    };
    /** @brief 组装图请求、显式角色来源ID及可选导出目录。 */
    struct GraphArguments {
        composition::GraphRequest request;
        std::filesystem::path export_directory;
        exporting::ModelConfiguration model;
        bool live = false;
        std::vector<std::string> formats;
        std::string customization_profile, viewhands, character_head, character_body;
        std::vector<std::string> weapon_models;
    };
    /**
     * @brief 桌面入口的窗口尺寸、像素比例和脚本选项。
     */
    struct UiArguments {
        bool offscreen = false;
        std::filesystem::path script, output;
        int width = 1360, height = 860;
        double pixel_ratio = 1;
        bool automation = false;
    };

    /**
     * @brief 解析后的 CLI 命令种类。
     */
    enum class Command {
        diagnostics,
        help,
        parse_audit,
        version,
        providers,
        capabilities,
        domains,
        desktop,
        mcp_attach,
        probe_source,
        inspect_source,
        localize,
        catalog_refresh,
        catalog_compact,
        lui_load,
        lui_execute,
        catalog_status,
        asset_types,
        asset,
        catalog_sources,
        catalog_query,
        catalog_objects,
        catalog_text,
        asset_references,
        record_data,
        material_data,
        material_scan,
        preview,
        preview_audit,
        model_data,
        scene_data,
        animation_data,
        audio_data,
        playback,
        roster,
        vm_sequence,
        compose,
        export_image,
        export_inspect,
        export_assets,
        export_list,
        export_describe,
        resources,
        register_resource,
        select_resource,
        relocate_resource,
        update_resources,
        remove_resource,
        names_index,
        names_status,
        names_recover,
        name_lookup,
        asset_names,
        export_missing_names,
        export_name_targets,
        import_names,
        import_name_publication,
        name_import_status,
        verify_name_imports,
        clear_name_imports,
        dictionary,
        invalid
    };

    /**
     * @brief 命令行解析结果；invalid 保存语法错误，领域操作仍由应用层组织。
     */
    struct CommandLine {
        Command command;
        localization::Text error;
        std::filesystem::path location;
        std::filesystem::path data_root;
        std::filesystem::path source;
        std::vector<std::filesystem::path> sources;
        catalog::CatalogQuery query;
        asset::ReferenceRequest reference_query;
        /// @brief Lua 预览输入的前端状态。
        std::optional<bool> lua_frontend;
        /// @brief 入口之前在同一 Lua 状态按顺序初始化的 FF24 模块。
        std::vector<std::string> lua_initialization;
        /// @brief 显式请求执行工厂，支持选择同一入口资产注册的多个类型。
        bool lua_build = false;
        std::string lua_factory, lua_flags;
        int lua_controller = 0;
        /// @brief 原始 require 模块名。
        std::string lua_module;
        std::string asset_id;
        std::string text_encoding;
        std::filesystem::path output;
        std::optional<std::uint32_t> mip;

        catalog::CatalogObjectQuery object_query;
        std::uint32_t lod = 0;
        /// @brief 重复 --dependency-asset 的目录ID，执行时解析为完整来源引用。
        std::vector<std::string> dependency_assets;
        bool materials = false;
        bool shaders = false;
        bool implementation = false;
        bool images = false, all_images = false;
        std::string resource_id;
        bool retry_failed = false;
        bool recovery_gpu = false;
        bool force_refresh = false;
        bool refresh_definitions = false;
        bool assembly_only = false;
        std::optional<std::uint32_t> catalog_page;
        std::optional<std::uint64_t> catalog_generation;
        /// @note 仅选中的命令组保存其强类型参数。
        using Options = std::variant<std::monostate,
            DiagnosticArguments,
            DictionaryArguments,
            names::TargetExportRequest,
            NameImportArguments,
            NameLookupArguments,
            MaterialScanArguments,
            PreviewArguments,
            PreviewAuditArguments,
            ParseAuditArguments,
            ExportArguments,
            PlaybackArguments,
            composition::VmRequest,
            GraphArguments,
            RosterArguments,
            UiArguments>;
        Options options;
        std::optional<qcodex::diagnostics::Failure> input_failure;
        DiagnosticArguments &diagnostics() {
            return selected_options<DiagnosticArguments>();
        }
        const DiagnosticArguments &diagnostics() const {
            return selected_options<DiagnosticArguments>();
        }
        DictionaryArguments &dictionary() {
            return selected_options<DictionaryArguments>();
        }
        const DictionaryArguments &dictionary() const {
            return selected_options<DictionaryArguments>();
        }
        names::TargetExportRequest &name_export() {
            return selected_options<names::TargetExportRequest>();
        }
        const names::TargetExportRequest &name_export() const {
            return selected_options<names::TargetExportRequest>();
        }
        NameImportArguments &name_import() {
            return selected_options<NameImportArguments>();
        }
        const NameImportArguments &name_import() const {
            return selected_options<NameImportArguments>();
        }
        NameLookupArguments &name_lookup() {
            return selected_options<NameLookupArguments>();
        }
        const NameLookupArguments &name_lookup() const {
            return selected_options<NameLookupArguments>();
        }
        MaterialScanArguments &material_scan() {
            return selected_options<MaterialScanArguments>();
        }
        const MaterialScanArguments &material_scan() const {
            return selected_options<MaterialScanArguments>();
        }
        PreviewArguments &preview() {
            return selected_options<PreviewArguments>();
        }
        const PreviewArguments &preview() const {
            return selected_options<PreviewArguments>();
        }
        PreviewAuditArguments &preview_audit() {
            return selected_options<PreviewAuditArguments>();
        }
        const PreviewAuditArguments &preview_audit() const {
            return selected_options<PreviewAuditArguments>();
        }
        ParseAuditArguments &parse_audit() {
            return selected_options<ParseAuditArguments>();
        }
        const ParseAuditArguments &parse_audit() const {
            return selected_options<ParseAuditArguments>();
        }
        ExportArguments &export_arguments() {
            return selected_options<ExportArguments>();
        }
        const ExportArguments &export_arguments() const {
            return selected_options<ExportArguments>();
        }
        PlaybackArguments &playback() {
            return selected_options<PlaybackArguments>();
        }
        const PlaybackArguments &playback() const {
            return selected_options<PlaybackArguments>();
        }
        composition::VmRequest &vm() {
            return selected_options<composition::VmRequest>();
        }
        const composition::VmRequest &vm() const {
            return selected_options<composition::VmRequest>();
        }
        GraphArguments &graph() {
            return selected_options<GraphArguments>();
        }
        const GraphArguments &graph() const {
            return selected_options<GraphArguments>();
        }
        RosterArguments &roster() {
            return selected_options<RosterArguments>();
        }
        const RosterArguments &roster() const {
            return selected_options<RosterArguments>();
        }
        UiArguments &ui() {
            return selected_options<UiArguments>();
        }
        const UiArguments &ui() const {
            return selected_options<UiArguments>();
        }
        template<class T> T &selected_options() {
            if (std::holds_alternative<std::monostate>(options)) {
                options.emplace<T>();
            }
            return std::get<T>(options);
        }
        template<class T> const T &selected_options() const {
            if (std::holds_alternative<std::monostate>(options)) {
                static const T defaults;
                return defaults;
            }
            return std::get<T>(options);
        }
    };

    inline CommandLine invalid_arguments(qcodex::diagnostics::Failure failure) {
        CommandLine command{Command::invalid, failure.message};
        command.input_failure = std::move(failure);
        return command;
    }

    [[nodiscard]] CommandLine parse_arguments(std::span<const std::string_view> arguments);
    CommandLine parse_parse_audit(std::span<const std::string_view>);
    bool run_parse_audit(std::ostream &,
        const assets::SourceService &,
        const catalog::Service &,
        const source::SourceContext &,
        const ParseAuditArguments &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    void write_help(std::ostream &output);
    void write_version(std::ostream &output, std::string_view version);
    bool write_providers(
        std::ostream &output, const sources::ReaderRegistry &registry, diagnostics::Failure &operation_failure);
    bool write_source_context(
        std::ostream &output, const source::SourceContext &installation, diagnostics::Failure &operation_failure);
    bool write_source(std::ostream &, const asset::SourceInspection &, diagnostics::Failure &operation_failure);
    bool write_localization(std::ostream &, const asset::SourceLocalization &, diagnostics::Failure &operation_failure);
    bool write_catalog(std::ostream &, const catalog::CatalogPage &, diagnostics::Failure &operation_failure);
    bool write_catalog_status(std::ostream &,
        const catalog::CatalogPage &,
        std::span<const catalog::CatalogSource>,
        diagnostics::Failure &operation_failure);
    bool write_sources(std::ostream &, const catalog::CatalogSources &, diagnostics::Failure &operation_failure);
    bool write_asset_types(std::ostream &, const catalog::CatalogPage &, diagnostics::Failure &operation_failure);
    bool write_asset(std::ostream &, const catalog::CatalogEntry &, diagnostics::Failure &operation_failure);
    bool write_objects(std::ostream &, const catalog::CatalogObjectPage &, diagnostics::Failure &operation_failure);
    bool write_model(std::ostream &, const asset::SourceModel &, diagnostics::Failure &operation_failure);
    bool write_scene(std::ostream &, const asset::SourceScene &, diagnostics::Failure &operation_failure);
    bool write_material(std::ostream &, const asset::SourceMaterial &, diagnostics::Failure &operation_failure);
    bool write_refresh(std::ostream &,
        const catalog::CatalogRefresh &,
        diagnostics::Failure &operation_failure,
        std::string_view outcome = {});
    bool write_compaction(std::ostream &, const database::Maintenance &, diagnostics::Failure &operation_failure);
    /// @brief 写出完整引用图；缺省节点资产和诊断为 null，编码失败不发布部分 JSON。
    bool write_references(std::ostream &, const asset::ReferenceGraph &, diagnostics::Failure &);
    bool write_record(std::ostream &,
        const asset::SourceRecord &,
        diagnostics::Failure &operation_failure,
        std::string_view hex = {},
        std::string_view metadata = {});
    bool write_text(std::ostream &, const asset::SourceText &, diagnostics::Failure &operation_failure);
    bool write_image_export(std::ostream &,
        const exporting::ImageExportDetails &,
        const std::filesystem::path &,
        std::uint64_t bytes,
        diagnostics::Failure &operation_failure);
    void write_error(std::ostream &output, std::string_view code, localization::Text message);
    void write_error(std::ostream &output, const diagnostics::Failure &);
    int report_failure(std::ostream &, const qcodex::diagnostics::Failure &, bool committed = false);
    bool write_resources(std::ostream &, const source::LibrarySnapshot &, diagnostics::Failure &operation_failure);
    bool write_registration(
        std::ostream &, const source::Registration &, bool changed, diagnostics::Failure &operation_failure);
    bool write_updates(std::ostream &, const source::LibraryUpdates &, diagnostics::Failure &operation_failure);
    bool write_removed(std::ostream &, std::string_view id, diagnostics::Failure &operation_failure);
    /// @brief 呈现名称索引状态，编码或终端失败时返回诊断。
    bool write_name_status(std::ostream &, const asset::NameIndexStatus &, diagnostics::Failure &);
    /// @brief 呈现实际名称索引成果及分步计时，不将取消隐藏为成功。
    bool write_name_index(std::ostream &, const asset::NameIndexReport &, diagnostics::Failure &);
    int run_dictionary(std::ostream &errors,
        std::ostream &,
        const names::DictionaryService &,
        const DictionaryArguments &,
        std::stop_token = {});
    bool write_missing_names(
        std::ostream &, const std::filesystem::path &, std::uint64_t, diagnostics::Failure &operation_failure);
    bool write_name_targets(std::ostream &,
        const names::TargetExport &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure);
    bool write_name_import(
        std::ostream &, std::string_view report, bool dry_run, diagnostics::Failure &operation_failure);
    bool write_resolved_name(
        std::ostream &, std::string_view schema, const names::ResolvedName &, diagnostics::Failure &operation_failure);
    bool write_name_publication(std::ostream &,
        const names::PublicationEnvelope &,
        std::string_view report,
        bool dry_run,
        const std::filesystem::path &output,
        diagnostics::Failure &operation_failure);
    bool write_name_audit(
        std::ostream &, std::string_view schema, std::string_view report, diagnostics::Failure &operation_failure);
    bool write_name_clear(std::ostream &, const names::ClearImports &, diagnostics::Failure &operation_failure);
    int name_exchange_exit(std::string_view);
    bool write_export_inspection(
        std::ostream &, const exporting::Inspection &, diagnostics::Failure &operation_failure);
    bool write_export_plan(std::ostream &, const exporting::PlanInfo &, diagnostics::Failure &operation_failure);
    bool write_export_plan(std::ostream &,
        const exporting::PlanInfo &,
        const exporting::Inspection &,
        const std::vector<exporting::PlannedAsset> &,
        diagnostics::Failure &operation_failure);
    bool write_export_factories(std::ostream &,
        const exporting::Service &,
        diagnostics::Failure &operation_failure,
        std::span<const source::FormatIdentity> = {});
    bool write_exporter_description(
        std::ostream &, const exporting::Service &, std::string_view, diagnostics::Failure &operation_failure);
    bool write_export_report(std::ostream &,
        const exporting::PlanInfo &,
        const exporting::Report &,
        diagnostics::Failure &operation_failure);
    bool write_roster(std::ostream &,
        const composition::Characters &,
        const composition::Weapons &,
        std::string_view resource_id,
        const std::filesystem::path &output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});

} // namespace qcodex::cli
