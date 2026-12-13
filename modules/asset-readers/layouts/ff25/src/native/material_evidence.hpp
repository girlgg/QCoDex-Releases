#pragma once

#include <array>
#include <qcodex/serialization/binary.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/material.hpp>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff25::native::material_evidence {
    /**
     * @brief 材质提供方拥有的原始字节串，CBOR 保留 byte string，inspection JSON 只呈现小写 hex。
     * @note JSON 呈现是本提供方的证据协议，不改变共享二进制容器的解释。
     */
    struct ByteString : serialization::Binary {
        ByteString() = default;
        explicit ByteString(std::vector<std::uint8_t> value) : serialization::Binary{std::move(value)} {}
    };
    /// @brief 私有证据中的已呈现诊断，保持原协议的英文来源消息。
    struct Diagnostic {
        std::string code, message;
    };
    struct Dependency {
        std::uint32_t kind = 0;
        std::optional<std::string> key;
        ByteString bytes;
    };
    /** @brief 已核验材质头中的下游依赖失败；不撤销原始模型槽到材质定义的绑定。 */
    struct DependencyIssue {
        std::uint32_t kind = 0;
        std::uint64_t field = 0;
        std::optional<std::string> key;
        Diagnostic diagnostic;
    };
    /// @brief 只读 shader 描述和实际离线获取结果；不携带或推断运行时状态。
    struct Shader {
        std::string key;
        std::optional<std::string> stream_key;
        std::uint32_t bytecode_size = 0;
        std::string stage, stream_state = "not_requested";
        std::optional<std::string> dxbc_sha256;
        std::optional<std::uint32_t> dxbc_size;
        ByteString header;
        /// @brief 当前描述符离线读取的失败详情；完整技术表保留，支持报告只消费实际选定路径。
        std::optional<Diagnostic> diagnostic;
    };
    struct TechniqueArray {
        std::uint64_t offset = 0, stride = 0, count = 0;
        ByteString bytes;
    };
    /// @brief 原技术记录中渲染状态与格式表的坐标。缺省值用于旧有持久快照。
    struct TechniqueCoordinates {
        std::size_t raster = 0x68, blend_low = 0x70, blend_high = 0x78;
        std::size_t attachments = 0x9f, stage_mode = 0xa2, variant_count = 0xa0, variant_slot = 0x60;
        std::size_t variant_stride = 8;
        std::array<std::size_t, 5> variant_fields{0, 1, 2, 3, 4};
        bool operator==(const TechniqueCoordinates &) const = default;
    };
    struct Technique {
        std::uint32_t array_index = 0;
        ByteString header;
        std::vector<std::optional<Shader>> shaders;
        std::vector<TechniqueArray> arrays;
        std::optional<TechniqueCoordinates> source_layout;
    };
    /// @brief 原生 techset 的完整 mask 和保留技术记录，null 技术位置不压缩。
    struct Techset {
        std::string key;
        ByteString header;
        std::vector<std::uint64_t> masks;
        std::vector<std::optional<Technique>> techniques;
    };
    struct Slot {
        std::string source_state;
        std::uint32_t index = 0;
        std::vector<std::uint32_t> resources;
        std::optional<std::uint32_t> image;
        std::optional<Diagnostic> diagnostic;
    };
    struct TextureBinding {
        std::uint8_t resource = 0;
        std::uint32_t image_slot = 0;
        std::optional<std::uint32_t> image;
        std::optional<Diagnostic> diagnostic;
    };
    struct ConstantBinding {
        std::uint8_t resource = 0;
        std::uint32_t value_slot = 0;
        std::optional<std::uint32_t> value;
        std::optional<Diagnostic> diagnostic;
    };
    struct ConstantValue {
        std::uint32_t index = 0;
        ByteString bytes;
    };
    /// @brief 公式派生的绑定地址；lane3_override 保留未提供的运行时生产者事实。
    struct BindingOffset {
        std::string kind;
        std::uint64_t binding_index = 0;
        std::uint8_t resource = 0;
        std::uint64_t offset = 0;
        std::optional<std::string> lane3_override;
    };
    struct GpuLayout {
        std::uint64_t total_bytes = 0, layer_count = 0, prefix_constants_offset = 0, prefix_textures_offset = 0;
        std::uint64_t first_layer_offset = 0, layer_stride = 0;
        std::optional<bool> matches_header;
        std::vector<BindingOffset> binding_offsets;
    };
    struct Gpu {
        std::uint32_t allocation_or_runtime_index = 0, byte_count_or_runtime_index = 0, layer_count = 0;
        std::uint32_t flags = 0, texture_binding_count = 0, constant_binding_count = 0;
        std::uint32_t layer_texture_binding_count = 0, layer_constant_binding_count = 0, image_count = 0,
                      constant_value_count = 0;
        ByteString state;
        std::optional<Dependency> type171;
        Diagnostic diagnostic;
    };
    struct GlobalTexture {
        /// @brief 用于归属代码图像绑定的原生阶段键，或独立 resolve 的原生图像键。
        std::string owner_key;
        std::uint32_t resource = 0;
        std::optional<std::uint32_t> image;
        std::optional<std::string> source_path, source_input_sha256, source_revision;
        std::optional<bool> source_patched;
        std::optional<Diagnostic> diagnostic;
    };
    struct Identity {
        std::string provider, family, format_version;
    };
    struct Source {
        std::string path, input_sha256, adapter_revision, reader_revision;
        bool patched = false;
        Identity identity;
    };
    /** @brief 工作台视图的 retro 选择；独立于未观察到的原生 cb3[26].x。 */
    enum class PreviewRetroSelection : std::uint32_t {
        unspecified = 0,
        inactive = 1,
        unmasked = 2,
        masked = 3
    };
    /** @brief 普通模型调用方冻结的视图请求；masked 仍需要独立同帧图像服务。 */
    struct PreviewRetroView {
        std::string policy;
        PreviewRetroSelection selection = PreviewRetroSelection::unspecified;
        std::optional<bool> raise_authored_colour;
        bool operator==(const PreviewRetroView &) const = default;
    };
    /** @brief 普通模型的工作台屏幕扩散请求，参数不表示读取了游戏当前 CVar。
     * @note controls 按采样预算、发布阈值、投影半径比例、深度拒绝比例排列，均无量纲。
     * phase_policy=1 使用本视图成功录制序号及实际视口原点；0 表示未声明。
     */
    struct PreviewMfpView {
        std::string policy;
        std::array<float, 4> controls{};
        std::uint32_t phase_policy = 0;
        bool operator==(const PreviewMfpView &) const = default;
    };
    /** @brief 工作台参考发光的无量纲倍率，独立于未观察到的原生 cb3[5].w/32.x。
     * @note 只接受明确的版本策略；数值有限且非负，缺席时不得请求启用的发光域。
     */
    struct PreviewReferenceEmission {
        std::string policy;
        float frame_scale = 0, emission_scale = 0;
        bool operator==(const PreviewReferenceEmission &) const = default;
    };
    /**
     * @brief 调用方冻结的工作台光学深度参考，与原生帧投影和实例状态无关。
     * @note 先将实际工作台视深度乘 depth_units_scale，再计算
     * saturate(log_depth_abc.z * log2(log_depth_abc.x * depth + log_depth_abc.y))。
     * 编码、积分和背景读取必须使用同一组参考值；未声明时不得推断默认值。
     */
    struct PreviewOpticalReference {
        std::string policy;
        float depth_units_scale = 0;
        std::array<float, 3> log_depth_abc{};
        bool operator==(const PreviewOpticalReference &) const = default;
    };
    /** @brief 提供方准备 model 或 World 参考表面时声明的重建请求上下文，与原生文件字段分别保存。
     * @note 不是游戏帧捕获；不得据此声明观察了原游戏 phase、geometry key 或配置。
     */
    struct PreviewDrawRequest {
        /// @brief 提供方的版本化重建策略标识，与原生文件身份分开校验。
        std::string policy;
        /// @brief 已证原生调用合同的阶段参数，不表示观察到当前游戏帧阶段。
        std::uint32_t phase = 0;
        /// @brief 策略明确选择的 71 项技术银行，不随本机程序支持程度改选。
        std::uint32_t bank = 0;
        /// @brief 原生材质标志改写之前的技术请求编号。
        std::uint32_t base_request = 0;
        /// @brief 是否请求独立的扩展几何路由；普通 CPU 解码三角形合同固定为 false。
        bool alternate_geometry = false;
        /// @brief 仅实际工作台模型调用方声明；旧快照缺席时不推断无 scope。
        std::optional<PreviewRetroView> retro_view;
        /// @brief source-local-material/1 明确不请求外部实例材质通道或场景替换，不伪造原生表项。
        std::optional<std::string> material_policy;
        /// @brief 与材质来源、原生帧状态分开的明确工作台扩散策略；旧快照不推断此请求。
        std::optional<PreviewMfpView> mfp_view;
        /// @brief 仅武器参考调用显式选择已证 NULL 材质上下文；缺席不推断当前 Camo 状态。
        std::optional<std::string> camo_reference_policy;
        /// @brief 实际模型或武器调用方独立冻结；旧快照缺席时不推断原生或工作台发光倍率。
        std::optional<PreviewReferenceEmission> reference_emission;
        /// @brief 实际模型或武器调用方独立冻结的光学参考；不授予 Camo、原生帧或外部实例语义。
        std::optional<PreviewOpticalReference> optical_reference;
        bool operator==(const PreviewDrawRequest &) const = default;
    };
    /** @brief 实际模型读取调用冻结的工作台材质参考；各能力与原生来源分别核验。 */
    struct ModelReferenceMaterialRequest {
        PreviewReferenceEmission reference_emission;
        PreviewOpticalReference optical_reference;
    };
    /** @brief 普通武器参考调用的私有材质请求，不携带虚构的原生缓冲或运行期值。 */
    struct WeaponReferenceMaterialRequest {
        std::string camo_reference_policy;
        std::optional<PreviewReferenceEmission> reference_emission;
        /// @brief 第 2 版实际武器请求冻结的光学参考；第 1 版只能缺席。
        std::optional<PreviewOpticalReference> optical_reference;
    };
    /** @brief 实际 World spline 调用者冻结的局部材质及有序 binary32 帧参考域。
     * @note 完整 World 来源与普通模型/静态表面权限分离；不声明当前原生页、draw ID 或实例记录。
     */
    struct PreviewSplineReference {
        std::string policy;
        asset::AssetRef world;
    };
    /// @brief ff25.material/2 私有源快照；声明、原始字节、准备上下文和诊断独立保存。
    struct MaterialSnapshot {
        std::string logical_key;
        ByteString header;
        std::optional<std::string> techset;
        std::optional<Dependency> dependency;
        std::vector<Slot> slots;
        std::vector<TextureBinding> texture_bindings;
        std::vector<ConstantBinding> constant_bindings;
        std::vector<ConstantValue> constant_values;
        Gpu gpu;
        std::optional<Techset> techset_snapshot;
        std::optional<GpuLayout> gpu_layout;
        std::vector<GlobalTexture> global_textures;
        std::nullptr_t preview_representative = nullptr, base_color = nullptr;
        std::vector<Diagnostic> diagnostics;
        Source source;
        /// @brief 只有依赖解析真正失败时记录；空集合不代替程序及来源的后续核验。
        std::vector<DependencyIssue> dependency_issues;
        /// @brief 只有实际请求普通 model 渲染准备时写入；原始读取和 native_fields 导出保持缺席。
        std::optional<PreviewDrawRequest> preview_request;
        /// @brief 只有真实 World 派生槽设置；原始槽、native_fields 与旧载荷保持缺席。
        std::optional<PreviewSplineReference> spline_reference;
    };
    /// @brief 材质 inspection 的图像描述与当前诊断，不包含保留的原始图像载荷。
    struct ImageInspection {
        std::uint64_t index = 0;
        std::string logical_key;
        std::uint32_t width = 0, height = 0, depth = 0, layers = 0, mips = 0, dxgi_format = 0;
        std::optional<Diagnostic> diagnostic;
    };
    struct Grouping {
        std::optional<std::string> techset;
    };
    /// @brief 编码成功后才发布完整私有载荷，空值成员仍明确写出。
    bool retain(const MaterialSnapshot &, asset::ProviderPayload &, diagnostics::Failure &);
    /// @brief 只解码本提供方的当前版本，完整消费并验证所有必需键后才发布记录。
    bool read(const asset::ProviderPayload &, MaterialSnapshot &, diagnostics::Failure &);
}

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::PreviewReferenceEmission> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::PreviewReferenceEmission;
    static constexpr auto value =
        glz::object("policy", &T::policy, "frame_scale", &T::frame_scale, "emission_scale", &T::emission_scale);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::PreviewDrawRequest> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::PreviewDrawRequest;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "retro_view" && key != "material_policy" && key != "mfp_view" && key != "camo_reference_policy" &&
            key != "reference_emission" && key != "optical_reference";
    }
    static constexpr auto value = glz::object("policy",
        &T::policy,
        "phase",
        &T::phase,
        "bank",
        &T::bank,
        "base_request",
        &T::base_request,
        "alternate_geometry",
        &T::alternate_geometry,
        "retro_view",
        &T::retro_view,
        "material_policy",
        &T::material_policy,
        "mfp_view",
        &T::mfp_view,
        "camo_reference_policy",
        &T::camo_reference_policy,
        "reference_emission",
        &T::reference_emission,
        "optical_reference",
        &T::optical_reference);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::PreviewOpticalReference> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::PreviewOpticalReference;
    static constexpr auto value = glz::object(
        "policy", &T::policy, "depth_units_scale", &T::depth_units_scale, "log_depth_abc", &T::log_depth_abc);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::ModelReferenceMaterialRequest> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::ModelReferenceMaterialRequest;
    static constexpr auto value =
        glz::object("reference_emission", &T::reference_emission, "optical_reference", &T::optical_reference);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::WeaponReferenceMaterialRequest> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::WeaponReferenceMaterialRequest;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "reference_emission" && key != "optical_reference";
    }
    static constexpr auto value = glz::object("camo_reference_policy",
        &T::camo_reference_policy,
        "reference_emission",
        &T::reference_emission,
        "optical_reference",
        &T::optical_reference);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::GlobalTexture> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::GlobalTexture;
    /// @brief 保持旧载荷的字段名；可在重准备时重新取得原生拥有者键。
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "shader_key";
    }
    static constexpr auto value = glz::object("shader_key",
        &T::owner_key,
        "resource",
        &T::resource,
        "image",
        &T::image,
        "source_path",
        &T::source_path,
        "source_input_sha256",
        &T::source_input_sha256,
        "source_revision",
        &T::source_revision,
        "source_patched",
        &T::source_patched,
        "diagnostic",
        &T::diagnostic);
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::MaterialSnapshot> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::MaterialSnapshot;
    /// @brief 旧快照未请求该渲染上下文；其余原始字段继续严格要求。
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "preview_request" && key != "spline_reference";
    }
    static constexpr auto value = glz::object("logical_key",
        &T::logical_key,
        "header",
        &T::header,
        "techset",
        &T::techset,
        "dependency",
        &T::dependency,
        "slots",
        &T::slots,
        "texture_bindings",
        &T::texture_bindings,
        "constant_bindings",
        &T::constant_bindings,
        "constant_values",
        &T::constant_values,
        "gpu",
        &T::gpu,
        "techset_snapshot",
        &T::techset_snapshot,
        "gpu_layout",
        &T::gpu_layout,
        "global_textures",
        &T::global_textures,
        "preview_representative",
        &T::preview_representative,
        "base_color",
        &T::base_color,
        "diagnostics",
        &T::diagnostics,
        "source",
        &T::source,
        "dependency_issues",
        &T::dependency_issues,
        "preview_request",
        &T::preview_request,
        "spline_reference",
        &T::spline_reference);
};

template<> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::material_evidence::ByteString> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        glz::serialize<glz::CBOR>::op<Options>(
            static_cast<const qcodex::serialization::Binary &>(value), context, buffer, index);
    }
};
template<> struct glz::from<glz::CBOR, qcodex::asset_readers::ff25::native::material_evidence::ByteString> {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        glz::parse<glz::CBOR>::op<Options>(static_cast<qcodex::serialization::Binary &>(value), context, it, end);
    }
};
template<> struct glz::to<glz::JSON, qcodex::asset_readers::ff25::native::material_evidence::ByteString> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        std::string hex;
        hex.reserve(value.bytes.size() * 2);
        constexpr char alphabet[] = "0123456789abcdef";
        for (const auto byte : value.bytes) {
            hex += alphabet[byte >> 4];
            hex += alphabet[byte & 15];
        }
        glz::serialize<glz::JSON>::op<Options>(glz::obj{"hex", hex}, context, buffer, index);
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::Grouping> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        return !value;
    }
};
