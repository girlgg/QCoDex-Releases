#pragma once
#include "../native/fastfile/package.hpp"

namespace qcodex::asset_readers::ff25::catalog_detail {
    /** @brief 沿当前模型的原生槽解析物理来源，核验目录身份及参考姿态。 */
    bool model_physics(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        const asset::SkeletonData *,
        const catalog::IReferences &,
        asset::SourceReceipt &,
        std::shared_ptr<const asset::ModelPhysics> &,
        diagnostics::Failure &,
        std::stop_token);

    /** @brief 复用已核验的原生视图和物理载荷范围。 */
    bool physics_contents(const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        asset::ModelPhysics &,
        diagnostics::Failure &,
        std::stop_token);
}
