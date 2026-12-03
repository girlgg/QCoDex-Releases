#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind225的128B动画节点及原始tag声明的子结构。
     * @param[in,out] source 已读取固定根头、处于资产帧及流15的唯一来源状态。
     * @param[in] header 根包装按流1/mask7分配的逻辑坐标；内嵌variant从+24开始。
     * @param[out] failure 实际字段、引用、范围或取消诊断；失败时不发布部分来源。
     * @return 所有声明的数组和typed依赖读取成功时为true。
     * @note 不执行动画节点逻辑，不根据tag猜测未还原的游戏语义。
     */
    bool read_animation_node(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
