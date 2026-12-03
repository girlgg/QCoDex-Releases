#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace qcodex::renderdoc {
    /// @brief 官方 SDK 生成的真实产物；时间为 SDK 返回的 Unix 秒数，notes 为不透明注记。
    struct CaptureResult {
        std::string path;
        std::uint64_t timestamp = 0;
        std::string notes;
    };
    /// @brief 可跨线程读取的复制快照；失败不撤销已经生成的产物。
    struct CaptureStatus {
        bool available = false, pending = false, capturing = false;
        std::optional<CaptureResult> result;
        std::string failure;
    };
    /**
     * @brief 官方 RenderDoc SDK 的进程串行捕获适配，不解释应用关联或 JSON。
     * @note initialize 在 Qt/Vulkan 初始化前调用；arm 可由请求线程调用，返回非零拥有令牌。
     * begin/end 及活动捕获的 cancel 必须在同一渲染拥有线程调用。状态读取、arm 与
     * 尚未开始的 cancel 由库内唯一进程锁串行化；不同 Capture 对象也不能重叠捕获。
     * 设备和窗口在 begin 时固定，end/cancel 不接受替换身份。调用者须在设备销毁前结清捕获。
     */
    class Capture final {
    public:
        Capture();
        ~Capture();
        bool initialize(const std::filesystem::path &installation, diagnostics::Failure &);
        bool available() const;
        bool pending() const;
        bool capturing() const;
        CaptureStatus status() const;
        /// @brief 完整准备输出路径和标题后预留进程捕获权，失败时不改变 SDK 路径。
        bool arm(const std::filesystem::path &file_template,
            std::string title,
            std::uint64_t &token,
            diagnostics::Failure &);
        bool begin(std::uint64_t token, VkInstance, void *window, diagnostics::Failure &);
        /// @brief 结束 SDK 捕获并返回真实产物；失败时尝试丢弃仍活动的 SDK 会话。
        bool end(std::uint64_t token, CaptureResult &, diagnostics::Failure &);
        /// @brief 仅取消匹配令牌的请求；已发布产物保持不变。活动会话仅允许拥有线程取消。
        bool cancel(std::uint64_t token, diagnostics::Failure &);
        /// @brief 请求线程只撤销尚未开始的匹配预留；已经开始时返回 false，由渲染拥有者结清。
        bool cancel_pending(std::uint64_t token);
        /// @brief 给已生成产物写入不透明 UTF-8 注记；不修改产物发布事实。
        void annotate(const CaptureResult &, std::string notes);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
