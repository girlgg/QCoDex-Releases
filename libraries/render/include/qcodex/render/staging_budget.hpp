#pragma once
#include <qcodex/memory/budget.hpp>
#include <memory>
#include <cstddef>

namespace qcodex::render {
    /**
     * @brief 原生视口共用的 staging 预算；reserve 返回的所有者必须活到 GPU 复制完成之后。
     * @note 主机分配及最坏情况生成暂存共用 CPU 准入；返回所有者必须活到 GPU 复制结束之后。
     */
    class StagingBudget final {
    public:
        explicit StagingBudget(std::shared_ptr<memory::Budget>);
        std::size_t maximum_chunk() const;
        std::shared_ptr<const void> reserve(std::size_t bytes);

    private:
        struct State;
        std::shared_ptr<State> state;
    };
}
