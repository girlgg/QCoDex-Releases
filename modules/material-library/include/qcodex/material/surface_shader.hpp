#pragma once
#include <string_view>
namespace qcodex::material {
    /// @brief 借用通用表面属性与标准 BRDF 的静态 HLSL；不包含场景资源或内置母材质包。
    std::string_view surface_response_source();
}
