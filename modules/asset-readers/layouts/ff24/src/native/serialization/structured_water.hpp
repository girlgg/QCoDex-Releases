#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind148的216B water system头及私有数组。
     * @param[in,out] source 已进入资产帧和流15的唯一来源状态。
     * @param[in] header 已在stream1按mask7读取的稳定固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时不发布部分Memory。
     * @return 全部原生字段读取成功时为true。
     */
    bool read_water_system(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind149的1336B water buoyancy头及共享私有行；调用合同同read_water_system。
    bool read_water_buoyancy(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind159的480B water visibility头的原始图像和效果引用；调用合同同上。
    bool read_water_visibility(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
