#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/material/instance.hpp>
#include "fastfile/transport.hpp"
#include "material_evidence.hpp"
#include <optional>
#include <qcodex/diagnostics/failure.hpp>
#include <variant>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 记录来源请求中没有运行时外观的状态。
    bool weapon_reference_material_request(asset::ProviderPayload &, diagnostics::Failure &);
    bool read_weapon_reference_material_request(
        const asset::ProviderPayload &, material_evidence::WeaponReferenceMaterialRequest &, diagnostics::Failure &);
    enum class MaterialFailure {
        required_operand_missing,
        unresolved_source,
        invalid_operand,
        unsupported_output_scope,
        interface_mismatch
    };
    enum class MaterialStorage {
        absent,
        unreadable,
        ambiguous
    };
    /// @brief 材质输入证据的稳定呈现字段；不作为同步调用状态包装。
    struct MaterialInputFailure {
        std::string kind, operation;
        std::optional<std::string> storage;
        std::string detail;
    };
    // Provider-owned input failures retain storage state for material admission.
    struct MaterialInputError final {
        localization::Text detail;
        MaterialFailure kind;
        std::string operation;
        std::optional<MaterialStorage> storage;
        MaterialInputError(MaterialFailure kind,
            std::string operation,
            localization::Text detail,
            std::optional<MaterialStorage> storage = std::nullopt);
        MaterialInputFailure report() const;
    };

    using MaterialError = std::variant<diagnostics::Failure, MaterialInputError>;
    diagnostics::Failure material_failure(const MaterialError &);

    /// @brief 原生 pass 的已解码 RT0、深度与栅格状态及未能映射的领域原因。
    struct NativePassState {
        struct RenderTarget {
            std::array<std::uint32_t, 3> color{}, alpha{};
            std::uint64_t write_mask = 0;
            bool independent = false;
        };
        std::optional<std::string> blend;
        std::optional<bool> two_sided;
        bool depth_write = false, depth_test = false;
        bool sun_bias = false;
        /// @brief 从 technique+68 解码的深度 / 模板动作；不包含动态模板参考值或来源附件。
        material::DepthStencilState depth_stencil;
        RenderTarget rt0;
        std::vector<MaterialInputFailure> failures;
    };
    /// @brief 原生八字节参数行；字段仍保存源数值，不猜测未知 kind / metadata。
    struct NativePassArgument {
        std::uint8_t kind = 0, stage_mask = 0;
        std::uint16_t destination = 0, source = 0;
        std::array<std::uint8_t, 2> metadata{};
    };
    using NativePassArguments = std::vector<NativePassArgument>;
    struct UnavailableOperand {
        std::string state = "unavailable";
        MaterialInputFailure failure;
    };
    struct InspectedPassState {
        std::string state = "present";
        NativePassState value;
    };
    struct InspectedPassArguments {
        std::string state = "present";
        NativePassArguments value;
    };
    /// @brief 离线颜色候选的身份与实际已检查证据；未检查的 pass 字段不写入报告。
    struct ColourCandidate {
        std::uint64_t mask_bit = 0;
        std::uint32_t compact_index = 0;
        bool technique_present = false;
        std::optional<std::string> vs, ps;
        std::optional<std::variant<InspectedPassState, UnavailableOperand>> pass_state;
        std::optional<std::variant<InspectedPassArguments, UnavailableOperand>> arguments;
    };
    struct ColourTechniques {
        std::string policy = "ff25.offline-preview.source-techset-programs.v3";
        /// @brief 快照未捕获运行时 bank / draw request，不以候选顺序冒充原生选择。
        std::string native_selection = "not_observed";
        std::optional<std::uint32_t> prepass_compact_index;
        std::optional<std::string> prepass_ps;
        std::vector<ColourCandidate> candidates;
    };
    /// @brief packet 检查的已读值；常量保留原始 uint32 字，纹理保留图像索引。
    struct PacketValue {
        std::string state = "present";
        std::variant<std::uint32_t, std::vector<std::uint32_t>> value;
    };
    using PacketOperand = std::variant<PacketValue, UnavailableOperand>;
    struct PacketUnscopedRead {
        std::string kind;
        std::uint8_t resource = 0;
        PacketOperand unscoped;
    };
    struct PacketConstantRead {
        std::string kind;
        std::uint8_t resource = 0;
        std::uint32_t offset = 0;
        std::optional<std::uint32_t> layer;
        std::uint64_t binding_index = 0;
        PacketOperand file, runtime, scoped;
    };
    struct PacketTextureRead {
        std::string kind;
        std::uint8_t resource = 0;
        std::uint32_t offset = 0;
        std::optional<std::uint32_t> layer;
        std::uint64_t binding_index = 0;
        PacketOperand file, scoped;
    };
    using PacketInspection = std::vector<std::variant<PacketUnscopedRead, PacketConstantRead, PacketTextureRead>>;
    // Binding order owns physical offsets; value_slot owns the retained file value.
    // A null layer denotes the prefix, not an unscoped first-resource lookup.
    class MaterialPacket final {
    public:
        MaterialPacket(const material_evidence::MaterialSnapshot &material, std::size_t image_count)
            : raw(material), image_count(image_count) {}
        /// @brief 从原生常量绑定位置准备当前程序所用的材质视图，借用原始材质。
        static MaterialPacket program_inputs(const material_evidence::MaterialSnapshot &, std::size_t image_count);

        /// @brief 当前模型层控制字使用两个 binary16 缩放。
        bool uses_model_half_uv_scale() const {
            return relocated_model_constants;
        }

        /// @brief 已核验的当前模型或地图层布局用两个 binary16 表示缩放。
        bool uses_half_layer_uv_scale() const {
            return uses_model_half_uv_scale() || relocated_world_layer_constants;
        }
        /// @brief 已核实 C86 起始和层内相对绑定的世界表面使用独立的逐层几何输入。
        bool uses_world_layers() const {
            return relocated_world_layer_constants;
        }
        bool file_constant(
            std::uint8_t resource, fastfile::ByteSpan &operation_output, MaterialError &operation_failure) const;
        bool file_constant(std::uint8_t resource,
            fastfile::ByteSpan &operation_output,
            MaterialError &operation_failure,
            std::uint32_t offset) const;
        bool runtime_constant(std::uint8_t resource,
            std::uint32_t offset,
            fastfile::ByteSpan &operation_output,
            MaterialError &operation_failure) const;
        bool texture(std::uint8_t resource,
            std::uint32_t &operation_output,
            MaterialError &operation_failure,
            std::optional<std::uint32_t> offset = {}) const;
        bool scoped_constant(std::uint8_t resource,
            std::optional<std::uint32_t> layer,
            fastfile::ByteSpan &operation_output,
            MaterialError &operation_failure) const;
        bool scoped_texture(std::uint8_t resource,
            std::optional<std::uint32_t> layer,
            std::uint32_t &operation_output,
            MaterialError &operation_failure) const;
        bool inspect(PacketInspection &operation_output, MaterialError &operation_failure) const;

    private:
        std::uint8_t native_constant(std::uint8_t resource) const;
        bool offsets(const char *subject,
            const std::vector<material_evidence::BindingOffset> *&operation_output,
            MaterialError &operation_failure) const;
        bool binding(const char *kind,
            std::uint8_t resource,
            std::optional<std::uint32_t> offset,
            std::size_t &operation_output,
            MaterialError &operation_failure) const;
        bool constant_value(std::size_t binding,
            const char *operation,
            fastfile::ByteSpan &operation_output,
            MaterialError &operation_failure) const;
        bool scoped_offset(const char *kind,
            std::uint8_t resource,
            std::optional<std::uint32_t> layer,
            std::uint32_t &operation_output,
            MaterialError &operation_failure) const;
        const material_evidence::MaterialSnapshot &raw;
        std::size_t image_count;
        bool relocated_model_constants = false;
        bool relocated_coverage_constants = false;
        bool relocated_world_layer_constants = false;
        bool relocated_eye_constants = false;
    };

    /// @brief 完整枚举来源 techset 供只读 inspection，不提供绘制选择。
    bool inspect_material_techniques(const material_evidence::MaterialSnapshot &, ColourTechniques &, MaterialError &);
    bool require_material_pass(const material_evidence::MaterialSnapshot &,
        std::uint32_t,
        const material_evidence::Technique *&,
        MaterialError &);
    /// @brief 主色 PS 可访问的分层缓冲区。声明存在不代表当前绘制有有效覆盖记录。
    struct LayerBuffers {
        bool entity = false;
        bool external = false;
    };
    /// @brief 仅解释已验证的参数表，缺表、绑定冲突或未知编码返回空。
    std::optional<LayerBuffers> layer_buffers(const material_evidence::Technique &);
    bool material_pass_state(const material_evidence::Technique &, NativePassState &, MaterialError &);
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::ColourCandidate> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "pass_state" || key == "arguments") && !value;
        }
        return false;
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::MaterialInputFailure> {
    using T = qcodex::asset_readers::ff25::native::MaterialInputFailure;
    static constexpr auto value =
        glz::object("detail", &T::detail, "kind", &T::kind, "operation", &T::operation, "storage", &T::storage);
};
