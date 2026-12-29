#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/asset/image.hpp>
#include <qcodex/material/geometry.hpp>
#include <qcodex/material/instance.hpp>
#include <qcodex/material/support.hpp>
#include <memory>
#include <span>
#include <set>

namespace qcodex::asset {
    /// @brief 提供方核验的原始语义标识与槽号，槽号不是数组下标。
    struct MaterialSourceBinding {
        std::uint32_t semantic = 0, slot = 0;
    };
    /// @brief 原生字段 JSON 与资源绑定，图像关系由 MaterialData::texture_slots 唯一持有。
    struct MaterialNativeFields {
        std::string fields_json;
        std::vector<MaterialSourceBinding> bindings;
    };
    /**
     * @brief 原始材质槽及声明图像索引，无法解析时保留局部诊断。
     */
    struct MaterialTextureSlot {
        std::uint32_t index = 0;
        std::optional<std::uint32_t> image;
        std::optional<DataDiagnostic> diagnostic;
        /// @brief 提供方从绑定表读取的资源编号。允许多个，编号本身不声明用途。
        std::vector<std::uint32_t> resources;
    };
    /// @brief 提供方核验的原生常量绑定。原始字节不推断数值类型和单位。
    struct MaterialConstant {
        std::uint32_t resource = 0, slot = 0;
        std::vector<std::uint8_t> bytes;
    };
    /**
     * @brief 材质来源输入尚未请求、已准备或不可用的实际状态。
     * @note 识别只产生实例描述；来源输入与 GPU 准备分别执行，此实例不证明材质可绘制。
     */
    enum class MaterialSourcePreparation {
        not_requested,
        ready,
        unavailable
    };
    /**
     * @brief 一个原生匹配候选的技术、实例、来源准备状态和诊断。
     */
    struct MaterialResolution {
        std::optional<std::uint32_t> technique;
        /// @brief 已选本机路径的描述；来源失败时可保留检查证据，不表示可执行。
        /// @note 执行前还须检查 diagnostic、source_preparation 及所需几何/实例输入。
        std::optional<material::InstanceDesc> instance;
        std::optional<DataDiagnostic> diagnostic;
        MaterialSourcePreparation source_preparation = MaterialSourcePreparation::not_requested;
        /// @brief 当前候选实际启用路径的支持程度；与来源读取及执行状态独立。
        material::SupportAssessment support;
    };
    /**
     * @brief 提供方生成的材质匹配候选与当前选择索引。
     */
    struct MaterialAdaptation {
        std::size_t selected = 0;
        std::vector<MaterialResolution> candidates;
    };
    /**
     * @brief 原始材质槽、私有载荷及可选预览适配；未知图像语义不推断。
     */
    struct MaterialData {
        std::string logical_key;
        std::vector<MaterialTextureSlot> texture_slots;
        std::vector<DataDiagnostic> diagnostics;
        ProviderPayload payload;
        std::optional<MaterialAdaptation> adaptation;
        std::optional<std::string> name;
        std::optional<std::uint32_t> base_color;
        /// @note 提供方生成的检查值与其不透明私有载荷分开保存。
        std::string inspection_json;
        /// @brief 提供方已核验原始技术均混合颜色、读取深度及关闭深度写入。
        bool native_read_only_blend = false;
        /// @brief 独立材质和模型通过 native_fields 请求的原始字段。
        std::optional<MaterialNativeFields> native_fields;
        std::vector<MaterialConstant> constants;
    };
    /**
     * @brief 材质声明图像、提供方私有读取载荷及局部诊断。
     */
    struct MaterialImage {
        ImageData description;
        ProviderPayload payload;
        std::optional<DataDiagnostic> diagnostic;
        /// @brief 真实贴图在同一来源收据中的依赖 ID，供原始记录导航；派生图像可为空。
        std::string source_asset_id;
    };
    /**
     * @brief 实例输入来自预览 identity、场景模型或当前不可用。
     */
    enum class MaterialInstanceSource {
        preview_identity,
        scene_model,
        unavailable
    };
    /**
     * @brief 单放置实例的材质输入与实际来源诊断。
     */
    struct MaterialInstancePreparation {
        MaterialInstanceSource source = MaterialInstanceSource::unavailable;
        std::optional<std::uint32_t> placement;
        std::optional<material::InstanceMaterialInputs> inputs;
        std::optional<DataDiagnostic> diagnostic;
    };
    using MaterialInstancePreparations = std::vector<MaterialInstancePreparation>;
    /// @brief 投影实际使用的遮罩运算，与相机混合模式无关。
    enum class SunCoverage : std::uint8_t {
        solid,
        threshold,
        footprint,
        dimension_gain,
        /// @brief 在片元插值之后、计算细导数和采样之前限制 UV 到单位区间。
        clamped_dimension_gain
    };

    /// @brief 网格的方向光投影输入。遮罩与主 UV 变换由同一材质实例提供。
    struct SunDepth {
        bool two_sided = false;
        SunCoverage coverage = SunCoverage::solid;
        /// @brief 为真时读取原始顶点颜色的高字节，否则静态权重为一。
        bool vertex_weight = false;
    };

