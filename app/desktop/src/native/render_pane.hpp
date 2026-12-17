#pragma once
#include "folder_dialog.hpp"
#include "scene_view.hpp"
#include <qcodex/application/render.hpp>
#include <qcodex/desktop/entry.hpp>

namespace qcodex::desktop {
    /** @brief 从已准备视图冻结离线渲染请求，交给产品共用的后台渲染入口。 */
    class RenderPane final {
    public:
        explicit RenderPane(const Services &);
        bool draw(const SceneView &asset,
            const SceneView &sequence,
            const std::shared_ptr<const sequence::Playback> &,
            const render::DenoiseOptions &,
            std::string_view language);
        void poll();
        /// @brief 从已发布视图启动单帧离线作业，沿用面板队列及发布流程。
        bool submit_frame(
            const SceneView &, std::string_view, VkExtent2D, const render::DenoiseOptions &, diagnostics::Failure &);
        bool busy_rendering() const {
            return task.valid();
        }
        const auto &last_report() const {
            return report;
        }
        const auto &error() const {
            return failure;
        }
        void set_sequence(bool value) {
            from_sequence = value;
        }

    private:
        void start(const SceneView &, application::RenderRequest);
        void submit(const SceneView &, std::shared_ptr<const sequence::Playback>, const render::DenoiseOptions &);

        Services services;
        std::unique_ptr<application::OfflineRendering> renderer;
        jobs::Task<application::RenderReport> task;
        std::optional<application::RenderReport> report;
        std::string destination;
        std::string filename = "frame_{frame}";
        application::NotificationTask notice;
        std::shared_ptr<FolderDialog> folder;
        diagnostics::Failure failure;
        int width = 1600, height = 900, first = 0, last = 0, samples = 64, depth = 8, technique = 0;
        double fps = 30;
        bool from_sequence = false;
    };
}
