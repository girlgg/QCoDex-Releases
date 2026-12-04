#pragma once
#include <qcodex/materials/declaration_values.hpp>
#include "material_bindings.hpp"
#include <qcodex/asset/material.hpp>
#include <span>

namespace qcodex::asset_readers::ff25::native {
    struct MaterialGlobalImageRequest {
        std::string slot;
        /// @brief 原生阶段键，或独立 resolve 使用的原生图像键（image: 命名空间）。
        std::string owner_key;
        std::uint32_t resource;
        /// @brief 代码纹理所属的原生来源配置；空值使用未分域的声明。
        std::string source_profile;
    };
    bool validate_material_image_plan(
        const materials::Declaration &schema, const materials::Declaration &contract, MaterialError &operation_failure);
    bool validate_material_image_sources(
        const MaterialPacket &, const MaterialDemand &, MaterialError &operation_failure);
    bool material_sample_formats(const materials::Declaration &contract,
        std::string_view slot,
        std::vector<std::uint32_t> &operation_output,
        MaterialError &operation_failure);
    bool material_global_image_key(std::uint32_t resource,
        std::string_view source_profile,
        std::uint64_t &operation_output,
        MaterialError &operation_failure);
    bool material_global_image_matches(std::uint32_t resource,
        std::string_view source_profile,
        const asset::ImageData &,
        bool &operation_output,
        MaterialError &operation_failure);
    bool material_global_image_requests(const material_evidence::MaterialSnapshot &raw,
        const MaterialDemand &,
        std::optional<std::uint32_t> technique,
        std::vector<MaterialGlobalImageRequest> &operation_output,
        MaterialError &operation_failure);
    bool publish_material_images(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        std::optional<std::uint32_t> technique,
        std::span<const asset::MaterialImage>,
        NativeMaterialBindings &,
        MaterialError &operation_failure);
    bool material_image_reads(const materials::Declaration &contract,
        const NativeMaterialBindings &,
        std::map<std::uint32_t, asset::ImageReadOptions> &operation_output,
        MaterialError &operation_failure);
    bool validate_material_image_payloads(const materials::Declaration &contract,
        const NativeMaterialBindings &,
        std::span<const asset::MaterialImage>,
        MaterialError &operation_failure);
    bool validate_material_data_tables(const materials::Declaration &contract,
        const NativeMaterialBindings &,
        std::span<const asset::MaterialImage>,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
