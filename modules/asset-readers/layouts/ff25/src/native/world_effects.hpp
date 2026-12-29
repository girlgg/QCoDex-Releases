#pragma once
#include "fastfile/package.hpp"
#include "models.hpp"
#include <qcodex/asset/scene.hpp>

namespace qcodex::asset_readers::ff25::native {
    class MaterialReader;
    /// @brief 按世界键读取主表和实体表。内容缺口按表诊断，取消或来源失效时丢弃整次准备。
    bool read_world_effects(const fastfile::PackageGraph &graph,
        fastfile::zone::View wrapper,
        std::uint64_t world_key,
        const ModelStreamReader &stream,
        MaterialReader *materials,
        asset::SceneGeometry &scene,
        diagnostics::Failure &failure,
        std::stop_token stop,
        SceneModelCoverage target);
}
