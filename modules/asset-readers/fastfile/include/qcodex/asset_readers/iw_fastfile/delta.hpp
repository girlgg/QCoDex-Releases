#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <functional>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 只读 base 的精确长度及 COPY 范围填充能力；回调同步借用，失败不发布 target。 */
    struct DeltaSource {
        std::size_t size = 0;
        std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token)> read;
    };
    /** @brief 按已核验源窗口和 COPY 指令准备 base 范围，完整保留窗口校验及目标回引用。
     * @note delta 与 target 仍完整拥有；不假定目标窗口可以任意截断。
     */
    bool decode_delta(const DeltaSource &,
        std::span<const std::uint8_t> delta,
        std::size_t target_size,
        std::vector<std::uint8_t> &,
        diagnostics::Failure &,
        const std::stop_token &cancel = {});
    /**
     * @brief 从明确 source 和 delta 有界解码 IW 补丁；失败和取消通过诊断报告。
     * @param[in] source 原始来源字节，整个同步调用期间借用。
     * @param[in] delta 完整补丁字节，整个同步调用期间借用。
     * @param[in] target_size 期望的精确目标字节数。
     * @param[out] operation_output 完整解码成功后发布的目标存储。
     * @param[out] operation_failure 格式、校验或取消诊断。
     * @param[in] cancel 在有界读取与解码步骤检查的取消令牌。
     */
    bool decode_delta(std::span<const std::uint8_t> source,
        std::span<const std::uint8_t> delta,
        std::size_t target_size,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        const std::stop_token &cancel = {});
}
