#pragma once
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/serialization/json.hpp>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace qcodex::asset_readers::ff24::native {
    /// @brief 原生规则产生的发光输入，系数来自已验证的原始 half 字段。
    struct MaterialEmission {
        std::uint32_t image = 0;
        std::array<double, 3> coefficients{};
        bool exposed = false;
    };
    struct MaterialDistortion {
        std::uint32_t image = 0;
        std::array<double, 4> control{}, strength{};
    };
    struct MaterialHeightWeights {
        std::uint32_t image = 0;
        std::array<std::array<std::uint32_t, 4>, 4> words{}, coefficients{};
        std::array<std::array<std::uint32_t, 4>, 3> controls{};
        double default_threshold = 0;
        bool view_weight = false;
    };
    struct MaterialLayerTransmission {
        std::optional<std::uint32_t> absorption, thickness;
        std::array<double, 4> coefficients{};
        double thickness_factor = 0;
    };
    /// @brief 一个实际声明的额外层；缺少的图像、发光与透射字段仍明确为 null。
    struct MaterialLayer {
        std::optional<std::uint32_t> color, normal, opacity;
        std::optional<MaterialEmission> emission;
        std::optional<MaterialLayerTransmission> transmission;
        std::array<std::uint32_t, 4> words{};
        std::array<double, 4> coefficients{}, normal_coefficients{};
        std::array<double, 3> tint{};
        std::array<std::uint32_t, 4> uv_control{};
    };
    struct MaterialLayers {
        std::optional<std::uint32_t> mask;
        std::vector<std::optional<MaterialLayer>> fields;
    };
    struct MaterialThickness {
        std::uint32_t image = 0;
        double factor = 0;
    };
    struct MaterialTransmissionLayer {
        std::uint32_t color = 0, normal = 0;
        std::array<double, 3> tint{};
        double normal_strength = 0, smoothness_scale = 0, smoothness_bias = 0;
        double reflectance_scale = 0, reflectance_bias = 0;
        std::uint32_t absorption = 0;
        std::array<double, 3> absorption_tint{};
        double absorption_factor = 0;
        MaterialThickness thickness;
    };
    struct MaterialTransmission {
        std::uint32_t image = 0;
        std::array<double, 3> tint{};
        double factor = 0;
        std::optional<MaterialThickness> thickness;
        std::optional<std::uint32_t> coverage;
        std::optional<MaterialTransmissionLayer> layer;
    };
    struct MaterialTransparentProfile {
        std::string pixel, vertex;
        std::size_t constants = 0, textures = 0;
        bool face_oriented = false, premultiplied = false;
    };
    /// @brief 眼睛程序的独立原始配置；不补入表面程序字段。
    struct MaterialEyeConfiguration {
        std::uint32_t color = 0, normal = 0;
        std::array<double, 2> iris{};
        std::array<double, 4> controls{};
        std::array<double, 2> tint_scale{}, reflectance{};
        double normal_strength = 0;
        bool compact = false;
    };
    /// @brief 表面程序的完整原始配置；所有已知可空字段均须实际存在于协议中。
    struct MaterialSurfaceConfiguration {
        std::optional<std::uint32_t> color, normal, opacity;
        bool vertex_alpha = false;
        std::array<double, 3> tint{};
        std::optional<std::uint32_t> tint_mask;
        std::optional<MaterialLayers> layers;
        std::array<std::uint32_t, 4> uv_words{};
        std::optional<MaterialDistortion> distortion;
        std::optional<MaterialHeightWeights> height_weights;
        bool height_prepass = false;
        std::optional<std::string> techset_projection;
        double normal_strength = 0, smoothness_scale = 0, smoothness_bias = 0;
        double reflectance_scale = 0, reflectance_bias = 0;
        bool two_sided = false;
        std::string pixel_shader;
        std::optional<std::array<std::string, 2>> triangle_prepass;
        bool native_displacement = false;
        std::optional<std::array<std::string, 2>> masked_prepass;
        std::size_t texture_start = 0;
        std::optional<MaterialTransmission> transmission;
        bool premultiplied = false;
        std::optional<MaterialTransparentProfile> transparent_profile;
        std::optional<MaterialEmission> emission;
    };
    /** @brief 零常量眼距调制程序的独立来源配置；不制造不存在的 surface0、法线或 PBR 系数。 */
    struct MaterialScopeConfiguration {
        /// @brief 原始 R85/R86 图像槽；后者使用独立 VS 眼距 varying，不是主 UV 或法线图。
        std::uint32_t scope_primary_image = 0, scope_relief_image = 0;
        /// @brief 各自完整离线程序身份；实例帧、传感器和采样状态仍须独立准备。
        std::string scope_pixel_shader, scope_vertex_shader;
        bool operator==(const MaterialScopeConfiguration &) const = default;
    };
    using MaterialConfiguration =
        std::variant<MaterialEyeConfiguration, MaterialSurfaceConfiguration, MaterialScopeConfiguration>;
    /**
     * @brief 规则准入结果；配置存在时仍未执行图像、实例、顶点或 shader 准备。
     * @note form 只决定既有协议的键集合，不作为序列化成员。
     */
    struct MaterialAdmission {
        enum class Form {
            not_requested,
            export_fields,
            issue,
            candidate,
            unsupported_mapping
        };
        Form form = Form::not_requested;
        std::string state = "not_requested", detail, rule_id, gate, algorithm, program, mapping_id;
        std::string configuration_state = "parsed", program_inputs_status = "not_prepared";
        std::optional<MaterialConfiguration> configuration;
    };
    /// @brief 把已按 float 算出的证据提升为原 JSON 数值精度，不改变源计算舍入。
    template<std::size_t N> std::array<double, N> material_evidence_floats(const std::array<float, N> &source) {
        std::array<double, N> values{};
        for (std::size_t n = 0; n < N; ++n) {
            values[n] = source[n];
        }
        return values;
    }
    namespace material_admission_wire {
        struct ProgramInputs {
            std::string status = "not_prepared";
        };
        /// @brief 写出投影使用可反射的值成员；引用成员不能由当前 Glaze 聚合成员计数可靠枚举。
        /// @note string_view 只借用本次同步 WriteAdmission 的字符串，字段集合与既有协议一致。
        struct Candidate {
            MaterialConfiguration configuration;
            std::string_view configuration_state;
            std::string_view mapping_id, algorithm, program;
            ProgramInputs program_inputs;
            std::string_view rule_id, state;
        };
        struct NotRequested {
            std::optional<MaterialConfiguration> configuration;
            std::string_view detail, state;
        };
        struct ExportFields {
            std::string_view detail, state;
        };
        struct Issue {
            std::optional<MaterialConfiguration> configuration;
            std::string_view detail, gate, rule_id, state;
        };
        struct UnsupportedMapping {
            std::optional<MaterialConfiguration> configuration;
            std::string_view detail, gate, state;
        };
        /// @brief 读取时区分 configuration 键未出现与其值显式为 null。
        struct ConfigurationField {
            bool present = false;
            std::optional<MaterialConfiguration> value;
        };
        struct ReadAdmission {
            std::string state;
            ConfigurationField configuration;
            std::optional<std::string> detail, rule_id, gate, algorithm, program, mapping_id, configuration_state;
            std::optional<ProgramInputs> program_inputs;
        };
        struct RequiredFields {
            static constexpr bool requires_key(std::string_view, bool) {
                return true;
            }
        };
        template<std::uint32_t Format> struct ReadConfigurationField;
        template<std::uint32_t Format> struct WriteAdmission;
        template<std::uint32_t Format> struct ReadAdmissionCodec;
    }
}

