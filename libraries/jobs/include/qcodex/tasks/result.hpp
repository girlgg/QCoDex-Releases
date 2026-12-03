#pragma once
#include <exception>
#include <qcodex/diagnostics/failure.hpp>
#include <concepts>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace qcodex::tasks {
    /**
     * @brief 仅用于 Jobs 工作或 continuation 边界的结算载荷。
     * @note 同步领域步骤使用具体值、报告和显式诊断。访问错误分支属于编程缺陷并 std::terminate。
     * @note Jobs 工作 / continuation 边界的结算载荷；同步领域操作使用具体值、报告和显式诊断，访问错误分支属于编程缺陷。
     */
    template<class T, class E = diagnostics::Failure> class [[nodiscard]] Result {
    public:
        using value_type = T;
        Result(T value) : data(std::move(value)) {}
        template<class U>
            requires(!std::same_as<std::remove_cvref_t<U>, Result> && !std::convertible_to<U &&, E> &&
                std::constructible_from<T, U &&>)
        Result(U &&value) : data(std::in_place_type<T>, std::forward<U>(value)) {}
        Result(E failure) : data(std::in_place_type<E>, std::move(failure)) {}
        /**
         * @brief 保留已提交领域报告和失败；bool 仍表示成功，has_value 也接受 partial 报告。
         * @note 失败仍可向消费者保留已提交报告；bool 表示成功，has_value 也接受 partial 报告。
         */
        static Result partial(T value, E failure) {
            Result result(std::move(value));
            result.partial_failure = std::move(failure);
            return result;
        }
        bool has_value() const noexcept {
            return std::holds_alternative<T>(data);
        }
        template<class U>
            requires(!std::same_as<std::remove_cvref_t<U>, Result> && !std::same_as<std::remove_cvref_t<U>, E> &&
                std::convertible_to<U &&, E>)
        Result(U &&failure) : data(std::in_place_type<E>, std::forward<U>(failure)) {}
        explicit operator bool() const noexcept {
            return has_value() && !partial_failure;
        }
        T &value() & {
            return get<T>();
        }
        const T &value() const & {
            return get<T>();
        }
        T &&value() && {
            return std::move(get<T>());
        }
        E &error() & {
            return partial_failure ? *partial_failure : get<E>();
        }
        const E &error() const & {
            return partial_failure ? *partial_failure : get<E>();
        }

    private:
        template<class U> U &get() {
            if (auto *value = std::get_if<U>(&data)) {
                return *value;
            }
            std::terminate();
        }
        template<class U> const U &get() const {
            if (const auto *value = std::get_if<U>(&data)) {
                return *value;
            }
            std::terminate();
        }
        std::variant<T, E> data;
        std::optional<E> partial_failure;
    };

    /**
     * @brief 无返回值异步工作的结算载荷，成功由没有失败值表示。
     */
    template<class E> class [[nodiscard]] Result<void, E> {
    public:
        Result() = default;
        Result(E failure) : failure(std::move(failure)) {}
        template<class U>
            requires(!std::same_as<std::remove_cvref_t<U>, Result> && !std::same_as<std::remove_cvref_t<U>, E> &&
                std::convertible_to<U &&, E>)
        Result(U &&failure) : failure(std::forward<U>(failure)) {}
        explicit operator bool() const noexcept {
            return !this->failure;
        }
        E &error() {
            if (this->failure) {
                return *this->failure;
            }
            std::terminate();
        }
        const E &error() const {
            if (this->failure) {
                return *this->failure;
            }
            std::terminate();
        }

    private:
        std::optional<E> failure;
    };
}
