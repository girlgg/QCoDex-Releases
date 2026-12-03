#pragma once
#include <qcodex/diagnostics/failure.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace qcodex::io {
    /**
     * @brief 打开或复核时的文件观察值；时间戳保留 Windows 原始计数，不是秒。
     */
    struct FileObservation {
        /**
         * @brief 文件长度，单位字节。
         */
        std::uint64_t size = 0;
        std::int64_t modified = 0;
        bool operator==(const FileObservation &) const = default;

        /**
         * @brief 编码大小与最后写入时间；跨文件比较还须核对规范路径和存在状态。
         */
        [[nodiscard]] std::optional<std::string> revision_key() const;
    };

    /**
     * @brief 独占持有拒绝并发写入及删除的只读 Windows 句柄。
     * @note 同一实例的不同范围可由多个线程同步并发读取，各请求独立偏移和取消；返回的路径和观察值借用本实例。
     * @note 默认及移动后对象仅可析构、赋值或作为 open 输出。读取、观察及取消结算期间不得移动或销毁所有者。
     * @note GENERIC_READ / FILE_SHARE_READ 形成强来源租约，允许兼容的其他读，拒绝写入、删除和替换。verify 比较观察值，不计算内容哈希。
     */
    class ReadOnlyFile final {
    public:
        ReadOnlyFile();
        /**
         * @brief 成功打开并建立初始观察值后才替换输出所有者；失败时提供诊断。
         */
        static bool open(const std::filesystem::path &, ReadOnlyFile &, diagnostics::Failure &);
        ~ReadOnlyFile();
        ReadOnlyFile(ReadOnlyFile &&) noexcept;
        ReadOnlyFile &operator=(ReadOnlyFile &&) noexcept;
        ReadOnlyFile(const ReadOnlyFile &) = delete;
        ReadOnlyFile &operator=(const ReadOnlyFile &) = delete;

        [[nodiscard]] const std::filesystem::path &path() const noexcept;
        [[nodiscard]] const FileObservation &opened_observation() const noexcept;
        /**
         * @brief 查询当前句柄的观察值，不把新观察值设为原始基线。
         */
        bool observe(FileObservation &, diagnostics::Failure &) const;
        /**
         * @brief 核验当前观察仍与打开时基线一致；发生变化时返回 false 和诊断。
         */
        bool verify(diagnostics::Failure &) const;
        /**
         * @brief 从指定字节偏移读取到调用方缓冲区，支持分块取消。
         * @param[in] offset 相对文件起点的字节偏移。
         * @param[out] output 借用的目标缓冲区，长度决定读取字节数。
         * @param[out] failure 返回 false 时的失败或取消诊断。
         * @param[in] cancel 分块读取检查的取消令牌。
         * @return 完整填充目标范围时为 true。
         * @note 失败或取消时缓冲区可能已有部分写入，不能按完整输入使用。
         */
        bool read_into(std::uint64_t offset,
            std::span<std::byte> output,
            diagnostics::Failure &failure,
            std::stop_token cancel = {}) const;
        /**
         * @brief 按字节偏移与长度读取，成功后发布 vector；取消和失败通过诊断报告。
         * @param[in] offset 相对文件起点的字节偏移。
         * @param[in] size 需要读取的字节数。
         * @param[out] output 完整成功后可消费的字节存储。
         * @param[out] failure 返回 false 时的失败或取消诊断。
         * @param[in] cancel 分块读取检查的取消令牌。
         */
        bool read_bytes(std::uint64_t offset,
            std::size_t size,
            std::vector<std::byte> &output,
            diagnostics::Failure &failure,
            std::stop_token cancel = {}) const;

    private:
        struct Impl;
        explicit ReadOnlyFile(std::unique_ptr<Impl>);
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::io
