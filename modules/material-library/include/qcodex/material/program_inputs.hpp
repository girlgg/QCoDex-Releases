#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/material/instance.hpp>
#include <span>

namespace qcodex::material {
    /**
     * @brief 按来源身份、格式和版本标记的私有输入字节，仅所属提供方解释。
     */
    struct ProviderInputs {
        SourceIdentity identity;
        std::string format;
        std::uint32_t version = 0;
        /// @note CBOR 文档由声明的提供方拥有并解释。
        std::vector<std::uint8_t> bytes;
        bool operator==(const ProviderInputs &) const = default;
    };
    /**
     * @brief 共享 program 选择出的变体与可选提供方输入。
     */
    struct ProgramInputSelection {
        std::string variant;
        std::optional<ProviderInputs> inputs;
        bool operator==(const ProgramInputSelection &) const = default;
    };
    /** @brief 本机程序明确要求的顶点和实例通道，不从原生 slot 或材质名称推断。 */
    struct GeometryRequirements {
        std::uint32_t vertex_channels = 0, instance_channels = 0;
        bool deforms_vertices = false;
        /// @brief 程序要求本 mesh 的实际只读源 buffer / 已求值位置；不从私有载荷或空值推定。
        bool mesh_source_buffer = false, prepared_positions = false;
    };
    /**
     * @brief 共享 program 的选择参数与提供方输入解析合同，避免重复谓词。
     */
    class IProgramInputsResolver {
    public:
        virtual ~IProgramInputsResolver() = default;
        /** @brief 从选定的具体程序读取几何要求；失败不发布部分要求。 */
        virtual bool geometry_requirements(
            const InstanceDesc &, GeometryRequirements &, diagnostics::Failure &) const = 0;
        /** @brief 检查当前程序变体要求的显式参数和贴图绑定；不编译程序或读取图像。 */
        virtual bool validate_required_inputs(const InstanceDesc &, diagnostics::Failure &) const = 0;
        virtual bool selector_parameters(const InstanceDesc &,
            std::vector<std::string> &operation_output,
            diagnostics::Failure &operation_failure) const = 0;
        virtual bool select_provider_inputs(const InstanceDesc &,
            ProgramInputSelection &operation_output,
            diagnostics::Failure &operation_failure,
            std::string_view input_schema = {}) const = 0;
    };
} // namespace qcodex::material
