#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind80的168B streaming info头及声明的资产引用、位数组与私有结构。
     * @param[in,out] source 已进入资产帧及stream15的唯一来源状态。
     * @param[in] header 已在stream1按mask7读取的稳定固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时不发布部分Memory。
     * @return 全部实际字段读取成功时为true。
     */
    bool read_streaming_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind121的24B stream tree override头；调用合同同read_streaming_info。
    bool read_stream_tree_override(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind133的64B dynamic entity list头及原生共享数组；调用合同同上。
    bool read_dynamic_entity_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind134的160B效果分区头并复用world运行数组；调用合同同上。
    bool read_effect_map_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind137的160B edge list头声明的全部原始数组；调用合同同上。
    bool read_edge_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind158的120B map voxelized state头及真实24B私有区；调用合同同上。
    bool read_map_voxelized_state(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
