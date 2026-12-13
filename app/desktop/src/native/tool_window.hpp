#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace qcodex::desktop {
    class NativeDesktop;

    /// @brief 有独立 SDL 宿主和自绘标题栏的工具窗口，几何不进入工作区布局。
    class ToolWindow final {
    public:
        explicit ToolWindow(std::string window_id);
        /// @brief 打开窗口；已显示时将同一窗口带到前台。
        void show();
        void hide();
        bool visible() const {
            return opened;
        }
        /// @brief 借用当前可见的宿主 ID，创建过程中可能为空。
        std::optional<std::uint32_t> viewport() const;

        /// @brief 绘制无边框窗口，width 为 100% 缩放下的首选宽度；成功时调用方随后调用 end。
        bool begin(NativeDesktop &, std::string_view title, std::string_view close_label, float width);
        void end();

    private:
        std::string id;
        std::optional<std::uint32_t> host;
        float previous_height = 0.0F;
        bool opened = false, focus_requested = false;
    };
}
