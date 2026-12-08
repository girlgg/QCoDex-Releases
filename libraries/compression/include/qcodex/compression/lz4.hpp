#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::compression {
    /**
     * @brief 解码一个 raw LZ4 块并检查期望的精确输出字节数，不解析 LZ4 frame。
     * @return 成功后发布 vector；失败和取消保留原输出并提供诊断。
     * @note 取消在整块解码前后检查，块内解码不是可暂停步骤。
     */
    bool decode_lz4(std::span<const std::uint8_t>,
        std::size_t,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});

    /** @brief 解码到调用方提供的完整输出范围，失败或取消时可能已写入部分数据。 */
    bool decode_lz4(std::span<const std::uint8_t>,
        std::span<std::uint8_t> output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
}
