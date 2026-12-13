#pragma once
#include <qcodex/memory/budget.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <cstdint>
#include <qcodex/settings/downloads.hpp>
#include <array>
#include <map>
#include <variant>
#include <qcodex/preview/lighting.hpp>
#include <qcodex/render/denoise.hpp>
namespace qcodex::settings {
    /**
     * @brief 桌面持久窗口尺寸和面板 / 主题偏好。
     */
    struct DesktopOptions {
        /// @brief 用户调整后的普通窗口尺寸，单位为 100% 缩放下的逻辑像素；双零表示使用自适应默认尺寸。
        int width = 0, height = 0;
        bool show_providers = true, show_details = true, dark = false;
        /// @brief 上次成功激活的登记 ID；实际游戏根仍归来源数据库。
        std::string last_source_id;
        /// @brief 上次成功激活的已登记根，使用 UTF-8 路径；登记 ID 失效时用于恢复。
        std::string last_source_path;
        /// @brief 文件夹选择成功使用的位置，UTF-8 本地路径。
        std::string last_browse_directory;
        bool operator==(const DesktopOptions &) const = default;
    };
    /**
     * @brief 语言偏好，auto 表示按系统语言匹配。
     */
    struct LocalizationOptions {
        std::string language = "auto";
    };
    /** @brief 明确选择的来源文本码域；键为 provider/family/version 或其冒号分隔的来源目录名。
     * @note 仅保存格式与相对目录选择，不保存游戏安装路径；不自动猜测字符串码域。
     */
    struct SourceTextOptions {
        std::map<std::string, std::string> encodings;
    };
    /**
     * @brief 共享 shader 编译并发配置。
     */
    struct ShaderOptions {
        std::uint64_t parallelism = 8;
    };
    /**
     * @brief 一个停靠面板的区域、次序和可见性。
     */
    struct DockPanel {
        int area = 0, order = 0;
        bool visible = false;
        bool operator==(const DockPanel &) const = default;
    };
    /**
     * @brief 浮动面板位置与逻辑尺寸，不属于文档数据。
     */
    struct DockGeometry {
        double x = 0, y = 0, width = 0, height = 0;
        bool operator==(const DockGeometry &) const = default;
    };
    /**
     * @brief 停靠文件的普通持久表示；面板身份、数量与默认布局由 Desktop 核验和创建。
     */
    struct DockOptions {
        /// @brief panels 与 floating 按同一面板顺序一一对应；active 保存各区域的活动面板索引。
        std::vector<DockPanel> panels;
        std::vector<int> active;
        std::vector<DockGeometry> floating;
        double left = 0, right = 0, bottom = 0;
        int focused = 0;
        bool operator==(const DockOptions &) const = default;
    };
    /** @brief 一个命名工作区的停靠快照和可恢复面板身份；不携带用户文档。 */
    struct WorkspaceLayout {
        std::string docking;
        std::vector<std::string> open_panels;
        bool operator==(const WorkspaceLayout &) const = default;
    };
    /** @brief 版本化布局配置；desktop 按保存的身份解释停靠快照。 */
    struct WorkspaceOptions {
        std::string active;
        std::map<std::string, WorkspaceLayout, std::less<>> layouts;
        bool operator==(const WorkspaceOptions &) const = default;
    };
    /**
     * @brief 桌面灯光面板偏好，独立于照明内容与视口运行状态。
     */
    struct LightingPanelPreferences {
        /// @brief 灯光编辑面板的展开偏好；不属于照明数学内容。
        bool open = false;
        bool operator==(const LightingPanelPreferences &) const = default;
    };
    /// @brief 视口的持久照明内容，不含显示模式或桌面面板偏好。
    struct LightingConfiguration {
        std::optional<std::string> environment_path;
        std::optional<preview::LightingOptions> lighting;
        bool operator==(const LightingConfiguration &) const = default;
    };
    /// @brief lighting.json 的文件节；组合独立内容和面板偏好以保留单文件原子发布边界。
    struct LightingSection {
        LightingConfiguration configuration;
        LightingPanelPreferences panel;
        bool operator==(const LightingSection &) const = default;
    };
    using Section = std::variant<memory::Configuration,
        DesktopOptions,
        DownloadOptions,
        LocalizationOptions,
        SourceTextOptions,
        ShaderOptions,
        render::DenoiseOptions,
        DockOptions,
        WorkspaceOptions,
        LightingSection>;
}
