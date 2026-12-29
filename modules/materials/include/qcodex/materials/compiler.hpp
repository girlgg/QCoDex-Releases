#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/material/bundle.hpp>
#include <qcodex/materials/programs.hpp>
#include <qcodex/material/instance.hpp>
#include <qcodex/materials/execution.hpp>
#include <qcodex/shader/cache.hpp>
#include <cstddef>
#include <map>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <variant>
#include <type_traits>
#include <vector>

namespace qcodex::materials {
    using Value = material::Value;
    using Values = material::Values;
    /**
     * @brief 材质参数的标量、向量宽度和数组数量，可生成对应 HLSL 类型。
     */
    struct ParameterType {
        shader::Scalar scalar = shader::Scalar::f32;
        std::uint32_t lanes = 1, array_count = 0;
        std::string hlsl() const;
        std::uint32_t components() const {
            return lanes * (array_count ? array_count : 1);
        }
        bool operator==(const ParameterType &) const = default;
    };
    /**
     * @brief 参数采用数值、颜色或开关的界面呈现种类。
     */
    enum class ParameterUi {
        number,
        color,
        toggle
    };
    /**
     * @brief program 参数声明、默认值、编辑范围及必需性。
     */
    struct Parameter {
        std::string name;
        ParameterType type;
        Value default_value;
        bool required = false, editable = false;
        std::optional<double> minimum, maximum;
        localization::Text label;
        ParameterUi ui = ParameterUi::number;
    };
    /**
     * @brief program 声明的纹理合同、默认值及读取用途，不推断原生语义。
     */
    struct TextureSlot {
        std::string name;
        bool required = false, load_only = false, base_color = false;
        material::TextureView view = material::TextureView::native;
        material::TextureDimension dimension = material::TextureDimension::d2;
        std::array<std::uint8_t, 4> fallback{};
        /// @brief 由程序声明的默认寻址、缩小、放大及 mip 滤波。
        material::SamplerState sampler{material::Address::repeat,
            material::Address::repeat,
            material::Address::repeat,
            material::Filter::linear,
            material::Filter::linear,
            material::Filter::linear};
        std::size_t sampler_owner = 0;
        /// @brief 明确采用 COD NOG 解码的 u32 系数参数名；缺省时不推断图像用途。
        std::optional<std::string> nog_coefficients;
        /// @brief 系数在该无符号参数中的零基分量，标量只能引用第零项。
        std::uint32_t nog_component = 0;
        /** @brief 应用实例现有的寻址和统一滤波覆盖，生成实际 sampler 合同。 */
        [[nodiscard]] material::SamplerState resolve_sampler(const material::SamplerOverride &overrides) const {
            return {overrides.address_u.value_or(sampler.address_u),
                overrides.address_v.value_or(sampler.address_v),
                overrides.address_w.value_or(sampler.address_w),
                overrides.filter.value_or(sampler.min_filter),
                overrides.filter.value_or(sampler.mag_filter),
                overrides.filter.value_or(sampler.mip_filter),
                sampler.max_anisotropy};
        }
    };
    /**
     * @brief 材质覆盖来自 opacity 或声明 mask 的明确规则。
     */
    enum class Coverage {
        opacity,
        material_mask,
        material_mask_when_masked
    };
    /**
     * @brief 材质累积组的已声明执行方式。
     */
    enum class AccumulationMode {
        additive,
        opaque_processing,
        additive_surface
    };
    /**
     * @brief 展开后材质实例的纹理、混合、深度和覆盖约束。
     */
    struct InstanceSchema {
        std::vector<TextureSlot> textures;
        material::BlendMode blend = material::BlendMode::opaque;
        Coverage coverage = Coverage::opacity;
        bool two_sided = false;
        std::optional<float> alpha_cutoff;
        std::optional<material::DepthStencilState> depth_stencil;
        std::uint32_t stencil_reference = 0;
        std::optional<AccumulationMode> accumulation_mode;
        std::optional<std::string> enabled_param;
    };
    /**
     * @brief uniform 字段名、类型与字节偏移。
     */
    struct Field {
        std::string name;
        ParameterType type;
        std::uint32_t offset = 0;
        bool operator==(const Field &) const = default;
    };
    /**
     * @brief uniform 字段布局与字节尺寸，pack 按声明类型核验值。
     */
    struct Layout {
        std::vector<Field> fields;
        std::uint32_t span = 0, size = 0;
        bool pack(
            const Values &, std::vector<std::byte> &operation_output, diagnostics::Failure &operation_failure) const;
        bool operator==(const Layout &) const = default;
    };
    /**
     * @brief 生成 HLSL 的原始来源和行号区间，行号从 1 起。
     */
    struct SourceSegment {
        std::string origin;
        std::uint32_t first_line = 1, line_count = 0;
    };
    /**
     * @brief 生成 shader 文本及其可追溯来源段。
     */
    struct Source {
        std::string text;
        std::vector<SourceSegment> segments;
        std::pair<std::string, std::uint32_t> resolve(std::uint32_t line) const;
    };
    /**
     * @brief 具名 shader 入口及实际阶段。
     */
    struct Entry {
        std::string name;
        shader::Stage stage;
    };
    /**
     * @brief 一个 shader 阶段组的源码与入口集合。
     */
    struct Phase {
        std::string name;
        Source source;
        std::vector<Entry> entries;
    };
    /**
     * @brief 选定算法 / program / variant 的描述与参数声明。
     */
    struct ProgramDescription {
        ProgramKey key;
        localization::Text name;
        std::string source;
        std::vector<Parameter> parameters;
    };
    /**
     * @brief 展开且可共享的材质程序、schema 与编译依赖。
     * @note 不可变规范化组成，实例值和 GPU 绑定不修改此 program。
     */
    struct MaterialProgram {
        std::string identity;
        bool surface_response = false, conditional_surface_response = false, ray_surface = false;
        /// @brief 仅表示候选命中可按真实材质求覆盖；不表示已实现射线表面 / 透射。
        bool ray_coverage = false;
        /// @brief 相机首命中具有准确 C 系数分解；不表示离屏 BSSRDF 或原生路径追踪。
        bool ray_components = false;
        /// @brief 已实现命中透射与阴影透过率；由本程序 ray 适配求值，不推断透明语义。
        bool ray_transmission = false;
        /// @brief 未接通命中合同的具体范围；不参与原生四类算法支持评估。
        std::string ray_support_reason;
        ProgramDescription description;
        std::shared_ptr<shader::CompilerCache> compilation;
        InstanceSchema instance_schema;
        ExecutionSchema execution;
        std::vector<Phase> phases;
        std::map<std::string, Layout, std::less<>> layouts;
        /// @note 贡献者借用处理所有者的 uniform，不自行提供对应值。
        std::optional<Layout> contribution_uniform;
        Values defaults;
        const Phase &phase(std::string_view name) const;
        /// @note 编译时核对反射参数字段与声明 ABI。
        bool compile(std::vector<shader::SharedArtifact> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool validate_reflection(const shader::Artifact &, diagnostics::Failure &operation_failure) const;
    };
    /**
     * @brief 区分配置非法与必需输入缺失的领域错误。
     */
    enum class InstanceErrorKind {
        config_invalid,
        required_input_missing
    };
    /**
     * @brief 保留材质 / 算法上下文、输入名和实际种类的材质实例诊断。
     */
    class InstanceError final {
    public:
        InstanceError(InstanceErrorKind kind, std::string subject, localization::Text detail, std::string input = {});
        InstanceErrorKind kind() const {
            return instance_kind;
        }
        std::string_view code() const;
        localization::Text message() const;
        const std::string &subject() const {
            return subject_label;
        }
        const localization::Text &detail() const {
            return detail_text;
        }
        const std::string &input() const {
            return input_path;
        }

