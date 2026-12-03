#pragma once
#include <cstdint>

namespace qcodex::database {
    /**
     * @brief 数据库维护结果，before/after/wal 为字节数，checkpoint_complete 表示 checkpoint 是否完成。
     */
    struct Maintenance {
        std::uint64_t before = 0, after = 0, wal = 0;
        bool checkpoint_complete = false;
    };
}
