#pragma once
#include "capture_report.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/materials/image_uploads.hpp>
namespace qcodex::preview::raw_evidence {
    /// @brief 原始捕获的宿主输入证据；所有可空来源字段保留显式 null。
    struct Diagnostic {
        std::string code, message;
    };
    struct ImageSource {
        std::string logical_key, source, provided_source_sha256;
        std::array<std::uint32_t, 4> native_extent{};
        std::uint32_t internal_format = 0, dxgi_format = 0, dimension_code = 0, mip_count = 0;
        std::optional<std::uint32_t> selected_mip;
        bool native_preview_omitted = false;
        std::optional<Diagnostic> diagnostic, image_diagnostic;
    };
    struct Upload {
        std::uint32_t mip = 0, first_layer = 0, layer_count = 0;
        std::uint64_t bytes = 0;
        std::string sha256;
    };
    struct ImageDescription {
        std::uint32_t width = 0, height = 0, depth = 0, layers = 0, format_vk = 0, usage = 0, aspect = 0, samples = 0,
                      mip_levels = 0, type_vk = 0;
        bool cube = false, array_view = false;
    };
    struct SamplerDescription {
        std::uint32_t flags = 0, mag_filter = 0, min_filter = 0, mipmap_mode = 0;
        std::array<std::uint32_t, 3> address{};
        float mip_lod_bias = 0;
        bool anisotropy_enabled = false;
        float max_anisotropy = 0;
        bool compare_enabled = false;
        std::uint32_t compare_op = 0;
        float min_lod = 0, max_lod = 0;
        std::uint32_t border_color = 0;
        bool unnormalized_coordinates = false, extension_chain_present = false;
    };
    /// @brief 按实际 Vulkan 资源种类携带描述；不存在的种类字段省略。
    struct Resource {
        std::string resource;
        bool immutable = false;
        std::string kind;
        std::optional<std::uint64_t> bytes, usage, initialized_bytes;
        std::optional<std::string> initial_sha256;
        std::optional<std::variant<ImageDescription, SamplerDescription>> description;
        std::optional<std::vector<Upload>> uploads;
        std::optional<bool> updateable;
    };
    struct BoundBinding {
        std::uint32_t group = 0, binding = 0;
        std::string resource;
    };
    struct BoundTexture {
        std::uint32_t binding = 0;
        std::string resource, dimension;
        bool resident = false, placeholder_bound = false;
        std::array<std::uint32_t, 4> full_view{}, availability{};
        std::array<float, 2> logical_ratio{};
        std::optional<std::uint32_t> texture, requested_view;
        bool source_pixels_available = false;
        std::optional<ImageSource> source;
    };
    struct BoundInputs {
        std::vector<BoundBinding> bindings;
        std::vector<BoundTexture> textures;
    };
    struct Entry {
        std::string name, stage;
    };
    struct Phase {
        std::string name;
        std::vector<Entry> entries;
        std::string source_sha256;
    };
    struct Program {
        std::string algorithm, program, variant, execution, vertex_entry, fragment_entry;
        std::vector<Phase> phases;
        std::string source_sha256;
        std::string digest_scope = "length-delimited program key/execution/ordered phase names and HLSL";
    };
    struct Buffer {
        std::uint64_t bytes = 0;
        std::string sha256;
    };
    struct UniformBinding {
        std::uint32_t binding = 0;
        std::string kind = "uniform";
        std::uint64_t bytes = 0;
        std::string sha256;
    };
    struct TextureBinding {
        std::uint32_t binding = 0;
        std::string kind = "texture_reference";
        std::optional<std::uint32_t> texture;
        std::uint32_t view = 0, dimension = 0;
        std::array<std::uint8_t, 4> fallback{};
    };
    struct SamplerBinding {
        std::uint32_t binding = 0;
        std::string kind = "sampler";
        std::array<std::uint32_t, 3> address{}, filter{};
        /// @brief 材质绑定请求的各向异性上限，1 表示关闭。
        std::uint32_t max_anisotropy = 1;
    };
    struct StencilFace {
        std::uint32_t compare = 0, fail = 0, depth_fail = 0, pass = 0;
    };
    struct Stencil {
        std::uint32_t read_mask = 0, write_mask = 0;
        StencilFace front, back;
    };
    struct Depth {
        bool test = false, write = false;
        std::uint32_t compare = 0;
        std::optional<Stencil> stencil;
    };
    struct State {
        std::uint32_t alpha = 0, blend = 0;
        bool two_sided = false;
        std::uint32_t depth = 0;
        std::optional<float> cutoff;
        std::optional<Depth> depth_stencil;
        std::uint32_t stencil_reference = 0;
    };
    struct BindingInputs {
        std::vector<std::variant<UniformBinding, TextureBinding, SamplerBinding>> bindings;
        std::optional<Buffer> preparation_uniform, resolve_uniform;
        bool accumulation_enabled = false;
        State state;
    };
    struct BufferOutput {
        std::string kind = "buffer";
        std::uint64_t bytes = 0;
    };
    struct ImageOutput {
        std::string kind = "texture", format, dimension;
        std::uint32_t width = 0, height = 0, layers = 0, mip_level = 0, sample_count = 1, bytes_per_texel = 0;
        std::uint64_t bytes_per_row = 0, staging_bytes_per_row = 0;
        std::uint32_t rows_per_image = 0;
    };
    struct MaterialInput {
        std::size_t id = 0;
        materials::ProgramKey program;
        glz::raw_json inputs;
    };
    struct SourceImage {
        std::uint32_t texture = 0, view = 0;
        ImageSource source;
    };
    struct UploadedImage {
        std::uint32_t texture = 0, view = 0;
        ImageSource source;
        std::optional<std::string> resource;
        std::optional<glz::raw_json> upload;
    };
    struct InputProvenance {
        std::vector<glz::raw_json> programs;
        std::vector<MaterialInput> material_bindings;
        std::vector<UploadedImage> images;
        std::string scope =
            "Prepared source-level instances and immutable host upload inputs; excludes GPU readback. Geometry admission, residency and actual drawing are separate.";
        std::string source_asset;
    };
    struct Range {
        std::uint64_t begin = 0, end = 0;
    };
    struct Mesh {
        std::size_t geometry_index = 0;
        std::uint32_t mesh = 0;
        std::size_t material = 0, vertices = 0, indices = 0;
        std::uint64_t instances = 0;
        std::vector<Range> instance_ranges;
    };
    /// @brief 写出所属普通记录；输出仅在完整编码及 JSON 有效性核验成功后发布。
    template<class T> bool write(const T &value, glz::raw_json &output, diagnostics::Failure &failure) {
        return capture_records::write(value, output.str, failure);
    }
    /// @brief 记录摘要明确使用本协议的 Glaze 编码，不冒充旧 DOM 的字节编码。
    template<class T>
    bool digest(const T &value,
        std::string_view scope,
        glz::raw_json &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::string text;
        if (!capture_records::write(value, text, failure)) {
            return false;
        }
        std::string hash;
        if (!crypto::sha256(std::as_bytes(std::span(text)), hash, failure, stop)) {
            return false;
        }
        return write(glz::merge{value, glz::obj{"sha256", hash, "digest_format", scope}}, output, failure);
    }
}
template<> struct glz::meta<qcodex::preview::raw_evidence::Resource> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
template<>
struct glz::meta<qcodex::preview::raw_evidence::Depth> : glz::meta<qcodex::preview::raw_evidence::Resource> {};
template<>
struct glz::meta<qcodex::preview::raw_evidence::UploadedImage> : glz::meta<qcodex::preview::raw_evidence::Resource> {};
