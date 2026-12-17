#pragma once
#include <string_view>
namespace qcodex::material {
    /// @brief 模型与地形传给光照计算的几何输入声明。
    std::string_view surface_input_source();
    /// @brief 借用通用表面属性与标准 BRDF 的静态 HLSL；不包含场景资源或内置母材质包。
    std::string_view surface_response_source();
    /** @brief 光照前法线覆层与接收面共用的主轴坐标编码。 */
    std::string_view receiver_normal_overlay_source();
}
