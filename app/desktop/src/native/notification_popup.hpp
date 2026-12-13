#pragma once
#include <qcodex/application/notification.hpp>
#include <imgui.h>
#include <array>
#include <atomic>
#include <optional>
#include <string_view>

namespace qcodex::desktop {
    /** @brief 同一帧底栏和通知弹层共用的通知数据。 */
    struct NotificationViewSnapshot {
        std::vector<application::NotificationSnapshot> entries;
        std::size_t active_count = 0;
    };

    /** @brief 主线程缓存通知快照。后台变化仅标记下一帧需要刷新。 */
    class NotificationView final {
    public:
        NotificationView();
        const NotificationViewSnapshot &refresh();

    private:
        std::shared_ptr<std::atomic_bool> dirty = std::make_shared<std::atomic_bool>(true);
        delegates::Connection subscription;
        NotificationViewSnapshot displayed;
    };

    /** @brief 主窗底栏锚定的通知弹层，持有显隐和标签选择。 */
    class NotificationPopup final {
    public:
        /// @brief 由菜单或脚本请求下一帧显示或关闭弹层。
        void request_visible(bool visible);

        /// @brief 上次底栏绘制确认的显隐状态，用于入口的选中态。
        bool visible() const {
            return shown;
        }

        /// @brief 在底栏窗口内调用，anchor 为入口右侧与栏顶的屏幕坐标。
        void draw(ImVec2 anchor, bool toggle, const NotificationViewSnapshot &, std::string_view language);

    private:
        std::optional<bool> requested;
        /// @brief 两个标签最近一次测量的内容高度，单位为逻辑像素。
        std::array<float, 2> content_heights{176.0F, 176.0F};
        bool history = false;
        bool shown = false;
    };
}
