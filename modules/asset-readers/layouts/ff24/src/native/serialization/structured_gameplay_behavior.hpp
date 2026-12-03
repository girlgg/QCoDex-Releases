#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取行为序列与动画状态机的原生数组及条件载荷。
     * @param[in,out] source 已读取固定根头并进入资产帧/流15的唯一来源状态。
     * @param[in] kind 97、100或101；根包装在stream1以mask7对齐。
     * @param[in] header 固定根头的逻辑来源坐标。
     * @param[out] failure 原始字段、引用或取消诊断；失败不发布部分Memory。
     * @return 全部实际声明的子结构读取成功时为true。
     */
    bool read_gameplay_behavior(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
