#pragma once
#include <qcodex/lui/session.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <set>

namespace qcodex::desktop {
    /// @brief 本次画布的文字贴图，以控件索引定位，保留使用系统替代字体的节点。
    struct LuiLabels {
        std::map<std::size_t, render::PassImage> uploads;
        std::set<std::size_t> fallback;
    };
    /// @brief 按当前语言选择文本。缺失键和未实现的按键图标不伪造显示值。
    std::string label_text(const lui::TextState &, const lui::TextResources &, bool chinese);
    /// @brief 在后台线程使用文档内的私有字体栅格化可见文本，不修改系统或 ImGui 字库。
    LuiLabels rasterize_labels(const lui::WidgetTree &, const lui::TextResources &, bool chinese, std::stop_token);
}
