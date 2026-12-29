#pragma once
#include "material_packet.hpp"
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::asset_readers::ff25::native {
    /// @brief 与模型首次准备共用相同的原生槽解释。
    std::optional<model::BasicMaterialInput> basic_slot_input(const material_evidence::MaterialSnapshot &,
        std::size_t image_count,
        asset::DataDiagnostic &failure,
        const model::BasicMaterialInput::ColorDistribution &distribution = {});
    /// @brief 从原生快照重新准备编辑后的基础表面。
    bool prepare_material_preview(const asset::AppearanceData &,
        std::uint32_t,
        const material::InstanceDesc &,
        asset::MeshView,
        const material::IProgramInputsResolver &,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
