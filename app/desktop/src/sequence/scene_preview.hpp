#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "catalog/geometry_preview.hpp"
#include <qcodex/sequences/scene.hpp>
#include <qcodex/composition/characters.hpp>

namespace qcodex::desktop {
    /// @brief 将桌面展示数据适配为共享业务准备输入，保留部件与原始索引。
    preview::PreparedGeometry native_geometry(const PreparedGeometryPreview &);
    bool prepare_sequence_geometry(const sequence::Scene &,
        std::span<const std::vector<PreparedGeometryPreview>>,
        std::span<const std::uint32_t> visibility_targets,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool assemble_composition_geometry(std::shared_ptr<const composition::ModelDocument>,
        std::span<const PreparedGeometryPreview>,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool prepare_composition_geometry(std::shared_ptr<const composition::ModelDocument>,
        const materials::Compiler &,
        PreparedGeometryPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const composition::RosterProgressSink & = {});
} // namespace qcodex::desktop
