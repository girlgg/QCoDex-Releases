#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取动画分类、玩家动画表和mayhem的原生字段及条件载荷。
     * @param[in,out] source 已读取固定根头、进入资产帧和流15的唯一来源状态。
     * @param[in] kind 10、56或57；根包装在stream1使用mask7。
     * @param[in] header 固定根头的逻辑来源坐标。
     * @param[out] failure 实际来源、引用或取消诊断；失败不发布部分Memory。
     * @return 所有声明的子结构读取成功时为true。
     */
    bool read_gameplay_animation(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
