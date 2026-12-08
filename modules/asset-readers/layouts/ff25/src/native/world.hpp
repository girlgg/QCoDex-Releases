#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "models.hpp"
#include "world_transients.hpp"
#include "materials.hpp"
#include <qcodex/asset/scene.hpp>
namespace qcodex::asset_readers::ff25::native {
    bool read_world(const fastfile::PackageGraph &,
        fastfile::zone::View wrapper,
        const ModelStreamReader &,
        MaterialReader &,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        asset::GeometryCoverage *coverage = nullptr,
        const asset::AssetRef *root = nullptr,
        const WorldZoneReader &external = {},
        const asset::GeometryReadProgressSink &progress = {},
        bool coarse_static_lods = false);
    bool read_world_data(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const ModelStreamReader &,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        asset::GeometryCoverage *,
        const asset::AssetRef *,
        const WorldZoneReader &external = {});

} // namespace qcodex::asset_readers::ff25::native
