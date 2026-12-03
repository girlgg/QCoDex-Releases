#pragma once
#include "dependencies.hpp"
#include <qcodex/asset/physics.hpp>

namespace qcodex::asset_readers::ff24::catalog_detail {
    /** @brief 由 XModel 原生物理槽准备已绑定的凸体预览。
     * @note dependencies 保留跨包物理来源和反射库的读取收据；本包物理来源由 output 持有完整目录引用。
     */
    bool model_physics(const ResolvedRecord &model,
        const asset::AssetRef &ref,
        const catalog::IReferences &references,
        Dependencies &dependencies,
        std::shared_ptr<const asset::ModelPhysics> &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
}
