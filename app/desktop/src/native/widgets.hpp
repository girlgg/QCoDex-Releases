#pragma once
#include "theme.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace qcodex::desktop::ui {
    /// @brief 资源工作台沿用的 Qt 线条图标。
    enum class Icon {
        folder,
        previous,
        next,
        chevron_up,
        chevron_down,
        refresh,
        play,
        pause,
        sun,
        moon,
        minimize,
        maximize,
        restore,
        close,
        game,
        download,
        names,
        settings,
        list,
        assembly,
        map,
        tasks,
        bell,
        display_mode,
        camera,
        layers,
        frame,
        timeline,
        more,
        filter,
        eye,
        eye_off,
        isolate,
        highlighter,
    };

    /**
     * @brief 绘制占满当前可用宽度的搜索框，保留 ImGui 的文本编辑与键盘焦点。
     * @param[in] id 窗口内稳定的 ImGui ID，使用 ## 前缀隐藏标签。
     * @param[in] hint 已本地化的占位文字。
     * @param[in,out] text 借用调用者的以 NUL 结尾的 UTF-8 缓冲区。
     * @param[in] height 控件在 100% 缩放下的逻辑高度。
     * @param[in] width 当前像素坐标下的控件宽度，默认占满剩余区域。
     * @return 本帧是否按回车提交。
     */
    bool search_field(
        const char *id, const char *hint, std::span<char> text, float height = control_height, float width = -1.0F);

    /** @brief 分页控件的编辑会话。页码短暂停顿或结束编辑后提交，已发布页码由调用者持有。 */
    class PageEditor final {
    public:
        /** @brief 当前面板可容纳的分页布局及其实际高度，尺寸使用 ImGui 的坐标单位。 */
        struct Layout {
            std::string total_text;
            float width, input_width, total_width, height;
            bool separate_arrows, separate_total;
        };

        static Layout measure(std::uint32_t current, std::optional<std::uint64_t> total, std::string_view language);
        void reset();
        bool editing() const {
            return active;
        }
        /// @return 本帧请求的目标页。空值表示继续展示当前页。
        std::optional<std::uint32_t> draw(const Layout &,
            std::uint32_t current,
            std::optional<std::uint64_t> total,
            std::optional<std::uint32_t> requested,
            bool has_previous,
            bool has_next,
            bool enabled,
            std::string_view language);

    private:
        std::array<char, 12> draft{};
        double submit_after = 0;
        bool invalid = false;
        bool active = false;
    };

    /**
     * @brief 绘制支持键盘焦点的图标按钮，悬停时显示调用者提供的提示文字。
     * @param[in] id 窗口内稳定的 ImGui ID，使用 ## 前缀隐藏标签。
     * @param[in] icon 按钮图标。
     * @param[in] hint 已本地化的提示文字。
     * @param[in] icon_scale 图标在点击区域内的相对尺寸，不影响按钮尺寸。
     * @return 本帧是否激活。
     */
    bool tool_button(
        const char *id, Icon icon, const char *hint, float icon_scale = 1.0F, bool selected = false, ImVec2 size = {});

    /// @brief 画布中的非模态反馈，文字已本地化，总进度为可选估计值。
    struct ViewportFeedback {
        std::string phase, detail;
        std::optional<unsigned> percent;
        bool busy = false;
    };
    void viewport_feedback(ImVec2 origin, ImVec2 size, const ViewportFeedback &);
    /// @brief 将字节计数格式化为 B、KiB 或 MiB。
    std::string format_bytes(std::uint64_t bytes);
    /// @brief 展示操作确知的计数，总量未知时只显示已经处理的数量。
    std::string progress_count(
        std::uint64_t completed, std::optional<std::uint64_t> total, std::string_view unit, std::string_view language);

    /// @brief 紧凑工具栏按钮宽度，包含图标、文字及横向留白。
    float toolbar_button_width(const char *label);
    /// @brief 绘制带图标和短标签的紧凑工具栏按钮，selected 随入口当前展开状态变化。
    bool toolbar_button(Icon glyph, const char *label, bool selected);

    /// @brief 绘制随当前界面缩放的线条图标，占用一行内的正常布局位置。
    void icon(Icon glyph, float size = 20.0F);

    /// @brief 绘制带图标的分类导航项；窄栏模式在图标下显示标题。
    bool navigation_item(const char *id, Icon glyph, const char *label, bool selected, bool stacked = false);

    /// @brief 绘制可复用的表单标题和次级说明，宽度沿用父级内容区。
    void heading(const char *label, float size = heading_size);
    void detail(const char *label);

    /// @brief 绘制表单标签，并按当前缩放限制下一个编辑控件的宽度。
    void field_label(const char *label);

    /// @brief 绘制采用原版紧凑尺寸、支持键盘操作的复选框。
    bool checkbox(const char *label, bool &value);

    /// @brief 使用主题强调色绘制当前操作的主按钮。
    bool primary_button(const char *label);

    /// @brief 绘制表格选择项，已选中行悬停时保留选中配色；返回本帧是否激活。
    bool selectable_row(const char *label, bool selected, ImGuiSelectableFlags flags, float height = 0.0F);
}
