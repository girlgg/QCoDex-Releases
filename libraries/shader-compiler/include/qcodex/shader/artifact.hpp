#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::shader {
    /**
     * @brief 当前编译与反射支持的 shader 阶段。
     */
    enum class Stage {
        vertex,
        fragment,
        compute
    };
    /** @brief 反射标量；unknown 保留无法表达的宽度或种类。 */
    enum class Scalar {
        f32,
        f16,
        u32,
        i32,
        boolean,
        unknown
    };
    /** @brief 阶段 IO 的插值规则。 */
    enum class Interpolation {
        perspective,
        linear,
        flat,
        unknown
    };
    /** @brief 阶段 IO 的采样位置规则。 */
    enum class Sampling {
        none,
        center,
        centroid,
        sample,
        first,
        either,
        unknown
    };
    /** @brief 原生资源种类；设备功能与材质语义由消费方核验。 */
    enum class ResourceKind {
        uniform_buffer,
        storage_buffer,
        readonly_storage_buffer,
        sampler,
        sampled_texture,
        multisampled_texture,
        storage_texture_write,
        storage_texture_read,
        storage_texture_readwrite,
        depth_texture,
        depth_multisampled_texture,
        external_texture,
        readonly_texel_buffer,
        readwrite_texel_buffer,
        input_attachment,
        acceleration_structure
    };
    /** @brief 纹理视图维度。 */
    enum class Dimension {
        none,
        d1,
        d2,
        d2_array,
        d3,
        cube,
        cube_array
    };
    /** @brief 图像数值类别；过滤要求由材质合同声明。 */
    enum class SampleKind {
        floating,
        unsigned_integer,
        signed_integer,
        filterable,
        unfilterable,
        unknown
    };
    /** @brief 材质采样器过滤合同；SPIR-V 本身未编码时保持 unknown。 */
    enum class SamplerKind {
        comparison,
        filtering,
        nonfiltering,
        unknown
    };
    /** @brief 递归物理布局的类型种类。 */
    enum class TypeKind {
        scalar,
        vector,
        matrix,
        array,
        structure,
        atomic
    };
    struct TypeLayout;
    /**
     * @brief 反射出的结构成员，offset/size/alignment 均以字节计。
     */
    struct MemberLayout {
        std::string name;
        std::uint32_t offset = 0, size = 0, alignment = 0;
        std::shared_ptr<const TypeLayout> type;
    };
    /**
     * @brief SPIR-V 物理类型布局，包含数组跨度、矩阵次序和递归成员。
     */
    struct TypeLayout {
        TypeKind kind = TypeKind::scalar;
        Scalar scalar = Scalar::unknown;
        std::uint32_t size = 0, alignment = 0, columns = 1, rows = 1, stride = 0;
        /// @brief SPIR-V 物理内存次序，可能与 HLSL 源码写法不同。
        bool row_major = false;
        std::optional<std::uint32_t> array_count;
        std::shared_ptr<const TypeLayout> element;
        std::vector<MemberLayout> members;
    };
    /**
     * @brief shader 资源绑定与最小尺寸合同，group/binding 对应原生 descriptor 位置。
     */
    struct Resource {
        std::uint32_t group = 0, binding = 0;
        ResourceKind kind = ResourceKind::uniform_buffer;
        std::uint64_t minimum_size = 0, size_without_padding = 0;
        std::optional<std::uint32_t> array_count;
        std::string name;
        Dimension dimension = Dimension::none;
        SampleKind sample_kind = SampleKind::floating;
        SamplerKind sampler_kind = SamplerKind::unknown;
        std::string storage_format;
        std::shared_ptr<const TypeLayout> layout;
    };
    /**
     * @brief shader 阶段输入或输出的 location、标量类型和插值属性。
     */
    struct Variable {
        std::string name;
        std::optional<std::uint32_t> location;
        std::optional<std::uint32_t> blend_source;
        Scalar scalar = Scalar::unknown;
        std::uint32_t components = 1;
        Interpolation interpolation = Interpolation::unknown;
        Sampling sampling = Sampling::unknown;
    };
    /**
     * @brief 指定入口的资源与阶段 IO 反射，以及工作组内存等能力需求。
     */
    struct Reflection {
        std::string entry_point;
        Stage stage = Stage::vertex;
        std::array<std::uint32_t, 3> workgroup{0, 0, 0};
        std::uint64_t workgroup_storage_size = 0;
        std::vector<Resource> resources;
        std::vector<Variable> inputs, outputs;
        bool sample_index = false, input_sample_mask = false, output_sample_mask = false;
        bool fragment_depth = false, front_facing = false;
    };
    /**
     * @brief 不可变发布的 SPIR-V、反射和编译身份；由活动计划或 program 保持共享所有权。
     */
    struct Artifact {
        std::vector<std::uint32_t> spirv;
        Reflection reflection;
        std::string source_sha256;
        std::string key;
        /// @brief 最终 SPIR-V 的内容身份，用于同一设备上的不可变模块复用。
        std::string module_hash;
        std::string compiler;
    };
    using SharedArtifact = std::shared_ptr<const Artifact>;

}
