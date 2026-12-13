#pragma once
#include <qcodex/settings/options.hpp>
#include <stop_token>
#include <qcodex/diagnostics/failure.hpp>
namespace qcodex::settings {
    /**
     * @brief 启动加载的各领域配置快照，视口运行状态与持久配置分开。
     */
    struct Snapshot {
        memory::Configuration memory;
        DesktopOptions desktop;
        DownloadOptions downloads;
        LocalizationOptions localization;
        SourceTextOptions source_text;
        ShaderOptions shaders;
        render::DenoiseOptions rendering;
        std::optional<DockOptions> dock;
        std::optional<WorkspaceOptions> workspace;
        LightingSection lighting;
    };
    /**
     * @brief EXE 相关配置目录的读取和原子保存入口，不保存游戏根路径或词库来源。
     */
    class Repository final {
    public:
        Repository() = default;
        /**
         * @brief 从 root 读取公共内存、下载和语言配置，成功后建立 initial() 启动快照。
         */
        bool open(const std::filesystem::path &root, diagnostics::Failure &);
        /// @brief 首次打开桌面前读取窗口、布局和照明；失败保留原快照，不覆盖文件。仅启动线程调用。
        bool load_desktop(diagnostics::Failure &);
        /// @brief 首次使用材质服务前读取 shader 并发配置；成功后不重复加载。仅启动线程调用。
        bool load_shaders(diagnostics::Failure &);
        Repository(Repository &&) noexcept = default;
        Repository &operator=(Repository &&) noexcept = default;
        Repository(const Repository &) = delete;
        /**
         * @brief 借用启动时配置快照；该引用仅在 Repository 存活期间有效；延迟组首次成功加载时填充，save 不修改快照。
         */
        const Snapshot &initial() const {
            return initial_settings;
        }
        const std::filesystem::path &root() const {
            return configuration_root;
        }
        /**
         * @brief 同步编码并原子保存 Section 所属单个文件；不改变启动快照。
         * @param[in] cancel 在编码后的 IO 边界协作取消；已原子发布的成功不会被迟到取消改写。
         * @note 跨进程 FileLock 串行发布同一节；不同文件不组成事务。调用者须保证本仓库在保存期间存活且不重开。
         * @note 视口显示标志和参数表单值属于请求 / 会话状态，不在这里持久化。
         */
        bool save(const Section &, diagnostics::Failure &, std::stop_token cancel = {}) const;

    private:
        std::filesystem::path configuration_root;
        Snapshot initial_settings;
        bool desktop_loaded = false, shaders_loaded = false;
    };
} // namespace qcodex::settings
