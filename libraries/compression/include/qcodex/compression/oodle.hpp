#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>
#include <vector>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::compression {
    /**
     * @brief 持有固定 Oodle 运行库及其只读来源 lease，移动转移会话引用。
     */
    class Oodle final {
    public:
        Oodle();

        /**
         * @brief 离线打开已部署运行库并保留核验能力；不会下载或扫描替代输入。
         */
        static bool open(Oodle &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel = {});

        Oodle(Oodle &&) noexcept;

        Oodle &operator=(Oodle &&) noexcept;

        ~Oodle();

        Oodle(const Oodle &) = delete;

        /// @brief 共享已打开运行库及来源租约，供惰性读取值独立持有，不重新打开或扫描运行库。
        Oodle retain() const;

        /**
         * @brief 复核持有的运行库来源仍有效。
         */
        bool verify(diagnostics::Failure &operation_failure) const;

        /// @brief 按 expected 字节数解压，完整成功后才发布 vector。
        bool decompress(std::span<const std::uint8_t>,
            std::size_t expected,
            std::vector<std::uint8_t> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;

        /// @brief 解压到借用缓冲区；失败或取消后 output 可能已有写入，不能视为完整结果。
        bool decompress(std::span<const std::uint8_t>,
            std::span<std::uint8_t> output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;

    private:
        struct Impl;

        explicit Oodle(std::shared_ptr<Impl>);

        std::shared_ptr<Impl> impl;
    };
} // namespace qcodex::compression
