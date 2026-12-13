#pragma once
#include <qcodex/jobs/executor.hpp>
#include <qcodex/settings/repository.hpp>
#include <array>
#include <functional>

namespace qcodex::desktop {
    class CatalogPane;
    class DictionaryPane;

    /// @brief 原版设置的五个入口，按导航显示顺序排列。
    enum class SettingsPage {
        library,
        downloads,
        dictionary,
        language,
        rendering,
    };

    /// @brief 设置面板组织各分类；借用现有来源与词库会话，持有下载和渲染偏好的当前值。
    class SettingsPane final {
    public:
        SettingsPane(const settings::Repository &,
            jobs::Executor &,
            CatalogPane &,
            DictionaryPane &,
            const settings::LocalizationOptions &,
            const diagnostics::Failure &language_failure,
            std::function<void(const std::string &)> select_language);
        /// @brief 本次运行中当前生效的后台高清补图偏好。
        bool automatic_images() const {
            return downloads.automatic_images;
        }
        void show(SettingsPage page);
        void draw(std::string_view language);
        /// @brief 受理关闭前重试已应用但尚未持久化的下载设置。
        bool save_pending(diagnostics::Failure &);
        /// @brief 借用最新成功保存的降噪偏好；渲染入口在提交任务时复制。
        const render::DenoiseOptions &denoise() const;

    private:
        struct ProbeResult {
            std::string_view host;
            int status = 0;
            std::int64_t milliseconds = 0;
            diagnostics::Failure failure;
        };
        using ProbeResults = std::array<ProbeResult, 2>;

        void draw_downloads(std::string_view language);
        std::optional<std::string> draw_language(std::string_view language);
        void draw_rendering(std::string_view language);
        bool apply_downloads(const settings::DownloadOptions &);
        bool proxy_dirty() const;
        void test_connection();

        const settings::Repository &repository;
        CatalogPane &catalog;
        DictionaryPane &dictionary;
        const settings::LocalizationOptions &localization_options;
        const diagnostics::Failure &language_failure;
        std::function<void(const std::string &)> select_language;
        jobs::TaskScope requests;
        settings::DownloadOptions downloads;
        settings::NetworkOptions proxy_draft;
        render::DenoiseOptions rendering;
        diagnostics::Failure download_failure, render_failure;
        jobs::Task<ProbeResults> probing;
        std::optional<ProbeResults> connection;
        bool downloads_pending = false;
        SettingsPage page = SettingsPage::library;
    };
}