template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialEyeConfiguration>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialSurfaceConfiguration>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialScopeConfiguration>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialLayer>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialLayerTransmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialLayers>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<>
struct glz::meta<qcodex::asset_readers::ff24::native::MaterialTransmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::RequiredFields {};
template<> struct glz::meta<qcodex::asset_readers::ff24::native::material_admission_wire::ReadAdmission> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "state";
    }
};

template<std::uint32_t Format>
struct qcodex::asset_readers::ff24::native::material_admission_wire::ReadConfigurationField {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        value.present = true;
        glz::parse<Format>::op<Options>(value.value, context, it, end);
    }
};

template<std::uint32_t Format> struct qcodex::asset_readers::ff24::native::material_admission_wire::WriteAdmission {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        using namespace qcodex::asset_readers::ff24::native;
        using namespace material_admission_wire;
        using Form = MaterialAdmission::Form;
        switch (value.form) {
        case Form::candidate:
            if (!value.configuration) {
                context.error = glz::error_code::syntax_error;
                return;
            }
            glz::serialize<Format>::op<Options>(Candidate{*value.configuration,
                                                    value.configuration_state,
                                                    value.mapping_id,
                                                    value.algorithm,
                                                    value.program,
                                                    {value.program_inputs_status},
                                                    value.rule_id,
                                                    value.state},
                context,
                buffer,
                index);
            return;
        case Form::not_requested:
            glz::serialize<Format>::op<Options>(
                NotRequested{value.configuration, value.detail, value.state}, context, buffer, index);
            return;
        case Form::export_fields:
            glz::serialize<Format>::op<Options>(ExportFields{value.detail, value.state}, context, buffer, index);
            return;
        case Form::issue:
            glz::serialize<Format>::op<Options>(
                Issue{value.configuration, value.detail, value.gate, value.rule_id, value.state},
                context,
                buffer,
                index);
            return;
        case Form::unsupported_mapping:
            glz::serialize<Format>::op<Options>(
                UnsupportedMapping{value.configuration, value.detail, value.gate, value.state}, context, buffer, index);
            return;
        }
    }
};

