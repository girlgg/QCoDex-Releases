#pragma once
#include "tool_window.hpp"
#include <filesystem>
#include <vector>

namespace qcodex::desktop {
    /** @brief 独立关于窗口，持有页签及许可文件选择，随桌面会话使用。 */
    class AboutPane final {
    public:
        /// @brief 借用当前程序的部署目录查找随附许可；首次进入许可页时读取。
        explicit AboutPane(std::filesystem::path license_directory);
        /// @brief 打开产品信息页；已显示时将现有窗口带到前台。
        void show();
        /// @brief 关闭工具窗口。
        void hide();
        /// @brief 在桌面线程绘制当前页签，借用当前版本与语言。
        void draw(NativeDesktop &, std::string_view version, std::string_view language);
        /// @brief 返回供桌面操作查找的窗口宿主；未创建或隐藏时为空。
        std::optional<std::uint32_t> viewport() const;

    private:
        struct Notice {
            std::filesystem::path path;
            std::string name;
        };
        struct Component {
            std::string_view name;
            std::string_view license;
            std::vector<Notice> notices;
        };
        enum class Preview { text, document, unavailable };

        void load_components();
        void choose_notice();
        void draw_identity(NativeDesktop &, std::string_view version, std::string_view language);
        void draw_licenses(std::string_view language);
        void draw_notice(std::string_view language, float height);
        void open_path(const std::filesystem::path &);

        ToolWindow window{"###qcodex.tool.about"};
        std::filesystem::path directory;
        std::vector<Component> components;
        std::size_t component_index = 0;
        std::size_t notice_index = 0;
        std::string notice_text;
        Preview notice_preview = Preview::unavailable;
        double copied_until = 0;
        bool product_requested = true;
        bool components_loaded = false;
        bool open_failed = false;
    };
}
