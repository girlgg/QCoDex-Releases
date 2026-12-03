#pragma once

#include <concepts>
#include <exception>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace qcodex::delegates {
    /**
     * @brief 持有一个可重新绑定的单播 callable。
     * @tparam Signature 调用签名；参数按此签名转发。
     * @note 拷贝共享当前 callable，但各副本可独立重绑；callable 自身的可变状态仍共享。
     * 同一 Delegate 对象的绑定修改与读取由调用方同步，目标对象的线程安全也由调用方保证。
     */
    template<class Signature> class Delegate;

    template<class R, class... Args> class Delegate<R(Args...)> {
        struct Binding {
            std::function<R(bool &, Args...)> invoke;
            std::function<bool()> available;
        };

        std::shared_ptr<const Binding> binding;

    public:
        Delegate() = default;

        template<class F>
            requires(!std::same_as<std::remove_cvref_t<F>, Delegate> && std::is_invocable_r_v<R, F &, Args...> &&
                std::is_copy_constructible_v<std::decay_t<F>>)
        Delegate(F &&function) {
            BindLambda(std::forward<F>(function));
        }

        /**
         * @brief 持有 callable 的副本或移动值；空 std::function 等价于解绑。
         */
        template<class F>
            requires(std::is_invocable_r_v<R, F &, Args...> && std::is_copy_constructible_v<std::decay_t<F>>)
        void BindLambda(F &&function) {
            std::function<R(Args...)> target(std::forward<F>(function));
            if (!target) {
                Unbind();
                return;
            }
            binding = std::make_shared<Binding>(
                Binding{[target = std::move(target)](bool &invoked, Args... args) mutable -> R {
                invoked = true;
                return target(std::forward<Args>(args)...);
            }, {}});
        }

        /**
         * @brief 借用 object 并绑定成员函数；任一指针为空时解绑。
         * @param[in] object 调用期间必须仍存活的目标，不转移所有权。
         * @param[in] method 与委托签名兼容的成员函数指针。
         */
        template<class T, class Method>
            requires std::is_invocable_r_v<R, Method, T *, Args...>
        void Bind(T *object, Method method) {
            if (!object || method == nullptr) {
                Unbind();
                return;
            }
            BindLambda([object, method](Args... args) -> R {
                return std::invoke(method, object, std::forward<Args>(args)...);
            });
        }

        /**
         * @brief 弱引用绑定；每次执行时尝试取得目标的临时共享所有权。
         * @note 不延长目标的空闲寿命；非 void Execute 遇到过期目标时 std::terminate。
         */
        template<class T, class Method>
            requires std::is_invocable_r_v<R, Method, T *, Args...>
        void BindWeak(std::weak_ptr<T> object, Method method) {
            if (method == nullptr) {
                Unbind();
                return;
            }
            binding = std::make_shared<Binding>(Binding{[object, method](bool &invoked, Args... args) -> R {
                if (auto owner = object.lock()) {
                    invoked = true;
                    return std::invoke(method, owner.get(), std::forward<Args>(args)...);
                }
                if constexpr (!std::is_void_v<R>) {
                    std::terminate();
                }
            }, [object] {
                return !object.expired();
            }});
        }

        template<class T, class Method>
            requires std::is_invocable_r_v<R, Method, T *, Args...>
        void BindWeak(const std::shared_ptr<T> &object, Method method) {
            BindWeak(std::weak_ptr<T>(object), method);
        }

        /**
         * @brief 清除此副本的绑定；其他副本及已经开始的调用保留原 callable。
         */
        void Unbind() noexcept {
            binding.reset();
        }
        /**
         * @brief 返回当前绑定是否可用；弱目标可能在检查后过期。
         */
        bool IsBound() const {
            return binding && (!binding->available || binding->available());
        }

        /**
         * @brief 使用当前绑定快照执行一次并返回目标结果。
         * @warning 未绑定或弱目标过期时 std::terminate；调用前检查不能替代目标寿命管理。
         */
        R Execute(Args... args) const {
            const auto current = binding;
            if (!current) {
                std::terminate();
            }
            bool invoked = false;
            if constexpr (std::is_void_v<R>) {
                current->invoke(invoked, std::forward<Args>(args)...);
                if (!invoked) {
                    std::terminate();
                }
            } else {
                return current->invoke(invoked, std::forward<Args>(args)...);
            }
        }

        /**
         * @brief 尝试执行 void callable。
         * @return 实际调用了目标时为 true。
         */
        bool ExecuteIfBound(Args... args) const
            requires std::is_void_v<R>
        {
            const auto current = binding;
            bool invoked = false;
            if (current) {
                current->invoke(invoked, std::forward<Args>(args)...);
            }
            return invoked;
        }
    };
}
