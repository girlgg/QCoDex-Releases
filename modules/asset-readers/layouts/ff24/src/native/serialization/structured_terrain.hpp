#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind123的736B terrain头及其声明的私有结构和类型引用。
     * @param[in,out] source 已进入资产帧与stream15的唯一来源状态。
     * @param[in] header 已在stream1按mask7读取的稳定固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时不发布部分Memory。
     * @return 全部实际字段读取成功时为true。
     */
    bool read_terrain(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind124的104B VHM头及DataRef数组；调用合同同read_terrain。
    bool read_vhm_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind125的128B VTM surface maps头及图像引用；调用合同同上。
    bool read_vtm_surface_maps(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind126的128B collision tile头及其字符串、类型引用和原始区；调用合同同上。
    bool read_collision_tile(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind135的64B volumetric height map头的三个图像引用；调用合同同上。
    bool read_volumetric_height_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
