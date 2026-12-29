#pragma once
#include "folder_dialog.hpp"
#include <map>
#include <qcodex/application/composition.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/export/service.hpp>

namespace qcodex::desktop {
    /** @brief 持有统一资产导出窗口的来源范围、格式参数和导出任务。 */
    class ExportPane final {
    public:
        ExportPane(const composition::ICompositionGraph &,
            const exporting::Service &,
            const catalog::Service &,
            jobs::Executor &,
            std::string language);
        bool select(source::SourceContext,
            exporting::Scope,
            bool prepare_model_form = false,
            std::optional<application::AssemblySelection> = {});
        /** @brief 提交已检查的导出；输出栏确认后或由脚本直接调用。 */
        bool begin_export(std::filesystem::path, std::string_view format = {});
        bool inspecting_scope() const {
            return inspecting.valid();
        }
        bool running() const {
            return exporting_task.valid();
        }
        void cancel() {
            inspecting.cancel();
            reading_lods.cancel();
            exporting_task.cancel();
        }
        const auto &last_failure() const {
            return failure;
        }
        const auto &last_report() const {
            return report;
        }
        std::uint64_t active_task() const {
            return notice ? notice.id() : 0;
        }
        bool bind_asset(const asset::AssetRef &, diagnostics::Failure &);
        bool draw();
        std::string title() const;
        void set_language(std::string value) {
            language = std::move(value);
        }
        void poll();

    private:
        struct Format {
            std::size_t index = 0;
            bool loaded = false;
            exporting::SettingsValue values;
            std::map<std::size_t, exporting::SettingsValue> drafts;
        };
        struct ModelDraft {
            const exporting::ExporterInfo *format = nullptr;
            exporting::ModelConfiguration options;
        };
        struct ModelLods {
            std::vector<asset::ModelLod> levels;
            diagnostics::Failure failure;
        };
        void load_format(std::size_t group, std::size_t candidate = 0);
        void load_model_form();
        bool model_form_available() const;
        bool draw_model();
        void draw_formats(std::size_t group);
        const exporting::ModelConfiguration *model_draft(std::string_view id) const;
        bool supports_original() const;
        void draw_fbx_options(exporting::ModelConfiguration &);
        void draw_linear_skinning_options(exporting::ModelConfiguration &);
        void draw_gltf_options(exporting::ModelConfiguration &);
        void draw_model_geometry(exporting::ModelConfiguration &);
        void draw_model_textures(exporting::ModelConfiguration &);
        bool draw_model_outputs(const ModelDraft &) const;
        void draw_status() const;
        void draw_format(std::size_t group);
        bool draw_outputs() const;
        std::string text(std::string_view) const;
        struct CheckedScope {
            exporting::Inspection info;
            std::shared_ptr<const composition::GraphSnapshot> assembly;
        };
        const composition::ICompositionGraph &graph;
        const exporting::Service &service;
        const catalog::Service &catalog;
        std::string language;
        jobs::TaskScope tasks;
        jobs::Task<CheckedScope> inspecting;
        jobs::Task<std::vector<ModelLods>> reading_lods;
        jobs::Task<exporting::RunResult> exporting_task;
        exporting::Request request;
        std::optional<exporting::Inspection> inspection;
        std::optional<exporting::RunResult> report;
        std::shared_ptr<FolderDialog> directory;
        application::NotificationTask notice;
        std::vector<Format> formats;
        bool live_project = false;
        std::array<ModelDraft, 5> model_drafts;
        std::vector<ModelLods> model_lods;
        std::size_t model_format = 0;
        std::string destination;
        std::string filename = "{name}";
        bool original_model = false;
        bool prepare_model_form = false;
        std::optional<std::pair<std::size_t, std::string>> binding_request;
        diagnostics::Failure failure;
    };

}
