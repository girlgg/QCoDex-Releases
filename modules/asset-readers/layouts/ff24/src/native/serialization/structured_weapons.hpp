#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;

    /** @brief 读取attachment与weapon的普通字段及其私有参数结构。
     * @param[in,out] source 已载入固定根头、进入资产帧与流15的唯一来源状态。
     * @param[in] kind attachment60或weapon61。
     * @param[in] header 根头逻辑来源坐标；内嵌参数不重复读取固定字节。
     * @param[out] failure 实际字段、引用或取消诊断；失败不发布部分Memory。
     * @return 所有普通字段及其私有载荷读取成功时为true。
     */
    bool read_weapons(SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
