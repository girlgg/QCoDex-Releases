#pragma once
#include "display_texture.hpp"
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/service.hpp>

namespace qcodex::desktop {
    /** @brief 单个贴图标签的 Mip 请求、RGBA 显示和画布状态。原始来源由预览会话持有。 */
    class TexturePane final {
    public:
        TexturePane(NativeDesktop &, std::shared_ptr<vulkan::Context>, jobs::Executor &, preview::Session);
        ~TexturePane();
        /// @brief 接收同一会话已核验的快照；保留文档的视图设置和最近可用画面。
        void set_source(std::shared_ptr<const asset::SourceImage>, const preview::Configuration &);
        /// @brief 仅传入仍允许自动补图的来源。手选 mip 由主会话独立处理。
        void poll(const preview::Service &, const source::SourceContext *);
        void cancel_upgrade();
        bool preparing() const;
        void draw(std::string_view language, const diagnostics::Failure &source_failure);

    private:
        enum class Zoom {
            fit,
            one,
            manual
        };
        enum class ZoomAction {
            none,
            fit,
            one,
            in,
            out
        };
        struct Frame {
            std::shared_ptr<const asset::SourceImage> source;
            std::shared_ptr<DisplayTexture> texture;
            unsigned mask = 0;
        };
        void poll_upgrade(const preview::Service &, const source::SourceContext &);
        void start_display();
        void select_mip(std::uint32_t);
        void present_candidate();
        ZoomAction draw_toolbar(std::string_view);
        void draw_canvas(ZoomAction, std::string_view);
        void draw_information(std::string_view) const;
        float scale(ImVec2 area, ImVec2 pixels, float density) const;
        const asset::SourceImage &visible_source() const;

        NativeDesktop &desktop;
        std::shared_ptr<vulkan::Context> context;
        jobs::TaskScope jobs;
        preview::Session session, upgrade;
        /// @brief 补图不改主会话的自动选级配置，同一代次只尝试一次。
        bool attempted = false, upgrading_display = false;
        std::uint64_t generation = 0;
        preview::Configuration configuration;
        std::shared_ptr<const asset::SourceImage> source, last_read;
        jobs::Task<std::vector<std::uint8_t>> display_pixels;
        Frame shown, candidate;
        diagnostics::Failure image_failure, display_failure, request_failure;
        std::optional<std::uint32_t> requested_mip;
        Zoom zoom = Zoom::fit;
        float magnification = 1.0F, visible_zoom = 1.0F;
        ImVec2 pan{};
        unsigned channel_mask = 7;
    };
}
