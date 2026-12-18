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
        std::string lighting_signature;
        /// @brief 实际阶段签名读写的方向型 SELFVIS 分量数，零表示未确认。
        std::uint8_t self_visibility_components = 0;
        ByteString header;
        /// @brief 当前描述符离线读取的失败详情；完整技术表保留，支持报告只消费实际选定路径。
        std::optional<Diagnostic> diagnostic;
    };
    struct TechniqueArray {
        std::uint64_t offset = 0, stride = 0, count = 0;
        ByteString bytes;
    };
    /// @brief 原技术记录中渲染状态与格式表的坐标。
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
        TechniqueCoordinates source_layout;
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
    struct Identity {
        std::string provider, family, format_version;
    };
    struct Source {
        std::string path, input_sha256, adapter_revision, reader_revision;
        bool patched = false;
        Identity identity;
    };
    /// @brief 文件预览使用的几何来源，决定读取哪一种常量布局。
    enum class PreviewGeometry : std::uint8_t {
        model,
        world
    };
    /// @brief 预览没有游戏内动态外观，保留报告缺项所需的上下文。
    struct PreviewDrawRequest {
        PreviewGeometry geometry = PreviewGeometry::model;
        std::optional<std::string> camo_reference_policy;
    };
    struct WeaponReferenceMaterialRequest {
        std::string camo_reference_policy;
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
        std::vector<Diagnostic> diagnostics;
        Source source;
        /// @brief 只有依赖解析真正失败时记录；空集合不代替程序及来源的后续核验。
        std::vector<DependencyIssue> dependency_issues;
        /// @brief 只有实际请求普通 model 渲染准备时写入；原始读取和 native_fields 导出保持缺席。
        std::optional<PreviewDrawRequest> preview_request;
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

template<> struct glz::meta<qcodex::asset_readers::ff25::native::material_evidence::MaterialSnapshot> {
    using T = qcodex::asset_readers::ff25::native::material_evidence::MaterialSnapshot;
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
        "diagnostics",
        &T::diagnostics,
        "source",
        &T::source,
        "dependency_issues",
        &T::dependency_issues,
        "preview_request",
        &T::preview_request);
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
