#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <memory>
#include <span>
#include <stop_token>
#include <cstdint>

namespace qcodex::io {
    /** @brief 创建新文件（拒绝覆盖）、打开已有文件或创建并截断文件。 */
    enum class FileCreation {
        create_new,
        open_existing,
        create_always
    };
    /** @brief 写句柄的共享意图；allow_readers 仅允许兼容读者，不授予固定来源租约。 */
    enum class WriteSharing {
        exclusive,
        allow_readers
    };
    /**
     * @brief 拥有普通写文件句柄；范围写不使用共享游标，不隐式 flush。
     * @note 非重叠范围可并发写，重叠写及追加顺序由调用方协调。flush、close、移动与析构前须结清所有调用。
     * @note 默认、关闭及移动后对象仅可析构、赋值、close 或作为 open 输出；析构尽力关闭，需诊断时显式 close。
     */
    class WritableFile final {
    public:
        WritableFile();
        ~WritableFile();
        WritableFile(WritableFile &&) noexcept;
        WritableFile &operator=(WritableFile &&) noexcept;
        WritableFile(const WritableFile &) = delete;
        WritableFile &operator=(const WritableFile &) = delete;
        /** @brief 按创建及共享意图打开；成功后才替换输出所有者。 */
        static bool open(const std::filesystem::path &,
            FileCreation,
            WritableFile &,
            diagnostics::Failure &,
            WriteSharing = WriteSharing::exclusive);
        /**
         * @brief 完整写入指定字节范围，支持 64 位偏移；缓冲区只借用到同步返回。
         * @note 失败或取消可能已写入部分数据；返回前取消请求已结算，不影响其他并发范围请求。
         */
        bool write_at(std::uint64_t, std::span<const std::byte>, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 请求 OS 刷新文件缓冲；调用方在业务持久化边界显式调用。 */
        bool flush(diagnostics::Failure &);
        /** @brief 显式关闭并报告失败；不会隐式 flush，关闭后释放本对象的所有权。 */
        bool close(diagnostics::Failure &);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
