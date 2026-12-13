#pragma once
#include "shell/panel_types.hpp"
#include <qcodex/settings/repository.hpp>
#include <functional>

namespace qcodex::desktop {
    /** @brief 按稳定面板身份装配工作区；只管理面板实例和布局，绘制函数借用各自的会话。 */
    class Workspace final {
    public:
        Workspace(const settings::Repository &, std::string language);

        /** @brief 登记面板绘制函数；instance_id 在工作区唯一，edge_to_edge 由面板自行管理留白。 */
        bool add(PanelType,
            std::string instance_id,
            std::function<void()> draw,
            std::string title = {},
            bool edge_to_edge = false);
        /// @brief 在中央停靠区打开会话标签；标题是资源名，实例身份随会话释放。
        bool add_document(PanelType, std::string id, std::string title, std::function<void()> draw);
        void update_document_title(std::string_view id, std::string title);
        /// @brief 在绘制循环之外消费关闭请求，并撤销相关面板登记。
        std::vector<std::string> take_closed_documents();
        /** @brief 在下一次绘制时显示并聚焦面板。 */
        void show(std::string_view instance_id);
        void hide(std::string_view instance_id);
        /** @brief 将同一面板组放在窗口外或停回主工作台。 */
        bool place(std::vector<std::string> instances, bool floating);
        /** @brief 记录浮窗关闭时归位的面板；文档继续由会话持有。 */
        bool redock_viewport(std::uint32_t viewport);
        /** @brief 实例所在的实际 ImGui 宿主。隐藏或尚未布局时返回空。 */
        std::optional<std::uint32_t> viewport(std::string_view instance_id) const;
        /** @brief 切换布局并加载树；在 ImGui 处理本帧停靠节点之前调用。 */
        void begin_frame();
        /** @brief 绘制标题栏「查看」菜单中的工作区和面板操作。 */
        void draw_view_menu_items();
        void draw();
        void set_language(std::string value) {
            language = std::move(value);
        }
        /** @brief 正常关闭保存正在使用的布局；失败保留原文件并允许调用方拒绝关闭。 */
        bool save(diagnostics::Failure &);

    private:
        struct Pane {
            PanelType type;
            std::string id;
            std::function<void()> draw;
            std::string title;
            bool edge_to_edge = false;
            bool visible = false;
            bool focus = false;
            bool document = false, dock_document = false;
        };

        std::string name(const Pane &) const;
        std::string text(std::string_view) const;
        void restore();
        void seed(std::uint32_t);
        void snapshot();
        void switch_to(std::string);

        const settings::Repository &repository;
        std::string language;
        settings::WorkspaceOptions options;
        std::vector<Pane> panes;
        std::optional<settings::WorkspaceOptions> published;
        std::optional<std::string> pending_workspace;
        std::vector<std::string> pending_redock;
        std::vector<std::string> pending_float;
        std::vector<std::string> closed_documents;
        std::optional<std::string> maximized;
        bool restore_pending = true;
        bool migrate = false;
        bool layout_ready = false;
        diagnostics::Failure save_failure;
    };
}
