#pragma once
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "materials.hpp"
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <qcodex/asset/scene.hpp>
#include "dependencies.hpp"
#include "content_lease.hpp"
#include "../native/shader_programs.hpp"
#include "../native/material_evidence.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    enum class MaterialReadPurpose {
        preview,
        export_fields,
        /// @brief 地图保留缺少贴图的原始槽和局部诊断。
        map_fields
    };
    // One source request owns the appearance, shared image identities and readers.
    class MaterialReader {
    public:
        MaterialReader(const source::SourceContext &,
            const asset::SourceReceipt &,
            asset::MaterialReadOptions,
            const native::CdnStore &,
            const compression::Oodle &,
            std::shared_ptr<native::Streams> &,
            ContentLease &,
            Dependencies &,
            native::ShaderPrograms &,
            std::stop_token,
            asset::ImageReadOptions = {},
            MaterialReadPurpose = MaterialReadPurpose::preview,
            std::optional<native::WorldMaterialReference> world_reference = {});
        bool read(std::shared_ptr<const LoadedSource>,
            std::size_t,
            std::uint32_t &operation_output,
            diagnostics::Failure &operation_failure);
        /// @brief 从碰撞图的环境材质取原生天空图像槽和辐亮度。
        struct SkyInputs {
            float radiance = 1;
            asset::SceneSkyProjection projection = asset::SceneSkyProjection::upper_hemisphere;
            std::optional<std::uint32_t> image_slot;
        };
        bool sky_inputs(std::shared_ptr<const LoadedSource>, std::size_t, bool, SkyInputs &, diagnostics::Failure &);
        bool prepare(diagnostics::Failure &operation_failure);
        bool prepare_meshes(asset::MeshView,
            diagnostics::Failure &operation_failure,
            const material::IProgramInputsResolver *resolver,
            const asset::SceneGeometry *scene = nullptr);
        asset::AppearanceData &appearance() {
            return prepared_appearance;
        }
        bool inspection(std::uint32_t, std::string &operation_output, diagnostics::Failure &operation_failure) const;
        bool take(
            asset::AppearanceData &operation_output, diagnostics::Failure &operation_failure, bool inspect = false);

    private:
        const source::SourceContext &game;
        const asset::SourceReceipt &parent;
        asset::MaterialReadOptions options;
        const native::CdnStore &cdn;
        const compression::Oodle &decoder;
        std::shared_ptr<native::Streams> &streams;
        ContentLease &lease;
        Dependencies &dependencies;
        native::ShaderPrograms &programs;
        std::stop_token cancel;
        asset::ImageReadOptions image_options;
        asset::AppearanceData prepared_appearance;
        MaterialReadPurpose purpose;
        /// @brief World 预览实际调用方的冻结切口；不向 Model2 或原字段导出授予权限。
        std::optional<native::WorldMaterialReference> world_reference;
        std::vector<native::MaterialSnapshot> material_snapshots;
    };
} // namespace qcodex::asset_readers::ff24::catalog_detail
