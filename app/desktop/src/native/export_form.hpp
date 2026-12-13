#pragma once
#include <string>
#include <string_view>

namespace qcodex::desktop {
    /// @brief 共用输出栏的用户操作。浏览仅更新目录草稿。
    enum class OutputAction {
        none,
        browse,
        close,
        submit
    };
    /// @brief 编辑输出目录与命名模板，提交前由调用方核验完整请求。
    OutputAction draw_output_bar(
        std::string &directory, std::string &filename, bool busy, bool ready, std::string_view language);
    /// @brief 在字段左侧绘制标签，空间不足时将输入框移到下一行。
    void option_label(const std::string &label);
    /// @brief 绘制当前格式或输入来源选择按钮。
    bool format_button(const char *label, bool selected);
}
