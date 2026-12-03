#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 按kind40读取8720B碰撞地图头声明的全部原始数组及typed依赖。
     * @param[in,out] source 已进入资产帧与流15的唯一来源状态。
     * @param[in] header 已在流1按原wrapper对齐读取的固定头逻辑坐标；本头mask7。
     * @param[out] failure 实际来源、引用或范围诊断；失败时调用者不发布未完成Memory。
     * @return 所有原生字段读取成功时为true。
     */
    bool read_collision_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind41的480B common map头；调用合同同read_collision_map，根mask7。
    bool read_common_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind42的16B glass map头及私有树；调用合同同read_collision_map，根mask7。
    bool read_glass_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind43的176B AI paths头及私有树；调用合同同read_collision_map，根mask7。
    bool read_ai_paths(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind44的192B导航头；调用合同同read_collision_map，根mask7。
    bool read_navigation_mesh(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind45的56B tactical graph头；调用合同同read_collision_map，根mask7。
    bool read_tactical_graph(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind46的40B AI region graph头；调用合同同read_collision_map，根mask7。
    bool read_ai_region_graphs(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind50的20440B graphics map头及私有结构；原根mask15，其余合同同上。
    bool read_graphics_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind51的376B graphics zone头；原根mask7，其余合同同上。
    bool read_graphics_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);

    /// @brief 读取地图根内已取固定字节的88B碰撞描述；几何与实体两条实际调用链共用。
    bool read_world_collision_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取已取固定字节的24B双数据引用；两槽分别是普通字节区与4B原始数组。
    bool read_world_dual_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
