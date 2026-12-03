#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <stop_token>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::io {
    /**
     * @brief 在已存在本地目录创建私有 scratch 文件；关闭或进程终止由 OS 删除，不暴露发布路径。
     * @note 顺序游标由调用方串行使用；读取、写入失败可能已转移部分字节，失败后须 seek_to 明确恢复位置。
     * @note 缓冲区借用至调用返回；取消结算前保持所有者有效。默认及移动后对象仅可析构、赋值或作为 create 输出。
     */
    class TemporaryFile final {
    public:
        TemporaryFile();
        static bool create(const std::filesystem::path &, TemporaryFile &, diagnostics::Failure &);
        TemporaryFile(TemporaryFile &&) noexcept;
        TemporaryFile &operator=(TemporaryFile &&) noexcept;
        ~TemporaryFile();
        TemporaryFile(const TemporaryFile &) = delete;
        TemporaryFile &operator=(const TemporaryFile &) = delete;
        bool write_bytes(std::span<const std::byte>, diagnostics::Failure &, std::stop_token = {});
        bool read_into(std::span<std::byte>, diagnostics::Failure &, std::stop_token = {});
        bool seek_to(std::uint64_t, diagnostics::Failure &);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        explicit TemporaryFile(std::unique_ptr<Impl>);
    };
} // namespace qcodex::io
