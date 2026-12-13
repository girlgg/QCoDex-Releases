#pragma once
#include <imgui.h>

namespace qcodex::desktop::ui {
    /// @brief 桌面正文字号和常用控件高度，单位为未缩放的逻辑像素。
    inline constexpr float body_size = 15.0F;
    inline constexpr float heading_size = 19.0F;
    inline constexpr float control_height = 33.0F;
    inline constexpr float asset_search_height = 36.0F;

    /// @brief 3D 视口的画布和叠加文字配色，独立于工作台的浅色、深色选择。
    inline constexpr ImVec4 viewport_background{12.0F / 255, 15.0F / 255, 20.0F / 255, 1.0F};
    inline constexpr ImVec4 viewport_foreground{226.0F / 255, 233.0F / 255, 242.0F / 255, 1.0F};

    /// @brief 建立 100% 缩放下的桌面颜色和样式。
    ImGuiStyle make_theme(bool dark);

    /// @brief 将当前 ImGui 样式切换到宿主 DPI，保留绘制中的临时样式覆盖。
    void apply_viewport_scale(const ImGuiStyle &base, float scale);

    /// @brief 返回输入框描边颜色，供可见输入框在键盘焦点和普通状态下使用。
    ImU32 input_outline(bool focused);

    /// @brief 状态栏提示点的正常和故障颜色，随亮暗主题切换。
    ImU32 status_ink(bool failed);
}