    private:
        InstanceErrorKind instance_kind;
        std::string subject_label, input_path;
        localization::Text detail_text;
    };
    using InstanceFailure = std::variant<diagnostics::Failure, InstanceError>;
    diagnostics::Failure instance_failure(const InstanceFailure &);

    struct Instance;
    struct ResolvedInstance;
    using TextureResolver = std::function<std::optional<material::SceneTextureId>(std::uint32_t)>;
    /**
     * @brief 拥有独立程序规范、变体选择及实例重准备的实现，显式共享 CPU 编译缓存。
     */
    class Compiler {
    public:
        explicit Compiler(material::Bundle bundle, std::shared_ptr<shader::CompilerCache> compilation = {});
        explicit Compiler(
            std::vector<material::Bundle> bundles, std::shared_ptr<shader::CompilerCache> compilation = {});
        ~Compiler();
        Compiler(Compiler &&) noexcept;
        Compiler &operator=(Compiler &&) noexcept;
        Compiler(const Compiler &) = delete;
        std::vector<ProgramDescription> descriptions() const;
        /// @note 取得此 program 及其变体的完整只读 JSON 规范。
        bool declaration_source(
            const ProgramKey &, Source &operation_output, diagnostics::Failure &operation_failure) const;
        /// @brief 读取所选程序变体声明的独立 HLSL 正文及文件位置。
        bool program_source(
            const ProgramKey &, Source &operation_output, diagnostics::Failure &operation_failure) const;
        bool select(std::string_view algorithm,
            std::string_view program,
            const Values &,
            ProgramKey &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool compose(const ProgramKey &,
            std::shared_ptr<const MaterialProgram> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool instantiate(const material::InstanceDesc &,
            const TextureResolver &,
            Instance &operation_output,
            InstanceFailure &operation_failure,
            std::stop_token cancel = {}) const;
        bool render_instance(const material::InstanceDesc &,
            const TextureResolver &,
            ResolvedInstance &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool apply_overrides(const material::InstanceDesc &,
            const Values &,
            material::InstanceDesc &operation_output,
            InstanceFailure &operation_failure) const;

    private:
        bool compose_uncached(
            const ProgramKey &, MaterialProgram &operation_output, diagnostics::Failure &operation_failure) const;
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::materials
