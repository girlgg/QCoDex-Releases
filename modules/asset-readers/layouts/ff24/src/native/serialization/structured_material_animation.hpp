#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取材质动画参数的原始采样数组及typed引用，不运行材质或动画求值。
     * @param[in,out] source 已进入资产帧、读取固定根头并处于流15的来源状态。
     * @param[in] kind 229/230/231/232/246/247原生类型。
     * @param[in] header 固定头的逻辑来源坐标；调用者在流1按mask7对齐。
     * @param[out] failure 实际数量、来源或引用失败；失败结果不发布。
     * @return 所有声明字段读取完成时为true。
     */
    bool read_material_animation(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