    /** @brief 与选定不透明表面共用几何的原生相机深度准备。 */
    struct CameraDepthPrepass {
        material::CameraDepthBias bias;
        bool two_sided = false;
    };
    /**
     * @brief 某网格 / 规则候选的原生顶点材质输入与支持情况。
     */
    struct MaterialVertexPreparation {
        std::uint32_t mesh_index = 0;
        std::string rule_id, algorithm, program, variant;
        /// @brief 不可变输入；外观快照或候选拷贝只复制所有权。
        std::shared_ptr<const material::VertexMaterialInputs> inputs;
        std::optional<DataDiagnostic> diagnostic;
        std::uint32_t instance_channels = 0;
        /// @brief 本候选的原生放置输入，来源等价的网格可共享同一组。
        std::shared_ptr<const MaterialInstancePreparations> instances;
        bool selected = false;
        /// @brief 提供方已核验相机深度 technique 与表面使用同一组位置及实例变换。
        std::optional<CameraDepthPrepass> camera_depth_prepass;
        /// @brief 方向光深度的已核验输入。空值表示不参与该投影。
        std::optional<asset::SunDepth> sun_depth;

        /// @brief 借用有序实例输入，视图有效至实例输入所有权释放。
        std::span<const MaterialInstancePreparation> instance_preparations() const {
            return instances ? std::span<const MaterialInstancePreparation>(*instances)
                             : std::span<const MaterialInstancePreparation>{};
        }
    };
    /// @brief 实际选中的原生材质查表行。资产 ID 来自本次场景来源收据。
    struct MaterialBindingSource {
        std::string table_asset, placement_asset, scope_asset, selector_asset;
        std::string mesh_file_guid, mesh_export_guid;
        std::uint32_t table_row = 0, original_slot = 0, selector = 0;
        std::uint64_t compiled_key = 0;
    };

    /**
     * @brief 模型原始材质槽及其解析材质、顶点候选和诊断。
     */
    struct ModelMaterialBinding {
        std::uint32_t slot = 0;
        std::optional<std::uint32_t> material;
        std::optional<DataDiagnostic> diagnostic;
        std::vector<MaterialVertexPreparation> vertex_candidates;
        std::optional<MaterialBindingSource> source;
    };
    /**
     * @brief 模型槽、材质和全部声明图像的共同外观来源数据。
     */
    struct AppearanceData {
        std::vector<ModelMaterialBinding> model_slots;
        std::vector<MaterialData> materials;
        std::vector<MaterialImage> images;
        /// @note 共享检查值，例如文档图像表。
        std::string inspection_json;
        /// @brief 原始视觉环境提供的只读着色数据，布局仅由所属提供方与对应管线解释。
        std::optional<ProviderPayload> shading_environment;
        /// @brief 核验原生材质字段、唯一槽号、绑定与声明图像索引，不代替图像正文校验。
        bool validate_native_fields(diagnostics::Failure &failure) const {
            for (const auto &material : materials) {
                if (!material.native_fields || material.native_fields->fields_json.empty() ||
                    material.logical_key.empty() || material.logical_key.find('\0') != std::string::npos) {
                    failure = {"invalid_content",
                        localization::message("message.model-source.source_material_fields_or_references_are_invalid")};
                    return false;
                }
                std::set<std::uint32_t> slots;
                for (const auto &slot : material.texture_slots) {
                    if (!slots.insert(slot.index).second || (slot.image && *slot.image >= images.size())) {
                        failure = {"invalid_content", "Duplicate material slot or invalid image index"};
                        return false;
                    }
                }
                for (const auto &binding : material.native_fields->bindings) {
                    if (!slots.contains(binding.slot)) {
                        failure = {"invalid_content", "Native material binding refers to an undeclared slot"};
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 材质准备面向几何预览或独立实例预览的明确用途。
     */
    enum class MaterialPreviewPurpose {
        geometry,
        material_instance
    };
    /**
     * @brief 选定材质实例及其对应的顶点准备候选。
     * @note 仅为文档局部预览投影，不替代原始来源或导出数据。
     */
    struct MaterialPreview {
        std::uint32_t material = 0;
        qcodex::material::InstanceDesc instance;
        std::vector<MaterialVertexPreparation> vertices;
    };
    /**
     * @brief 材质读取参数；native_fields 用于原始导出，all_images 要求所需全部声明图像。
     */
    struct MaterialReadOptions {
        bool shaders = false, images = false;
        StreamProgressSink stream_progress;
        bool native_fields = false;
        ImageReadOptions image_options;
        bool all_images = false;
        /// @brief 请求独立材质实例；只读检查和原始导出不启动绘制选择。
        bool preview_instance = false;
        /// @brief 提供方原生材质目录的可选零基行号。
        std::optional<std::uint32_t> entry_ordinal;
        /// @brief 独立预览显式选择的原生程序来源；由材质提供方核验并读取。
        std::optional<AssetRef> program_source;
    };
}
