#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <memory>
#include <span>
#include <stop_token>
#include <string>

namespace qcodex::crypto {
    namespace detail {
        class CngHash;
    }

    /**
     * @brief 拥有一个可移动的 CNG 增量摘要会话。
     * @note 默认构造或移出后须先成功 open。finish（无论成败）、取消和 CNG 失败均结束当前会话。
     * append 可能在取消前消费前缀，不能在该会话重放；未 open 就 append/finish 属于编程错误。
     */
    class Sha256 final {
    public:
        Sha256();

        /**
         * @brief 成功建立新会话后替换输出，可用于重新开始已有对象。
         */
        static bool open(Sha256 &, diagnostics::Failure &);

        Sha256(Sha256 &&) noexcept;

        Sha256 &operator=(Sha256 &&) noexcept;

        ~Sha256();

        Sha256(const Sha256 &) = delete;

        /**
         * @brief 按字节追加输入；取消可能已消费前缀，失败后必须重新 open。
         */
        bool append(std::span<const std::byte>, diagnostics::Failure &, std::stop_token cancel = {});

        /**
         * @brief 结束会话并成功发布全部输入的小写十六进制摘要；失败时输出字符串不变。
         */
        bool finish(std::string &, diagnostics::Failure &, std::stop_token cancel = {});

    private:
        std::unique_ptr<detail::CngHash> impl;
    };
    bool sha256(std::span<const std::byte>, std::string &, diagnostics::Failure &, std::stop_token cancel = {});
} // namespace qcodex::crypto
