#pragma once
#include <qcodex/materials/declaration_values.hpp>
#include "material_packet.hpp"
#include <qcodex/material/instance.hpp>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 本机程序常量 ABI 的目标标量类型。 */
    enum class ParameterScalar {
        f32,
        u32,
        i32
    };
    /** @brief 参数的目标标量和展开后的标量通道数。 */
    struct MaterialParameterShape {
        ParameterScalar scalar;
        std::size_t lanes;
    };
    bool material_parameter_shape(
        const materials::Declaration &, std::string_view, MaterialParameterShape &, MaterialError &);
    bool material_parameter_defaults(
        const materials::Declaration &schema, material::Values &operation_output, MaterialError &operation_failure);
    /** @brief 从原生常量记录读取通道时采用的数值编码。 */
    enum class ParameterDecode {
        f32,
        f16,
        unorm8,
        u8,
        u32
    };
    /** @brief 原生材质头部中供本机程序读取的明确字段。 */
    enum class MaterialHeaderField {
        layer_count,
        flags
    };
    /** @brief 一个本机参数的原生读取定义；只从当前请求借用的 packet 读取。
     * @note offset 是 runtime 常量偏移，layer 是逻辑层范围，两者互斥。
     */
    struct MaterialParameter {
        enum class Source {
            literal,
            header,
            constant
        } source = Source::literal;
        MaterialParameterShape shape{};
        /// @brief literal 的完整值，或 header/constant 读取值后附加的同类型通道。
        material::Value tail;
        MaterialHeaderField header = MaterialHeaderField::layer_count;
        bool nonzero = false;
        std::uint8_t resource = 0;
        std::optional<std::uint32_t> offset, layer;
        ParameterDecode decode = ParameterDecode::f32;
        std::vector<std::size_t> lanes;
        float scale = 1, bias = 0;
        bool square = false;
        std::uint32_t shift = 0, mask = 0xffffffffu;
        /** @brief 解码当前原生记录；仅成功时替换输出，失败诊断由调用方处理。 */
        bool read(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &,
            material::Value &operation_output,
            MaterialError &operation_failure) const;
    };
    /** @brief 单个原生程序或共享输入组的不可变参数读取集合。 */
    struct MaterialParameters {
        std::map<std::string, MaterialParameter, std::less<>> inputs;
    };
    /** @brief 当前原生程序和共享输入组的已实现参数读取；返回值借用进程内不可变定义。 */
    const MaterialParameters *cod_program_parameters(std::string_view program, std::string_view group = {});
} // namespace qcodex::asset_readers::ff25::native
