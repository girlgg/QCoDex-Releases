#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/preview/rendering.hpp>
#include <map>

namespace qcodex::preview {
    /// @brief 原始局部材质槽到显式参数覆盖；组合来源通过 composition_materials 转换。
    using MaterialOverrides = std::map<std::uint32_t, material::Values>;
    /** @brief 完整准备结果；previews 保留提供方投影，组合时只调整展示索引。 */
    struct MaterialPreparation {
        PreparedGeometry geometry;
        std::map<std::uint32_t, std::shared_ptr<const asset::MaterialPreview>> previews;
    };
    /** @brief 材质基本体的完整来源与编辑视图；组合映射使用来源装配结果。 */
    struct MaterialPrimitiveRequest {
        Source source;
        std::shared_ptr<const asset::SourceReceipt> receipt;
        std::shared_ptr<const asset::AppearanceData> appearance;
        std::uint32_t material = 0;
        int shape = 1;
        std::optional<material::InstanceDesc> edited;
        std::optional<material::Values> overrides;
        std::span<const std::pair<std::size_t, std::uint32_t>> composition_materials;
        std::vector<std::shared_ptr<const asset::AppearanceData>> part_appearances;
        /// @brief 缺少原生几何输入时允许退化预览。严格捕获保留该错误。
        bool diagnostic_for_missing_channels = false;
    };
    /** @brief 基本体准备值；退化时保留未能执行原生程序的原因。 */
    struct MaterialPrimitivePreparation {
        PreparedGeometry geometry;
        std::optional<diagnostics::Failure> diagnostic;
        /// @brief 原生程序需要资产顶点、放置数据或场景接收面，无法在基本体上执行。
        bool requires_asset_geometry = false;
        /// @brief 仅绘制程序已明确声明且实际绑定的底色纹理。
        bool base_color_only = false;
    };
    /** @brief 重准备原始来源、核对基本体输入并准备共享几何和图像；成功后仍需前端核对请求代次。
     * @param[in] service 需要原生重准备时的提供方服务；使用已准备 edited 冻结值时允许为空。
     * @note 没有 edited 的覆盖先核对 editable 参数，再经提供方重准备，不直接修改 GPU 参数。
     */
    bool prepare_material_primitive_source(const MaterialPrimitiveRequest &,
        const catalog::Service *,
        const pipeline::Pipeline &,
        MaterialPrimitivePreparation &,
        diagnostics::Failure &,
        std::stop_token = {});
    /**
     * @brief 替换不可变图像视图并准备实际绑定所需上传；不修改原始来源或旧准备结果。
     * @note 补载图像的 lease 由调用方持有并在发布前复核。
     */
    bool prepare_material_images(const materials::PreparedMaterials &,
        std::shared_ptr<const asset::AppearanceData>,
        std::string_view,
        std::shared_ptr<const materials::PreparedMaterials> &,
        std::shared_ptr<const materials::PreparedImageUploads> &,
        diagnostics::Failure &,
        std::stop_token = {});
    /**
     * @brief 经提供方重新准备覆盖，统一更新材质、图像上传与关联几何或组合。
     * @param[in] base 保留原始局部槽、组合映射和部件；未修改部件共享原有准备结果。
     * @param[in] appearance 原生来源的当前图像视图；组合使用各部件自己的视图。
     * @note 同步 CPU 业务；失败或取消不发布输出。调用方仍核对文档代次及补载 lease。
     */
    bool prepare_material_update(const Source &,
        const PreparedGeometry &base,
        std::shared_ptr<const asset::AppearanceData> appearance,
        const MaterialOverrides &,
        const catalog::Service &,
        const pipeline::Pipeline &,
        MaterialPreparation &,
        diagnostics::Failure &,
        std::stop_token = {});
}
