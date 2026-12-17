#pragma once
#include "models.hpp"
#include <qcodex/asset/scene.hpp>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 借用当前来源图中已解析的模型，变换为参考姿态下的世界矩阵。
    struct ScenePart {
        fastfile::zone::View model;
        asset::SceneTransform transform;
        std::uint32_t index;
        std::string label;
    };

    /// @brief 按组合模型的展开表生成部件，保留多次引用同一模型的独立实例。
    bool composite_parts(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::vector<ScenePart> &,
        diagnostics::Failure &,
        std::stop_token);

    /// @brief 按地图原始键取得 MapEnts，读取有直接模型设置事件的初始状态。
    bool scriptable_parts(const fastfile::PackageGraph &,
        std::uint64_t,
        std::vector<ScenePart> &,
        std::vector<asset::DataDiagnostic> &,
        diagnostics::Failure &,
        std::stop_token);
}
