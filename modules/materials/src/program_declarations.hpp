#pragma once
#include <qcodex/materials/programs.hpp>

namespace qcodex::materials::declarations {
    /** @brief 具体本机程序的原生输入注册，不含家族继承或缺省程序投影。 */
    struct InputMapping {
        std::string algorithm, program, variant, schema, source;
    };
    /** @brief 所属提供方发布的完整具体程序输入注册表。 */
    struct InputRegistry {
        std::vector<InputMapping> inputs;
    };
    bool read_input_registry(
        std::string_view text, std::string_view origin, InputRegistry &output, diagnostics::Failure &failure);
}
