#pragma once
#include "material_packet.hpp"
#include "cod_program_inputs.hpp"
#include "material_parameters.hpp"
#include "material_bindings.hpp"
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/asset/material.hpp>
#include <map>
#include <qcodex/materials/programs.hpp>
#include <span>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 已实现原生程序的本机映射及来源证据，不含匹配或绑定表达式。 */
    struct CodProgramDefinition {
        std::string id, algorithm, program;
        bool approximate = false;
        std::vector<std::string> groups, coverage_prepass, evidence, notes;
        std::optional<float> alpha_cutoff;
        /// @brief 原始 GPU 程序已核对几何法线导数过滤；只启用光栅局部公式，不声明场景尺度已恢复。
        bool geometric_normal_filter = false;
        /// @brief 当前文件来源未发布的必需原生帧输入；与算法支持程度分开报告。
        std::vector<std::string> required_native_frame_inputs;
        /// @brief 精确原生 PS 已核对逐 RGB 通道的 C/S→F0 分离，不沿用绿色标量反射率。
        bool rgb_reflectance = false;
        /// @brief 精确 GPU 数学的局部光照配置：0 保留原路径，1 为独立双光泽，2 为单光泽，3 为双方向光泽，4 为自身薄膜/RG 能量单光泽。
        std::uint32_t local_lighting_profile = 0;
        /// @brief 当底层门控图未启用时，是否仍核对其预读取的原生来源。实际启用的图像始终必需。
        bool validate_unconsumed_base_gate = true;
        /// @brief 原生程序准入已核验独立预通道及其遮罩来源，可直接准备已声明的覆盖输入。
        bool coverage_from_native_pass_contract = false;
    };
    /** @brief 被具体程序显式引用的共享输入组及其证据。 */
    struct CodInputGroupDefinition {
        std::string id;
        bool approximate = false;
        std::vector<std::string> evidence, notes;
    };
    /** @brief 按提供方拥有的稳定顺序返回已实现程序，借用进程内不可变记录。 */
    std::span<const CodProgramDefinition> cod_program_definitions();
    /** @brief 按已选原生程序声明报告实际本机响应边界；不由编译、上传或预览成功推断完整支持。
     * @param[in] instance 已核验来源并完成程序选择的实例。
     * @param[in,out] issues 追加程序响应、场景消费者和明确预览输入的剩余边界。
     */
    void collect_cod_program_support(
        const material::InstanceDesc &instance, std::vector<material::SupportIssue> &issues);
    /** @brief 返回已实现的共享输入组，借用进程内不可变记录。 */
    std::span<const CodInputGroupDefinition> cod_input_group_definitions();
    /** @brief 已核对本机程序 ABI 的 COD 原生程序准备定义，借用静态算法与输入实现。 */
    struct CodPreparedProgram {
        std::string id, algorithm;
        std::optional<std::string> program;
        const CodProgramDefinition *definition = nullptr;
        MaterialParameters parameters;
        std::map<std::string, MaterialParameters, std::less<>> group_parameters;
        std::optional<material::ProviderInputs> provider_inputs;
        materials::Declaration program_schema;
        const CodNativeProgram *native_program = nullptr;
        const CodProgramImages *images = nullptr;
    };
    struct MaterialCandidateInputs {
        std::size_t candidate_index = 0, rule_index = 0;
        std::optional<std::uint32_t> technique;
        std::optional<material::ProviderInputs> provider_inputs;
        NativeMaterialBindings bindings;
        std::uint32_t vertex_channels = 0;
        std::uint32_t instance_channels = 0;
        material::ProgramInputSelection selection;
        material::InstanceDesc instance;
        asset::MaterialSourcePreparation source_preparation = asset::MaterialSourcePreparation::not_requested;
        std::optional<asset::DataDiagnostic> source_diagnostic;
    };
    struct CodProgramOutcome {
        const CodPreparedProgram *rule = nullptr;
        std::optional<std::size_t> input;
        std::optional<MaterialInputError> failure;
    };
    /// @brief 具体原生程序实现的输入失败证据，保留实现身份与实际存储状态。
    struct MaterialProgramFailure {
        std::string kind, operation;
        std::optional<std::string> storage;
        std::string detail, rule_id;
    };
    inline MaterialProgramFailure program_failure_report(const MaterialInputError &issue, const std::string &rule) {
        auto value = issue.report();
        return {
            std::move(value.kind), std::move(value.operation), std::move(value.storage), std::move(value.detail), rule};
    }
    struct MaterialGateMiss {
        std::string gate, detail;
        std::optional<MaterialInputFailure> input;
        std::optional<std::string> rule_id;
    };
    /** @brief 失败离线候选的原始 shader 身份与读取状态；缺失摘要不由名称或其他来源代替。 */
    struct MaterialNativeShaderIdentity {
        std::string stage, state;
        std::optional<std::string> key, sha256;
        std::optional<material_evidence::Diagnostic> diagnostic;
    };
    /** @brief 已有离线枚举域中的单个失败候选；不表示原生 draw 已选择该技术。 */
    struct MaterialNativeCandidateIdentity {
        std::uint32_t technique = 0;
        std::string native_selection = "not_observed";
        bool technique_present = false;
        std::vector<MaterialNativeShaderIdentity> shaders;
    };
    /// @brief 选择阶段的领域诊断；未发生的分支字段保持缺省，不伪造空结果。
    struct MaterialSelectionReport {
        std::string state;
        std::optional<std::vector<MaterialProgramFailure>> failures;
        std::optional<std::vector<std::string>> rules, unselected_rules;
        std::optional<std::string> rule_id;
        std::optional<std::vector<MaterialGateMiss>> near_misses;
        std::optional<std::vector<MaterialProgramFailure>> interface_misses;
        std::optional<std::size_t> input_candidate;
        /// @brief 仅失败且该 resolution 有实际 technique 时保留；null resolution 不补选首技术。
        std::optional<MaterialNativeCandidateIdentity> native_candidate_identity;
    };
    struct MaterialFamilyProgram {
        std::string rule, algorithm;
        std::optional<std::string> program;
    };
    struct MaterialFamilyCandidate {
        std::optional<std::uint32_t> technique;
        std::vector<MaterialFamilyProgram> programs;
    };
    struct MaterialFamilyReport {
        std::optional<std::string> techset;
        bool recognized = false;
        std::string method = "native_material_key";
        bool instance_parameters_checked = false;
        std::vector<MaterialFamilyCandidate> candidates;
    };
    struct MaterialGroupReport {
        std::string name;
        bool gates_passed = false;
        std::optional<MaterialGateMiss> miss;
        std::optional<MaterialBindingsReport> bindings;
    };
    struct MaterialImagesRequested {
        std::string state = "requested";
        std::size_t images = 0;
    };
    struct MaterialImagesReady {
        std::string state = "ready";
        MaterialBindingsReport bindings;
    };
    struct MaterialImagesUnavailable {
        std::string state = "unavailable";
        std::variant<material_evidence::Diagnostic, MaterialInputFailure> failure;
    };
    using MaterialImagePreparation =
        std::variant<MaterialImagesRequested, MaterialImagesReady, MaterialImagesUnavailable>;
    /// @brief 已检查规则的实例与准备记录；不作为同步业务函数的状态包装。
    struct MaterialAdmissionInput {
        std::string rule_id, algorithm;
        std::optional<std::string> program;
        std::string status, variant;
        std::vector<MaterialGroupReport> groups;
        std::variant<MaterialBindingsReport, UnavailableOperand> bindings;
        std::string record_instance;
        std::vector<std::string> evidence;
        std::optional<MaterialImagePreparation> image_preparation;
    };
    struct MaterialAdmissionCandidate {
        std::optional<std::uint32_t> technique_index;
        std::vector<MaterialAdmissionInput> input_candidates;
        std::vector<MaterialGateMiss> near_misses;
        std::vector<MaterialProgramFailure> packet_failures, program_failures;
        MaterialSelectionReport record_selection;
    };
    struct MaterialAdmissionReport {
        std::string profile;
        std::size_t rules = 0, groups = 0, program_specifications = 0;
        MaterialFamilyReport family_recognition;
        std::string stage = "record_instances_and_selection", program_inputs = "not_prepared";
        std::size_t selected = 0;
        std::vector<MaterialAdmissionCandidate> candidates;
        std::optional<std::size_t> source_selected;
        /// @brief 此次实际渲染准备采用的提供方请求及原生 mask 选择，完整来源枚举另存 family inspection。
        std::optional<ColourTechniques> draw_request;
    };
    /// @brief 某个原生技术的本机程序选择及输入候选索引；失败保留领域诊断。
    struct MaterialProgramResolution {
        std::optional<std::uint32_t> technique;
        std::optional<std::size_t> input;
        std::string code;
        MaterialSelectionReport diagnostic;
    };
    /// @brief 按本来源原生技术索引保留精确程序识别，不表示来源或绘制输入已闭合。
    struct MaterialProgramRecognition {
        std::map<std::optional<std::uint32_t>, std::vector<std::string>> rules;
        MaterialFamilyReport inspection;
    };
    /// @brief 原生技术候选、已选本机程序输入及独立来源准备选择的共同结果。
    struct MaterialProgramEvaluation {
        MaterialAdmissionReport inspection;
        std::vector<MaterialCandidateInputs> candidates;
        std::vector<MaterialProgramResolution> resolutions;
        std::size_t selected = 0;
        std::optional<std::size_t> source_selected;
    };
    /** @brief COD 原生程序选择与实例输入准备；实际来源、几何和 GPU 发布由调用方继续核验。
     * @note 原生身份、常量和图像读取由具体程序实现，不解析匹配或继承规则。
     */
    class CodMaterialSystem final {
    public:
        CodMaterialSystem() = default;
        static bool open(const std::map<std::string, std::string_view, std::less<>> &files,
            std::string schema,
            CodMaterialSystem &operation_output,
            MaterialError &operation_failure);
        bool resolve_program_sources(const material_evidence::MaterialSnapshot &raw,
            MaterialProgramRecognition &operation_output,
            MaterialError &operation_failure) const;
        bool prepare_program_candidates(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &,
            const ColourTechniques &colour,
            std::span<const std::uint32_t> image_formats,
            const material::IProgramInputsResolver &,
            MaterialProgramEvaluation &operation_output,
            MaterialError &operation_failure) const;
        bool prepare_instance(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &,
            std::optional<std::uint32_t> technique,
            std::span<const std::uint32_t> image_formats,
            const material::InstanceDesc &authored,
            const material::ProgramInputSelection &,
            const material::IProgramInputsResolver &,
            material::InstanceDesc &operation_output,
            MaterialError &operation_failure) const;

    private:
        bool initialize(const std::map<std::string, std::string_view, std::less<>> &files,
            std::string schema,
            MaterialError &operation_failure);
        std::string name;
        std::vector<CodPreparedProgram> prepared_programs;
        /// @brief 用材质根记录的原生键索引提供方已核验的具体程序分支。
        std::map<std::uint64_t, std::vector<std::size_t>> program_sources;
        std::map<std::string, CodInputGroupDefinition, std::less<>> groups;
        std::map<materials::ProgramKey, materials::Declaration> program_definitions;
    };
    const CodMaterialSystem &cod_material_system();
} // namespace qcodex::asset_readers::ff25::native

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialGateMiss> {
    using T = qcodex::asset_readers::ff25::native::MaterialGateMiss;
    static constexpr auto value =
        glz::object("detail", &T::detail, "gate", &T::gate, "input", &T::input, "rule_id", &T::rule_id);
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "input" || key == "rule_id") && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialSelectionReport> {
    using T = qcodex::asset_readers::ff25::native::MaterialSelectionReport;
    static constexpr auto value = glz::object("failures",
        &T::failures,
        "input_candidate",
        &T::input_candidate,
        "interface_misses",
        &T::interface_misses,
        "near_misses",
        &T::near_misses,
        "native_candidate_identity",
        &T::native_candidate_identity,
        "rule_id",
        &T::rule_id,
        "rules",
        &T::rules,
        "state",
        &T::state,
        "unselected_rules",
        &T::unselected_rules);
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return true && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialGroupReport> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "miss" || key == "bindings") && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialAdmissionInput> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "image_preparation") && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialAdmissionReport> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "source_selected" || key == "draw_request") && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialProgramFailure> {
    using T = qcodex::asset_readers::ff25::native::MaterialProgramFailure;
    static constexpr auto value = glz::object("detail",
        &T::detail,
        "kind",
        &T::kind,
        "operation",
        &T::operation,
        "rule_id",
        &T::rule_id,
        "storage",
        &T::storage);
};
