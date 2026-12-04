#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/material/bundle.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <glaze/json/generic_fwd.hpp>
#include <memory>

namespace qcodex::materials {
    /// @brief 本机程序规范的原生 Glaze 值树；动态参数名和私有输入由各自所有者解释。
    /// @note 这不是运行时材质状态或通用结果对象；不经 JSON 文本往返转换。
    using Declaration = glz::generic_sorted_u64;
    /** @brief 在材质声明字段边界读取 UTF-8 或 {text_id,args}；成功才发布拥有的普通消息值。 */
    bool declaration_text(const Declaration &, localization::Text &, diagnostics::Failure &);
    /// @brief 核验提供方声明并形成拥有的私有 CBOR 载荷；实际字段解释由提供方完成。
    bool read_provider_input_declaration(
        const Declaration &, std::string_view provider, material::ProviderInputs &, diagnostics::Failure &);
    /** @brief 具体本机算法、显式程序与已选变体的不可变身份，不存在隐式默认程序。 */
    struct ProgramKey {
        std::string algorithm, program, variant;
        auto operator<=>(const ProgramKey &) const = default;
    };
    /** @brief 一份独立本机程序及完整规范，不拥有母材质或默认程序关系。 */
    struct ProgramDeclaration {
        std::string program;
        Declaration manifest;
    };
    /** @brief 读取一份完整本机程序规范，并可装入其明确注册的提供方输入。 */
    bool load_program_specification(const std::map<std::string, std::string_view, std::less<>> &files,
        std::string_view origin,
        ProgramDeclaration &output,
        diagnostics::Failure &failure,
        std::string_view input_schema = {});
    /**
     * @brief 合并指定变体后的有效 program 声明，供编译与输入选择共用。
     */
    bool effective_program_manifest(Declaration canonical,
        std::string_view variant,
        Declaration &operation_output,
        diagnostics::Failure &operation_failure);
    /**
     * @brief 从声明读取预览几何输入，不猜测未声明的原生贴图或顶点语义。
     */
    bool preview_geometry_inputs(const Declaration &manifest,
        std::vector<material::PreviewBasisInput> &operation_output,
        diagnostics::Failure &operation_failure);
    /**
     * @brief 基于同一 Bundle 解析选择谓词与 provider inputs，避免提供方重复变体规则。
     */
    class ProgramInputsIndex final : public material::IProgramInputsResolver {
    public:
        explicit ProgramInputsIndex(const material::Bundle &);
        ~ProgramInputsIndex();
        bool geometry_requirements(
            const material::InstanceDesc &, material::GeometryRequirements &, diagnostics::Failure &) const override;
        ProgramInputsIndex(ProgramInputsIndex &&) noexcept;
        ProgramInputsIndex &operator=(ProgramInputsIndex &&) noexcept;
        bool validate_required_inputs(const material::InstanceDesc &, diagnostics::Failure &) const override;
        bool selector_parameters(const material::InstanceDesc &,
            std::vector<std::string> &operation_output,
            diagnostics::Failure &operation_failure) const override;
        bool select_provider_inputs(const material::InstanceDesc &,
            material::ProgramInputSelection &operation_output,
            diagnostics::Failure &operation_failure,
            std::string_view input_schema = {}) const override;
        /// @brief 借用本索引已解析的独立程序规范；按资源路径分组，有效至索引销毁，不跨提供方或 schema 混用。
        const std::map<std::string, ProgramDeclaration, std::less<>> &declarations() const;
        bool select(std::string_view algorithm,
            std::string_view program,
            const material::Values &,
            ProgramKey &operation_output,
            diagnostics::Failure &operation_failure) const;

    private:
        bool initialize(const material::Bundle &, diagnostics::Failure &operation_failure);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::materials