template<std::uint32_t Format> struct qcodex::asset_readers::ff24::native::material_admission_wire::ReadAdmissionCodec {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        using namespace qcodex::asset_readers::ff24::native;
        material_admission_wire::ReadAdmission wire;
        glz::parse<Format>::op<Options>(wire, context, it, end);
        if (bool(context.error)) {
            return;
        }
        MaterialAdmission candidate;
        candidate.state = wire.state;
        if (wire.state == "candidate") {
            if (!wire.configuration.value || !wire.rule_id || !wire.algorithm || !wire.program || !wire.mapping_id ||
                !wire.configuration_state || !wire.program_inputs) {
                context.error = glz::error_code::syntax_error;
                return;
            }
            candidate.form = MaterialAdmission::Form::candidate;
            candidate.configuration = std::move(wire.configuration.value);
            candidate.rule_id = std::move(*wire.rule_id);
            candidate.algorithm = std::move(*wire.algorithm);
            candidate.program = std::move(*wire.program);
            candidate.mapping_id = std::move(*wire.mapping_id);
            candidate.configuration_state = std::move(*wire.configuration_state);
            candidate.program_inputs_status = std::move(wire.program_inputs->status);
        } else {
            if (!wire.detail || wire.configuration.value ||
                (wire.state != "not_requested" && (!wire.configuration.present || !wire.gate)) ||
                (wire.state != "not_requested" && wire.state != "unsupported_mapping" && !wire.rule_id)) {
                context.error = glz::error_code::syntax_error;
                return;
            }
            candidate.detail = std::move(*wire.detail);
            if (wire.state == "not_requested") {
                candidate.form = wire.configuration.present ? MaterialAdmission::Form::not_requested
                                                            : MaterialAdmission::Form::export_fields;
            } else if (wire.state == "unsupported_mapping") {
                candidate.form = MaterialAdmission::Form::unsupported_mapping;
                candidate.gate = std::move(*wire.gate);
            } else {
                candidate.form = MaterialAdmission::Form::issue;
                candidate.gate = std::move(*wire.gate);
                candidate.rule_id = std::move(*wire.rule_id);
            }
        }
        value = std::move(candidate);
    }
};

template<>
struct glz::from<glz::JSON, qcodex::asset_readers::ff24::native::material_admission_wire::ConfigurationField>
    : qcodex::asset_readers::ff24::native::material_admission_wire::ReadConfigurationField<glz::JSON> {};

template<>
struct glz::to<glz::JSON, qcodex::asset_readers::ff24::native::MaterialAdmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::WriteAdmission<glz::JSON> {};

template<>
struct glz::from<glz::JSON, qcodex::asset_readers::ff24::native::MaterialAdmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::ReadAdmissionCodec<glz::JSON> {};

template<>
struct glz::from<glz::CBOR, qcodex::asset_readers::ff24::native::material_admission_wire::ConfigurationField>
    : qcodex::asset_readers::ff24::native::material_admission_wire::ReadConfigurationField<glz::CBOR> {};

template<>
struct glz::to<glz::CBOR, qcodex::asset_readers::ff24::native::MaterialAdmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::WriteAdmission<glz::CBOR> {};

template<>
struct glz::from<glz::CBOR, qcodex::asset_readers::ff24::native::MaterialAdmission>
    : qcodex::asset_readers::ff24::native::material_admission_wire::ReadAdmissionCodec<glz::CBOR> {};
