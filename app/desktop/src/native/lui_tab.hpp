#pragma once
#include "scene_view.hpp"
#include <set>
#include <qcodex/application/lui.hpp>
#include <qcodex/desktop/entry.hpp>
#include <qcodex/jobs/executor.hpp>

namespace qcodex::desktop {
    /** @brief 独立控件预览文档。每次构造仅有一个在途请求，关闭后丢弃返回值。 */
    class LuiTab final {
    public:
        LuiTab(std::string,
            source::SourceContext,
            const catalog::CatalogEntry &,
            Services,
            jobs::TaskScope &,
            SceneView::Services);
        ~LuiTab();
        void poll();
        void draw(const std::string &language);
        std::string id, title;
        bool pending_registration = true;

    private:
        struct Outcome {
            application::LuaExecution execution;
            application::LuiImages images;
            diagnostics::Failure failure;
        };
        struct Canvas;
        void prepare_canvas(bool chinese);
        bool needs_animation_canvas(const lui::AnimationClip &) const;
        void image_properties(const lui::WidgetNode &, const std::string &);
        void draw_canvas(const lui::WidgetTree &, const std::string &, float);
        void build(bool refresh = false);
        /// @brief 节点索引只在同一代中有效。跨构造按唯一的层级路径匹配。
        struct Location {
            struct Step {
                std::string name, type, model_path;
                std::set<std::string> row_keys;
            };
            std::size_t generation, index;
            std::vector<Step> path;
            bool complete = true;
        };
        /// @brief 仅重放相对原始控件修改过的字段，不覆盖脚本重新求出的其他值。
        struct Appearance {
            lui::LayoutInputs inputs;
            lui::TextState text;
            lui::ImageState image;
            explicit Appearance(const lui::WidgetNode &);
            bool apply(const Appearance &base, lui::WidgetNode &target) const;
        };
        struct Edit {
            Location location;
            Appearance base, value;
        };
        using Edits = std::map<std::size_t, std::shared_ptr<const Edit>>;
        struct Snapshot {
            lui::Overrides inputs;
            Edits edits;
            Location selection;
        };
        Location locate(std::size_t index) const;
        Snapshot snapshot() const;
        void remember();
        void navigate(bool backwards);
        void restore(const Snapshot &, bool same_inputs);
        void advance_history();
        /// @brief 模型重构成功后才移动历史游标，失败时仍可重试。
        enum class Navigation {
            none,
            undo,
            redo
        };
        Navigation navigation = Navigation::none;
        std::vector<Snapshot> undo, redo;
        std::size_t generation = 0;
        Edits edits;
        std::string active_edit;
        std::size_t active_node = 0;
        bool restore_failed = false;
        void draw_bindings(const std::string &language);
        /// @brief 当前预览已接受的输入和下一次构造的输入分开保存，失败回退到前者。
        lui::Overrides applied, overrides;
        std::map<std::string, std::string> drafts;
        bool refreshing = false;
        diagnostics::Failure refresh_failure;
        void inspect(const lui::WidgetTree &, const std::string &);
        void details(const lui::ExecutionReport &, const lui::WidgetNode *, const std::string &);
        source::SourceContext source;
        asset::AssetRef asset;
        Services services;
        jobs::TaskScope &requests;
        SceneView::Services graphics;
        void draw_properties(const std::string &language);
        /// @brief 编辑副本与构造树拥有相同拓扑。每次修改仅重建画布，旧帧保留到新帧就绪。
        lui::WidgetTree preview;
        /// @brief 动画预览中的编辑基线。退出或重构时恢复，不写入编辑历史。
        std::optional<lui::WidgetTree> still;
        std::size_t clip_index = 0, segment_index = 0, scope_node = 0;
        /// @brief 独立动效只修改绘制副本。全局暂停和片段暂停分开保存。
        std::optional<lui::WidgetTree> effects;
        double effect_time = 0, effect_end = 0;
        bool frozen = false, effects_enabled = true;
        double playhead = 0;
        float rate = 1;
        bool playing = false, looping = false, sample_dirty = false, animation_error = false;
        /// @brief 右侧选择的临时外观片段，退出时随采样副本丢弃。
        std::optional<std::size_t> visual_owner, visual_tab;
        bool transitions = true;
        void visual_properties(const std::string &language);
        void animation_panel(const std::string &language);
        void sample(double time);
        void stop_animation();
        void animation_details(const std::string &language);
        /// @brief 鼠标只驱动构造时已注册的视觉片段。手动采样时暂停并丢弃指针覆盖。
        struct PointerTrack {
            lui::AnimationClip clip;
            double time = 0;
        };
        bool hover_enabled = false;
        std::optional<std::size_t> hovered, pressed;
        std::optional<lui::WidgetTree> pointer_frame;
        std::map<std::size_t, PointerTrack> pointer_tracks;
        void update_pointer(const lui::WidgetTree &, std::optional<std::size_t> target);
        const lui::WidgetTree &compose_pointer(const lui::WidgetTree &);
        bool dirty = false;
        std::shared_ptr<Canvas> pending_canvas;
        std::string filter, resource_filter;
        std::string display_text(std::size_t index, const std::string &language) const;
        jobs::Task<std::shared_ptr<Canvas>> preparing;
        std::shared_ptr<Canvas> canvas;
        /// @brief 文档独立底色，菜单初始使用深色，透明模式沿用桌面底色。
        enum class Background {
            dark,
            light,
            transparent
        };
        std::optional<Background> background;
        void drawing_status(const lui::WidgetNode &, const std::string &, std::optional<std::size_t> &pick);
        bool wireframe = false;
        float zoom = 1;
        lui::Point pan;
        bool reveal = false;
        jobs::Task<std::shared_ptr<Outcome>> task;
        std::shared_ptr<Outcome> outcome;
        std::string entry_label, property;
        std::vector<std::size_t> parents;
        std::size_t selected = 0;
        bool focus_history = false;
    };
}
