#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <string>
#include <vector>
#include <filesystem>
#include <memory>
#include <optional>

namespace qcodex::measurement {
    /// @brief 实际发布的测量文件；path 是 UTF-8 文件系统路径，type 是既有报告类别。
    struct Artifact {
        std::string type, path;
    };
    /// @brief 采集标签及调用方附加上下文；JSON 原文只用于原样保存，不参与测量控制。
    struct Metadata {
        std::string label;
        bool capture_layer_enabled = false;
        std::optional<std::string> object_json, configuration_json;
    };
    /// @brief 当前采集状态及成功启动后分配的会话标识。
    struct Status {
        std::string status, session_id;
    };
    /** @brief 已发布文件及后续可能失败的诊断；失败不隐藏先前成果。 */
    struct WriteReport {
        std::vector<Artifact> artifacts;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 进程唯一的 Tracy 客户端与外部采集进程所有者，不可复制或移动。
     * @note 由 runtime 先于业务服务创建、晚于设备和工作线程销毁；同步控制不通过 Jobs。
     */
    class Session final {
    public:
        Session();
        ~Session();
        Session(const Session &) = delete;
        Session &operator=(const Session &) = delete;
        Session(Session &&) = delete;
        Session &operator=(Session &&) = delete;
        /** @brief 创建新的采集目录，连接官方 collector 后才启用埋点；tools 为空时使用 EXE 同级 diagnostics/tracy。 */
        bool start(Metadata metadata,
            const std::filesystem::path &directory,
            const std::filesystem::path &tools,
            diagnostics::Failure &);
        bool active() const;
        /** @brief 停止新埋点、结清 CPU 作用域并等待 collector 完成；失败保留实际成果和诊断。 */
        WriteReport stop();
        /** @brief 仅在采集停止且文件完成后运行官方 CSV 导出和离线 Markdown 转换。 */
        WriteReport write() const;
        Status status() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
