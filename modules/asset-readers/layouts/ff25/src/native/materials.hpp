#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "shaders.hpp"
#include "images.hpp"
#include "cod_material_system.hpp"
#include "material_evidence.hpp"
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/model_source.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    // Values are document-local indices; only this provider interprets native fields.
    class MaterialReader final {
    public:
        /// @brief 原生材质读取器。export_materials 存在时，按本次 Appearance 的定义索引写入原始导出字段。
        MaterialReader(const fastfile::PackageGraph &graph,
            std::stop_token stop,
            const qcodex::material::IProgramInputsResolver &programs,
            ShaderReader *shaders = nullptr,
            std::vector<asset::MaterialSourceData> *export_materials = nullptr)
            : graph(graph), stop(stop), programs(programs), shaders(shaders), export_materials(export_materials) {}
        bool material(fastfile::zone::View, std::uint32_t &operation_output, diagnostics::Failure &operation_failure);
        /** @brief 天空材质的原始采样输入。序列路径从对象绑定读取图像。 */
        struct SkyProgram {
            /** @brief 从原包材质槽引用主层位移与过渡图像，以及原常量。 */
            struct Distortion {
                fastfile::zone::View vectors, blend;
                std::array<float, 4> sampling;
            };
            float radiance = 1;
            bool sequence_inputs_verified = false;
            asset::SceneSkyProjection projection = asset::SceneSkyProjection::upper_hemisphere;
            std::optional<fastfile::zone::View> image;
            std::optional<fastfile::zone::View> blend_color, blend_mask;
            std::optional<Distortion> distortion;
        };
        /// @brief 按已验证原生着色器核验天空图像、倍率与投影。
        bool sky_program(fastfile::zone::View, bool sequence, std::optional<SkyProgram> &, diagnostics::Failure &);
        /// @brief 为独立材质预览固定经核验的普通表面请求；须在图像和程序准备前调用。
        bool set_instance_preview_request(std::uint32_t index, diagnostics::Failure &failure);
        /** @brief 在任何材质准备前消费调用方的私有参考策略；缺席保持旧 ordinary 域。 */
        bool reference_material_request(const std::optional<asset::ProviderPayload> &, diagnostics::Failure &);
        /** @brief 仅实际 World geometry_preview 调用方在读取前声明文件参考表面选择。
         * @note 普通 scene、原始导出及独立材质读取不调用此入口。
         */
        void request_reference_world_surface();
        /** @brief 实际 World geometry_preview 另行冻结曲线帧参考权限及完整原根；静态World权限不隐含该能力。 */
        void request_reference_world_spline(const asset::AssetRef &);
        /** @brief 只在已声明 World 预览的自身 F835 完整程序槽上准备独立 spline 帧；不改变原槽。
         * @param[out] eligible 成功核验实际 colour/pre 身份后为真，未匹配保持旧曲线来源门。
         */
        bool spline_frame_requested(std::uint32_t slot, bool &eligible, diagnostics::Failure &failure) const;
        /** @brief 将已生成曲线绑定至独立预览材质槽，完整保留原引用、raw 字段、图像编号与 leases。
         * @note 同一 Appearance 内按原材质/槽复用；不按 logical_key 合并不同参考上下文。
         */
        bool bind_spline_reference(asset::MeshData &,
            const asset::AssetRef &world,
            std::vector<std::optional<std::string>> &scene_keys,
            diagnostics::Failure &);
        bool model(fastfile::zone::View,
            const asset::ModelGeometry &,
            diagnostics::Failure &operation_failure,
            bool all_lods = false,
            std::uint32_t base = 0);
        bool scene_materials(std::span<const std::optional<fastfile::zone::View>>,
            std::vector<std::optional<std::string>> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::GeometryReadProgressSink &progress = {});
        bool world_auxiliary_only(
            std::uint32_t slot, bool &operation_output, diagnostics::Failure &operation_failure) const;
        bool take(asset::AppearanceData &operation_output, MaterialError &operation_failure, bool inspect = false);
        bool references(const asset::AssetRef &,
            std::uint64_t ordinal_base,
            std::string part,
            bool model_slots,
            asset::ReferenceDiscovery &operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @brief 使用本次物化的图像位置绑定可导航的目录引用，保留独立于图像像素的来源身份。
        bool bind_image_references(
            const std::function<bool(fastfile::zone::View, std::optional<asset::AssetRef> &, diagnostics::Failure &)> &,
            std::vector<asset::AssetRef> &,
            diagnostics::Failure &);
        bool inspection(std::uint32_t material, std::string &operation_output, MaterialError &operation_failure);
        bool acquire_images(const StreamReader &extract,
            MaterialError &operation_failure,
            const asset::ImageReadOptions &options = {},
            bool all_images = false,
            const asset::GeometryReadProgressSink &progress = {},
            std::optional<std::uint32_t> base_material_texture_edge = {});
        bool acquire_source_images(
            const asset::ImageReadOptions &, const StreamReader &, MaterialError &operation_failure);
        asset::AppearanceData take_native() {
            return std::move(this->result);
        }
        bool prepare_preview_geometry(const asset::ModelGeometry *, MaterialError &operation_failure);
        /// @brief 准备模型的选中顶点与实例输入；显式检查时准备全部候选。
        bool prepare_vertices(
            const asset::ModelGeometry &model, bool inspect_candidates, MaterialError &operation_failure) {
            return prepare_vertices(model.meshes, nullptr, inspect_candidates, operation_failure);
        }
        /// @brief 使用场景放置准备选中输入；显式检查时准备全部候选。
        bool prepare_vertices(
            const asset::SceneGeometry &scene, bool inspect_candidates, MaterialError &operation_failure) {
            return prepare_vertices(scene.meshes, &scene, inspect_candidates, operation_failure);
        }

    private:
        using View = fastfile::zone::View;
        bool inspection_material(std::uint32_t,
            std::string &operation_output,
            MaterialError &operation_failure,
            bool include_images = false);
        std::vector<material_evidence::ImageInspection> inspection_images() const;
        bool copy(View, std::size_t, fastfile::Bytes &operation_output, diagnostics::Failure &operation_failure) const;
        /// @brief 从同一次读取的原始字段及已绑定图像表记录一个导出材质。
        bool record_export_material(const asset::MaterialData &,
            const material_evidence::MaterialSnapshot &,
            std::optional<View> image_refs,
            std::size_t image_stride,
            std::size_t image_field,
            diagnostics::Failure &) const;
        bool array_view(
            View, std::size_t, std::size_t, View &operation_output, diagnostics::Failure &operation_failure) const;
        bool array_bytes(View,
            std::size_t,
            std::size_t,
            fastfile::Bytes &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool image(View, std::uint32_t &operation_output, diagnostics::Failure &operation_failure);
        bool acquire_image(std::uint32_t,
            const asset::ImageReadOptions &,
            const StreamReader &,
            MaterialError &operation_failure,
            std::stop_token);
        bool shader(std::optional<View>,
            const char *,
            std::optional<material_evidence::Shader> &operation_output,
            diagnostics::Failure &operation_failure);
        bool technique(View,
            std::uint32_t,
            material_evidence::Technique &operation_output,
            diagnostics::Failure &operation_failure);
        bool techset(std::optional<View>,
            std::optional<material_evidence::Techset> &operation_output,
            diagnostics::Failure &operation_failure);
        bool fetch_shaders(std::optional<material_evidence::Techset> &, diagnostics::Failure &operation_failure);
        bool evaluate(std::uint32_t, MaterialProgramEvaluation *&operation_output, MaterialError &operation_failure);
        bool prepare_vertices(std::span<const asset::MeshData>,
            const asset::SceneGeometry *,
            bool inspect_candidates,
            MaterialError &operation_failure);
        const fastfile::PackageGraph &graph;
        std::stop_token stop;
        const qcodex::material::IProgramInputsResolver &programs;
        asset::AppearanceData result;
        std::map<View, std::uint32_t> materials, images;
        ShaderReader *shaders;
        std::vector<asset::MaterialSourceData> *export_materials;
        std::map<fastfile::Bytes, std::vector<View>> shader_sources;
        /// @brief 由真实 model 槽调用建立的普通三角形准备域；原始读取不据此启动程序准备。
        std::set<std::uint32_t> ordinary_model_materials;
        /// @brief 实际 World 参考预览声明及其真实材质槽，不由原始材质字段推断。
        bool world_surface_requested = false;
        std::optional<asset::AssetRef> spline_world_reference;
        std::set<std::uint32_t> reference_world_materials;
        /// @brief 此 reader 的显式武器参考策略；不由 model 槽存在或原生字段推断。
        std::optional<std::string> camo_reference_policy;
        /// @brief 调用方明确冻结的工作台发光倍率，缺席不从材质或原生当前帧推断。
        std::optional<material_evidence::PreviewReferenceEmission> reference_emission;
        /// @brief 调用方明确冻结的工作台光学深度参考；原始读取与其它调用不自动授予。
        std::optional<material_evidence::PreviewOpticalReference> optical_reference;
        std::map<std::uint32_t, std::uint32_t> spline_materials, spline_slots;
        std::map<std::uint32_t, MaterialProgramEvaluation> evaluations;
        std::map<std::uint32_t, asset::MaterialResolution> basic_previews;
        std::map<std::uint32_t, asset::DataDiagnostic> basic_preview_failures;
        std::map<View, std::optional<material_evidence::Techset>> techsets;
        std::map<std::uint32_t, View> material_techsets;
    };
} // namespace qcodex::asset_readers::ff25::native
