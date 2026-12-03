#pragma once
#include "cod_material_system.hpp"
#include <qcodex/asset/material.hpp>

namespace qcodex::asset_readers::ff25::native {
    bool material_source_record(const asset::ProviderPayload &,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        std::optional<std::uint32_t> technique,
        material::SourceRecord &operation_output,
        MaterialError &operation_failure);
    // Rebuild the selected rule against the retained source and current effective
    // program contract. Reference planning precedes actual image payload reads.
    bool prepare_material_source(const asset::MaterialData &,
        std::optional<std::uint32_t> technique,
        const material::InstanceDesc &authored,
        const material::ProgramInputSelection &,
        std::span<const asset::MaterialImage>,
        const material::IProgramInputsResolver &,
        bool require_payloads,
        material::InstanceDesc &operation_output,
        MaterialError &operation_failure,
        const material_evidence::PreviewDrawRequest *request_context = nullptr);
} // namespace qcodex::asset_readers::ff25::native
