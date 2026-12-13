#pragma once
#include "folder_dialog.hpp"
#include <qcodex/application/catalog.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/export/service.hpp>

namespace qcodex::desktop {
    /** @brief 持有独立模型导出窗口与通用面板的来源范围、格式参数和导出任务。 */
    class ExportPane final {
    public:
        ExportPane(const exporting::Service &, const catalog::Service &, jobs::Executor &, std::string language);
        bool select(source::SourceContext, exporting::Scope, bool prepare_model_form = false);
        /** @brief 提交已检查的导出；模型窗口在用户确认后调用。 */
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
        void draw();
        bool model_form_available() const;
        enum class ModelAction {
            none,
            close,
            extract_original
        };
        /// @brief 绘制模型窗口内容，将关窗或转到原样提取的动作交回窗口宿主。
        ModelAction draw_model();
        void set_language(std::string value) {
            language = std::move(value);
        }
        void poll();

    private:
        struct Format {
            std::size_t index = 0;
            exporting::SettingsValue values;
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
        const exporting::ModelConfiguration *model_draft(std::string_view id) const;
        bool supports_original() const;
        void draw_fbx_options(exporting::ModelConfiguration &);
        void draw_cast_options(exporting::ModelConfiguration &);
        void draw_gltf_options(exporting::ModelConfiguration &);
        void draw_model_geometry(exporting::ModelConfiguration &);
        void draw_model_textures(exporting::ModelConfiguration &);
        bool draw_model_outputs(const ModelDraft &) const;
        void draw_model_status() const;
        void draw_format(std::size_t group);
        void draw_report() const;
        std::string text(std::string_view) const;
        const exporting::Service &service;
        const catalog::Service &catalog;
        std::string language;
        jobs::TaskScope tasks;
        jobs::Task<exporting::Inspection> inspecting;
        jobs::Task<std::vector<ModelLods>> reading_lods;
        jobs::Task<exporting::RunResult> exporting_task;
        exporting::Request request;
        std::optional<exporting::Inspection> inspection;
        std::optional<exporting::RunResult> report;
        std::shared_ptr<FolderDialog> directory;
        application::NotificationTask notice;
        std::vector<Format> formats;
        std::array<ModelDraft, 3> model_drafts;
        std::vector<ModelLods> model_lods;
        std::size_t model_format = 0;
        std::string model_directory;
        std::string model_filename = "{name}";
        bool prepare_model_form = false;
        bool selecting_model_directory = false;
        std::optional<std::pair<std::size_t, std::string>> binding_request;
        std::array<char, 240> filename{};
        diagnostics::Failure failure;
    };

}
