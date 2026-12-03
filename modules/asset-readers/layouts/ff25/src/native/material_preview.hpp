#pragma once
#include "material_packet.hpp"
#include <qcodex/asset/source.hpp>
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::asset_readers::ff25::native {
    bool prepare_material_preview(const asset::SourceReceipt &,
        const asset::AppearanceData &,
        std::uint32_t,
        const material::InstanceDesc &,
        asset::MaterialPreviewPurpose,
        std::span<const asset::MeshData>,
        const asset::SceneGeometry *,
        const material::IProgramInputsResolver &,
        asset::MaterialPreview &operation_output,
        MaterialError &operation_failure,
        std::stop_token);
}
