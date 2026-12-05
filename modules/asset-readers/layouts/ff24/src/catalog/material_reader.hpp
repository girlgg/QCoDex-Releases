#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "materials.hpp"
#include <qcodex/asset/scene.hpp>
#include "dependencies.hpp"
#include "content_lease.hpp"
#include "../native/shader_programs.hpp"
#include "../native/material_evidence.hpp"
#include "../native/material_instance.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    enum class MaterialReadPurpose {
        preview,
        export_fields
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
        /** @brief 真实天空程序的辐亮度倍率和材质原图绑定。序列路径从地图对象选择图像。 */
        struct SkyProgram {
            float radiance = 1;
            asset::SceneSkyProjection projection = asset::SceneSkyProjection::upper_hemisphere;
            std::optional<std::uint32_t> image_slot;
        };
        /// @brief 按已核验的天空像素程序准备原材质输入和方向编码。
        bool sky_program(std::shared_ptr<const LoadedSource>, std::size_t, bool, SkyProgram &, diagnostics::Failure &);
        /// @brief 核验只有水面辅助阶段的源材质。索引由本读取器的 read 返回。
        bool world_auxiliary_only(std::uint32_t material) const;
        bool prepare(diagnostics::Failure &operation_failure, const asset::ModelGeometry *model = nullptr);
        bool prepare_meshes(std::span<const asset::MeshData>,
            diagnostics::Failure &operation_failure,
            const asset::ModelGeometry *model = nullptr,
            const asset::SceneGeometry *scene = nullptr);
        asset::AppearanceData &appearance() {
            return prepared_appearance;
        }
        bool inspection(std::uint32_t, std::string &operation_output, diagnostics::Failure &operation_failure) const;
        /** @brief 输出带原 Source54 粒雨法线和投影天气比较的同快照材质索引。 */
        std::vector<std::uint32_t> projected_weather_receivers() const;
        bool take(
            asset::AppearanceData &operation_output, diagnostics::Failure &operation_failure, bool inspect = false);

    private:
        /// @brief 本格式分别核验的两个固定数值图像来源，不解析其他提供方的私有布局。
        enum class NativeLightImage {
            brdf_energy,
            eye_irradiance,
            thin_film,
            source37_noise
        };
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
        std::vector<native::MaterialBindingInspection> bindings;
        native::MaterialNativeLightInputs native_light;
        bool native_light_requested = false;
        bool eye_light_requested = false;
        bool source37_noise_requested = false;
        /// @brief source34 单独保留解析结果；多 mip/SRV/s2 不借用 source33 的单 mip 资格。
        bool film_light_requested = false;
        /// @brief 通过正常 kind21 依赖解析保留 source33/source80 的固定数值图像与完整来源观察。
        bool prepare_native_light(NativeLightImage, diagnostics::Failure &operation_failure);
    };
} // namespace qcodex::asset_readers::ff24::catalog_detail
