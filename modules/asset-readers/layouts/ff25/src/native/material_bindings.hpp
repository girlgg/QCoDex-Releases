#pragma once
#include "material_parameters.hpp"
#include "material_demand.hpp"
#include <span>

namespace qcodex::asset_readers::ff25::native {
    struct NativeMaterialBindings {
        std::map<std::string, material::TextureRef, std::less<>> textures;
        material::Values params;
    };
    /** @brief 原生程序实际使用的图像读取步骤；只修改当前请求的临时绑定。 */
    using CodTextureBinder = bool (*)(const material_evidence::MaterialSnapshot &,
        const MaterialPacket &,
        const MaterialDemand &,
        bool,
        NativeMaterialBindings &,
        MaterialError &);
    /** @brief 参数已经初始化后的原生 bank 别名与打包步骤。 */
    using CodBankBinder = bool (*)(
        const material_evidence::MaterialSnapshot &, const MaterialPacket &, NativeMaterialBindings &, MaterialError &);
    /** @brief 精确原生程序的图像读取实现与本机输入名称；定义由提供方静态拥有。 */
    struct CodProgramImages {
        std::string_view id;
        CodTextureBinder textures;
        CodBankBinder banks;
        std::vector<std::string_view> slots;
        std::vector<std::string_view> bank_parameters;
        bool has_inputs = false;
    };
    /** @brief 查询提供方已实现的程序或共享输入组，未知身份返回 nullptr。 */
    const CodProgramImages *cod_program_images(std::string_view program);
    /// @brief 已解析绑定的 inspection 值；仅呈现显式 sampler 覆盖。
    struct BindingSamplerReport {
        std::optional<std::string> address_u, address_v, address_w, filter;
    };
    struct BindingTextureReport {
        std::uint32_t image = 0;
        std::optional<std::string> view;
        BindingSamplerReport sampler;
    };
    struct MaterialBindingsReport {
        std::string state = "resolved";
        std::map<std::string, BindingTextureReport, std::less<>> textures;
        material::Values params;
    };
    MaterialBindingsReport material_bindings_report(const NativeMaterialBindings &);
    bool bind_material_bank_image(std::span<const std::string> slots,
        std::vector<std::uint32_t> &aliases,
        std::uint32_t image,
        material::TextureView,
        const material::SamplerOverride &,
        NativeMaterialBindings &,
        std::uint32_t &operation_output,
        MaterialError &operation_failure);
    /** @brief 按纹理、参数、bank 顺序准备请求局部绑定；仅成功时发布输出。 */
    bool bind_material_inputs(const CodProgramImages &images,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialParameters &,
        const MaterialDemand &,
        bool coverage,
        NativeMaterialBindings &operation_output,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native

template<> struct glz::meta<qcodex::asset_readers::ff25::native::BindingSamplerReport> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        return !value;
    }
};
