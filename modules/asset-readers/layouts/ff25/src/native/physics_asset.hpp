#pragma once
#include "fastfile/package.hpp"
#include "physics_asset_layouts.hpp"
#include <qcodex/asset/data.hpp>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 读取有界 TAG0 刚体和约束，未知形状记录仍可检查。 */
    bool read_physics_asset(fastfile::ByteSpan,
        const physics_layout::Layouts &,
        std::uint32_t bodies,
        std::uint32_t constraints,
        asset::ModelPhysics &,
        diagnostics::Failure &,
        std::stop_token);

    /// @brief 从原始载荷投影经核验的 TAG0 块和相对引用，字段偏移基于载荷起点。
    asset::DataValue physics_payload_fields(fastfile::ByteSpan,
        const physics_layout::Layouts &,
        std::uint32_t bodies,
        std::uint32_t constraints,
        diagnostics::Failure &issue,
        std::stop_token);
    /** @brief 仅在刚体名称和模型参考点支持同一个均匀相似变换时允许叠加。 */
    /** @brief 用原生骨骼键核验 ragdoll 刚体归属，并在参考点一致时发布模型坐标变换。
     * @return 达到唯一骨骼名称匹配条件。坐标变换仅在原参考姿态同时通过位置核对时发布。
     */
    bool align_physics(const asset::SkeletonData &, asset::ModelPhysics &);
}
