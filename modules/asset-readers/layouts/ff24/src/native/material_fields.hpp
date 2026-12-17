#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "shader_programs.hpp"
#include "material_evidence.hpp"
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/asset/material.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    class Dependencies;
}
namespace qcodex::asset_readers::ff24::native {
    /** @brief 材质布局内真实 typed 槽；空 key 保留已声明但缺失的数组，不构造候选身份。 */
    struct MaterialAssetReference {
        std::string field, condition, diagnostic;
        std::uint32_t kind = 0;
        std::optional<std::uint64_t> key;
        std::optional<std::size_t> target;
    };
    /** @brief techset 私有 shader 的原字段及程序资源声明；不把私有对象或流键当成 AssetRef。 */
    struct MaterialShaderReference {
        std::string field;
        Bytes header;
        std::optional<std::string> name;
        std::uint32_t declared_bytes = 0;
        std::uint64_t data_reference = 0;
        std::optional<std::uint32_t> resident_bytes;
        bool resident_present = false;
    };
    /** @brief 以 mask bit 和 compact 原序定位私有 technique，保留未能读取的真实声明。 */
    struct MaterialTechniqueReference {
        std::string field, diagnostic;
        std::uint32_t mask_bit = 0, compact_index = 0;
        Bytes header;
        std::vector<MaterialShaderReference> shaders;
    };
    struct MaterialReferences {
        std::vector<MaterialAssetReference> assets;
        std::vector<MaterialTechniqueReference> techniques;
    };
    /** @brief 只读取 material/techset/decal material 的直接原生声明，不选择程序或读取外部正文。
     * @note 四个 88B shader 槽由 loader 的 read_fields 读取，保持私有对象身份。
     */
    bool material_references(const serialization::Memory &,
        std::size_t header,
        std::uint32_t kind,
        MaterialReferences &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 只在完整编码成功后发布 native/ff24.material-fields/1 快照。
    bool retain_material_snapshot(const MaterialSnapshot &, asset::ProviderPayload &, diagnostics::Failure &);
    /// @brief 只接受完整私有 CBOR；失败不发布部分解码值。
    bool read_material_snapshot(const asset::ProviderPayload &, MaterialSnapshot &, diagnostics::Failure &);
    /// @brief 从已固定的原始内存解析材质及 techset，shader 身份只在调用方明确装配 reader 时读取。
    class MaterialFields final {
    public:
        MaterialFields(catalog_detail::Dependencies &dependencies,
            ShaderPrograms *programs,
            bool color_only,
            std::stop_token cancel)
            : dependencies(dependencies), programs(programs), color_only(color_only), cancel(cancel) {}
        bool read(const serialization::Memory &,
            std::size_t material,
            MaterialSnapshot &operation_output,
            diagnostics::Failure &operation_failure);

    private:
        bool techset(const serialization::Memory &,
            std::size_t,
            MaterialTechset &operation_output,
            diagnostics::Failure &operation_failure);
        catalog_detail::Dependencies &dependencies;
        ShaderPrograms *programs;
        /// @brief 绘制准备仅需主色接口。完整离线检查仍核对全部声明。
        bool color_only;
        std::stop_token cancel;
    };
} // namespace qcodex::asset_readers::ff24::native
