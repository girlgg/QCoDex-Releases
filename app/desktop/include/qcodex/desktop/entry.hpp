#include <qcodex/application/catalog_loading.hpp>
#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/application/diagnostics.hpp>

#include <qcodex/sources/reader_registry.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/settings/repository.hpp>
#include <qcodex/catalog/service.hpp>
#include <string_view>
#include <memory>
#include <functional>
#include <filesystem>

namespace qcodex::measurement {
    class Session;
}
namespace qcodex::renderdoc {
    class Capture;
}
namespace qcodex::preview {
    class Service;
}
namespace qcodex::materials {
    class Compiler;
}
namespace qcodex::shader {
    class CompilerCache;
}
namespace qcodex::instance {
    class SingleInstance;
}
namespace qcodex::names {
    class DictionaryService;
}
namespace qcodex::exporting {
    class Service;
}
namespace qcodex::sequence {
    class Library;
}
namespace qcodex::composition {
    class ICharacters;
    class IWeapons;
}

namespace qcodex::desktop {
    /**
     * @brief 在次级进程发送实例通知前尝试交接前台权限，不需要 Qt 应用。
     * @note 使用 ASFW_ANY 授权所有进程；Windows 可拒绝，不能保证目标窗口置前。
     */
    void allow_instance_foreground() noexcept;

    /**
     * @brief 桌面启动与脚本参数；width/height 为逻辑尺寸，pixel_ratio 为设备像素比例。
     */
    struct UiRunOptions {
        bool offscreen = false;
        std::filesystem::path script, output;
        int width = 1360, height = 860;
        double pixel_ratio = 1;
    };

    /**
     * @brief 桌面借用的来源与名称服务，须存活至 Session 及其异步工作结清。
     * @note 借用服务必须存活至 Session 和其异步工作结束。
     */
    struct SourceServices {
        const sources::ReaderRegistry &providers;
        const sources::ResourceService &formats;
        const sources::Library &library;
        const names::DictionaryService &dictionary;
        /// @brief 借用 CPU 缓存；来源变更只失效其根作用域。
        cache::ICache &memory;
    };
    /**
     * @brief 桌面借用的目录、预览、导出、序列及组装能力。
     */
    struct WorkspaceServices {
        const catalog::Service &catalog;
        const application::CatalogLoading &catalog_loading;
        const preview::Service &previews;
        const exporting::Service &exports;
        const sequence::Library &sequences;
        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
    };
    /**
     * @brief 桌面会话装配视图，借用业务服务并共享材质准备依赖。
     */
    struct Services {
        SourceServices sources;
        WorkspaceServices workspace;
        jobs::Executor &jobs;
        settings::Repository &settings;
        application::MaterialServices materials;
        application::DiagnosticServices diagnostics;
    };
    /**
     * @brief 本次桌面会话选项及可选的单实例适配借用。
     */
    struct SessionOptions {
        UiRunOptions ui;
        /// @brief 可选借用，须在 GUI 线程持有至 Session 销毁（含 notifier 停止）之后。
        instance::SingleInstance *instance = nullptr;
        /// @brief 本次产品实际使用的数据根，更新试启动沿用该路径。
        std::filesystem::path data_root;
    };

    /**
     * @brief 拥有 Qt / QML 桌面运行与关闭协商的会话；借用服务由启动端保持存活。
     */
    class Session final {
    public:
        /**
         * @brief 创建 Qt / QML 会话并注入可拒绝的退出请求。
         * @param[in,out] argc Qt 可能修改的参数数量。
         * @param[in,out] argv Qt 可能修改的参数指针表，其底层存储须覆盖 Session 寿命。
         * @return 创建失败时为空，诊断由 Failure 输出；成功并不代表窗口或 GPU 已完成验收。
         * @note Qt 可能修改 argc/argv；底层存储必须覆盖 Session 寿命。
         */
        static std::unique_ptr<Session> create(int &argc,
            char **argv,
            const Services &,
            const SessionOptions &,
            std::function<bool()> request_exit,
            diagnostics::Failure &);
        ~Session();
        Session(const Session &) = delete;
        Session &operator=(const Session &) = delete;
        int run(diagnostics::Failure &);
        /**
         * @brief 协商未保存文档和后台工作；false 表示当前不能退出。
         */
        bool prepare_exit();

    private:
        Session();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

} // namespace qcodex::desktop
