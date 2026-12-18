#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "shaders.hpp"
#include "images.hpp"
#include "material_packet.hpp"
#include "material_evidence.hpp"
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/model_source.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <set>
#include <map>
#include <qcodex/asset_readers/model/material_preview.hpp>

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
        /// @brief 天空的原生资源绑定。图像视图仅借用本次包图。
        struct SkyInputs {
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
        /// @brief 按环境行语义和完整布局解码图集，未匹配时输出空值。
        bool sky_inputs(fastfile::zone::View, bool sequence, std::optional<SkyInputs> &, diagnostics::Failure &);
        bool material(fastfile::zone::View, std::uint32_t &operation_output, diagnostics::Failure &operation_failure);
        /// @brief 为独立材质预览固定经核验的普通表面请求；须在图像和程序准备前调用。
        bool set_instance_preview_request(std::uint32_t index, diagnostics::Failure &failure);
        /** @brief 在任何材质准备前消费调用方的私有参考策略；缺席保持旧 ordinary 域。 */
        bool reference_material_request(const std::optional<asset::ProviderPayload> &, diagnostics::Failure &);
        /** @brief 仅实际 World geometry_preview 调用方在读取前声明文件参考表面选择。
         * @note 普通 scene、原始导出及独立材质读取不调用此入口。
         */
        void request_reference_world_surface();
        bool model(fastfile::zone::View,
            const asset::ModelGeometry &,
            diagnostics::Failure &operation_failure,
            bool all_lods = false,
            std::uint32_t base = 0);
        bool scene_materials(std::span<const std::optional<fastfile::zone::View>>,
            std::vector<std::optional<std::string>> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::GeometryReadProgressSink &progress = {});
        /// @brief 按已解析的原生声明组装普查候选，不读取贴图或顶点。
        bool prepare_declarations(MaterialError &);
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
        /// @brief 为选中基础材质准备网格顶点输入。
        bool prepare_vertices(std::span<const asset::MeshData>, MaterialError &operation_failure);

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
        /// @brief 逐材质准备真实输入请求，读图与声明普查共享规则。
        bool prepare_slot_input(std::uint32_t, std::optional<model::BasicMaterialInput> &, MaterialError &);
        bool fetch_shaders(std::optional<material_evidence::Techset> &, diagnostics::Failure &operation_failure);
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
        std::set<std::uint32_t> reference_world_materials;
        /// @brief 此 reader 的显式武器参考策略；不由 model 槽存在或原生字段推断。
        std::optional<std::string> camo_reference_policy;
        /// @brief 模型及世界表面的顶点通道和深度配对分别由层需求和实际 pass 决定。
        struct VertexRequest {
            bool paired_depth;
            std::optional<asset::SunDepth> sun_depth;
            qcodex::asset_readers::model::VertexInputsReader read;
        };
        std::map<std::uint32_t, VertexRequest> vertex_requests;
        std::map<std::uint32_t, asset::MaterialResolution> basic_previews;
        std::map<std::uint32_t, asset::DataDiagnostic> basic_preview_failures;
        std::map<View, std::optional<material_evidence::Techset>> techsets;
        std::map<std::uint32_t, View> material_techsets;
    };
} // namespace qcodex::asset_readers::ff25::native
