#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取动画、声音、特效包和行为树的原生子结构。
     * @param[in,out] source 已进入资产帧、读完固定根头并push流15的唯一来源状态。
     * @param[in] kind 87、92、93、94或96；根包装在stream1使用mask7。
     * @param[in] header 固定根头的逻辑来源坐标。
     * @param[out] failure 实际来源、范围、引用或取消诊断；失败不发布部分Memory。
     * @return 原生格式声明的全部子字段读取成功时为true。
     */
    bool read_gameplay_package(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
