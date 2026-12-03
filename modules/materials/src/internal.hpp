#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/materials/declaration_values.hpp>
#include <set>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
namespace qcodex::materials::detail {

    /// @brief 从索引的不可变展开声明核验参数元信息形成的编译定义，不拥有设备或实例状态。
    struct MaterialDefinition {
        ProgramDescription description;
        /// @brief 借用所属 BundleScope 的 ProgramInputsIndex 不可变展开声明；索引比定义存活更久。
        const Declaration *manifest = nullptr;
        std::string manifest_path;
    };
    MaterialDefinition parse_program(const ProgramDeclaration &, std::string_view origin, bool engine);
    ParameterType parameter_type(const Declaration &);
    std::vector<Parameter> parameters(const Declaration &);
    Layout layout(const std::vector<std::pair<std::string, ParameterType>> &);
    std::vector<std::pair<std::string, ParameterType>> selected_fields(const Declaration &, const Declaration &);
    std::string sibling(std::string_view origin, std::string_view name);
    std::string float_literal(float);
    const Declaration::array_t &declaration_array(const Declaration &, std::string_view key);
    void keys(const Declaration &, std::string_view allowed, std::string_view origin);
    void validate(const Declaration &, bool engine);
    void check_hlsl_source(std::string_view source,
        std::string_view origin,
        const std::vector<std::string> &reserved,
        std::string_view name_space = {});
    std::string hlsl_bindings(const Declaration &, bool ray = false);
    std::string hlsl_preparation_bindings(
        const Declaration &, const Declaration &, const Declaration &, bool input = false);
    std::string hlsl_main_preparation_bindings(const Declaration &);
    std::string hlsl_resolve_bindings(const Declaration &);
    /// @brief 标准顶点入口的实际累积写入者需要主通道逐实例、逐三角形可见性。
    bool hlsl_fragment_identity(const Declaration &);
    std::string hlsl_surface_template(std::string, const Declaration &);
    InstanceSchema instance_schema(const Declaration &);
    ExecutionSchema execution_schema(const Declaration &, const MaterialProgram &);
    bool instantiate(std::shared_ptr<const MaterialProgram>,
        const material::InstanceDesc &,
        const TextureResolver &,
        Instance &operation_output,
        InstanceFailure &operation_failure);
    bool apply_overrides(const std::vector<Parameter> &,
        const material::InstanceDesc &,
        const Values &,
        material::InstanceDesc &operation_output,
        InstanceFailure &operation_failure);
} // namespace qcodex::materials::detail
