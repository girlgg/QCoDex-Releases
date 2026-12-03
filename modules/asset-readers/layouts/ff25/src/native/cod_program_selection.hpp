#pragma once
#include "cod_material_system.hpp"

namespace qcodex::asset_readers::ff25::native {
    bool material_record_state(const material_evidence::MaterialSnapshot &raw,
        std::optional<std::uint32_t> technique,
        const CodPreparedProgram &,
        const MaterialDemand &,
        bool coverage,
        material::StateOverride &operation_output,
        MaterialError &operation_failure);
    /** @brief 从已独立准备的实际路径产生选择或领域诊断，不执行来源读取。 */
    MaterialProgramResolution select_cod_program(
        std::optional<std::uint32_t> technique, std::span<const CodProgramOutcome>);
} // namespace qcodex::asset_readers::ff25::native
