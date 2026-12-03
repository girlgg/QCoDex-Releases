#pragma once
#include <qcodex/memory/budget.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <typeindex>
#include <type_traits>

namespace qcodex::cache {
    /** @brief 缓存索引软上限；budget_bytes 为零时从注入的统一策略导出。 */
    struct Configuration {
        std::uint64_t budget_bytes = 0;
        /// @brief 条目数保护；使用统一默认时一并导出，显式非零字节上限配合零条目数可禁用索引。
        std::size_t max_entries = 0;
    };
    /** @brief 线程安全累计统计及当前索引保留量；替换不计为淘汰。 */
    struct Statistics {
        std::uint64_t hits = 0, misses = 0, evictions = 0, rejected = 0;
        std::size_t entries = 0;
        std::uint64_t retained_bytes = 0;
    };
    /** @brief 保留结果；拒绝只影响索引，调用方仍拥有资源。 */
    enum class Retention {
        retained,
        stale,
        over_budget
    };
    /**
     * @brief 按拥有的不透明作用域、C++ 类型和稳定键保存共享不可变 CPU 对象，不解释来源或调度构建。
     * @note 成本由所有者估算；成本只包含本根自有存储，已登记的共享子对象不重复计费。索引保留上限独立于活动 CPU 资源成本。
     * 所有索引操作可并发；外部 shared_ptr 的寿命不受删除、失效或淘汰影响。
     */
    class ICache {
    public:
        virtual ~ICache() = default;
        /// @brief 借用统一 CPU 成本账本；所有返回的共享对象必须在首次发布前登记成本。
        virtual std::shared_ptr<memory::Budget> budget() const = 0;
        template<class T> bool manage(std::shared_ptr<T> &value, std::uint64_t bytes, diagnostics::Failure &failure) {
            return budget()->manage(value, bytes, failure);
        }
        /** @brief 查询只读共享对象；const T 与 T 使用同一类型身份。 */
        template<class T> std::shared_ptr<const T> get(std::string_view key, std::string_view scope = {}) {
            return std::static_pointer_cast<const T>(find(scope, key, typeid(std::remove_const_t<T>)));
        }
        /**
         * @brief 替换同类型同键对象；epoch 必须在查询和构建前取得，失效后拒绝旧构建。
         * @param[in] bytes 索引可达的近似常驻成本（字节），用于 LRU 软上限；不增加 Memory 租约费用。
         * @param[in] scope 须与 generation / get 使用同一作用域；缓存复制该键，不借用调用方字符串。
         */
        template<class T>
        Retention retain(std::string key,
            std::shared_ptr<T> value,
            std::uint64_t bytes,
            std::uint64_t epoch,
            std::string_view scope = {}) {
            return put(scope, std::move(key), typeid(std::remove_const_t<T>), std::move(value), bytes, epoch);
        }
        /** @brief 删除指定作用域的类型和键，同时推进该作用域代次，拒绝较早构建的插入。 */
        template<class T> bool erase(std::string_view key, std::string_view scope = {}) {
            return remove(scope, key, typeid(std::remove_const_t<T>));
        }
        /** @brief 构建前捕获的作用域代次；仅同作用域 clear / erase 或全局 clear 使其过期。 */
        virtual std::uint64_t generation(std::string_view scope = {}) const = 0;
        /** @brief 清空指定作用域并推进其代次；空作用域清空全部，不等待外部对象释放。 */
        virtual void clear(std::string_view scope = {}) = 0;
        /** @brief 只移除当前没有外部持有者的条目，不作为来源失效。 */
        virtual void trim_idle() = 0;
        /** @brief 返回同一索引锁下捕获的累计计数和当前保留量。 */
        virtual Statistics statistics() const = 0;

    private:
        virtual std::shared_ptr<const void> find(std::string_view, std::string_view, std::type_index) = 0;
        virtual Retention put(std::string_view,
            std::string,
            std::type_index,
            std::shared_ptr<const void>,
            std::uint64_t,
            std::uint64_t) = 0;
        virtual bool remove(std::string_view, std::string_view, std::type_index) = 0;
    };
}
