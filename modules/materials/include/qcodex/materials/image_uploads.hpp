#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/materials/pass_planner.hpp>

namespace qcodex::materials {
    /**
     * @brief 某个图像和视图准备失败的局部诊断。
     */
    struct ImageUploadDiagnostic {
        std::uint32_t image = 0;
        material::TextureView view;
        asset::DataDiagnostic diagnostic;
    };
    /**
     * @brief 纹理上传保留的原始布局、来源摘要和 mip 对应信息。
     * @note 纹理 ID 重定位时仍保留来源事实，不保留原生私有载荷。
     */
    struct ImageUploadSource {
        std::string logical_key, source, source_sha256;
        std::array<std::uint32_t, 4> native_extent{};
        std::uint32_t internal_format = 0, dxgi_format = 0, mip_count = 0;
        asset::ImageDimension dimension = asset::ImageDimension::d2;
        std::optional<std::uint32_t> selected_mip;
        std::optional<asset::DataDiagnostic> diagnostic, image_diagnostic;
        bool native_preview_omitted = false;
    };
    /**
     * @brief 共享图像上传资源与实际 resident 纹理，保留逐图像失败。
     */
    struct PreparedImageUploads {
        std::vector<render::PassResource> resources;
        std::map<std::pair<std::uint32_t, material::TextureView>, ResidentTexture> textures;
        std::map<std::pair<std::uint32_t, material::TextureView>, ImageUploadSource> sources;
        std::vector<ImageUploadDiagnostic> diagnostics;
        /// @note 描述完整规划上传；只有原生执行创建成功后场景才可发布 resident 状态，绘制前先录制上传。
        std::optional<ResidentTexture> resolve(const TextureInput &) const;
        /// @brief 核对本槽来源输入及其声明纹理均已规划可用上传；实际 GPU 完成仍由执行器核验。
        bool ready(const PreparedMeshMaterial &) const;
        /** @brief 核验实例显式引用的图像均有匹配维度的上传计划；缺省纹理仍使用声明默认值。
         * @param[out] operation_failure 仅失败时有效，保留首个图像、binding 和实际准备诊断，不代表 GPU 上传完成。
         */
        bool ready(const Instance &, qcodex::diagnostics::Failure &operation_failure) const;
        /// @brief 借用本槽首个声明图像视图的上传失败；diagnostics 修改或对象销毁后指针失效。
        const ImageUploadDiagnostic *failure(const PreparedMeshMaterial &) const;
    };
    bool prepare_images(const PreparedMaterials &,
        std::string prefix,
        PreparedImageUploads &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /// @brief 仅为变更的原图准备上传，其他不可变图像分配沿用旧资源。
    /// @param[in] donor 上一批已准备的只读图像，调用期间借用。
    /// @param[in] remap 已核验且原生载荷相同的新槽到旧槽映射。仅精确匹配的视图可复用上传定义。
    bool prepare_image_changes(const PreparedMaterials &,
        const asset::AppearanceData &,
        const PreparedImageUploads &previous,
        std::span<const std::uint32_t> changed,
        PreparedImageUploads &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const PreparedImageUploads *donor = nullptr,
        const std::map<std::uint32_t, std::uint32_t> &remap = {});
} // namespace qcodex::materials
