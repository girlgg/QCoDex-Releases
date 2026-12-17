#pragma once
#include <qcodex/asset/scene.hpp>
#include <qcodex/forward/scene_techniques.hpp>

namespace qcodex::pipeline {
    /** @brief 为本地前向预览准备贴花查找网格及原生纹理数组。成功时无可用记录返回空指针。 */
    bool prepare_static_decals(std::span<const asset::SceneDecals>,
        std::shared_ptr<const render::StaticDecalInputs> &,
        diagnostics::Failure &,
        std::stop_token);
}
