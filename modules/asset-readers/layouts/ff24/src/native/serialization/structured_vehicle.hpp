#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取vehicle与内部typed237的原生布局、数组和资产引用。
     * @param[in,out] source 已读取固定根头、进入资产帧和流15的唯一来源状态。
     * @param[in] kind 74或237；实际typed包装均stream1、mask7。
     * @param[in] header 根固定头的逻辑来源坐标；内嵌5808B/152B块不重复读取固定字节。
     * @param[out] failure 实际字段、引用或取消诊断；失败不发布部分Memory。
     * @return 原生字段及其子载荷全部读取成功时为true。
     */
    bool read_vehicle(SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
