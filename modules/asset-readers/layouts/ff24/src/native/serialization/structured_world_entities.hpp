#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 按kind47读取2928B实体地图固定头声明的私有结构和typed依赖。
     * @param[in,out] source 已进入资产帧和流15的唯一来源状态。
     * @param[in] header 已在流1按mask7对齐读取的固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时调用者不发布未完成Memory。
     * @return 所有实际字段读取成功时为true。
     */
    bool read_map_entities(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind48的296B区域根；root+16内嵌272B私有描述已随固定头取入，其余合同同上。
    bool read_map_entity_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind49的12696B效果地图头及私有数组；根mask7，其余调用合同同上。
    bool read_effect_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取49与134两条真实调用链共用的136B效果运行数组；固定头已由父结构读取。
    bool read_world_effect_runtime_arrays(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
