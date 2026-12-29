#pragma once
#include <qcodex/material/instance.hpp>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::materials {
    /**
     * @brief 材质执行 schema 中明确声明的 uniform、纹理或 sampler 资源类别。
     */
    enum class MaterialResourceKind {
        uniform,
        texture2d,
        texture2d_array,
        texture3d,
        texture_cube,
        sampler,
        texture_metrics,
        texture_view_metadata,
        texture_availability
    };
    /**
     * @brief 一个纹理与可选独立 sampler 的绑定关系。
     */
    struct TextureSamplerPair {
        std::uint32_t texture = 0;
        std::optional<std::uint32_t> sampler;
        bool operator==(const TextureSamplerPair &) const = default;
    };
    /**
     * @brief 材质资源绑定、字节大小及声明的纹理关系。
     */
    struct MaterialResource {
        std::uint32_t binding = 0;
        MaterialResourceKind kind = MaterialResourceKind::uniform;
        std::uint64_t size = 0;
        std::vector<TextureSamplerPair> pairs;
        std::vector<std::uint32_t> textures;
        bool operator==(const MaterialResource &) const = default;
    };
    /**
     * @brief 准备阶段允许创建的资源像素格式。
     */
    enum class PreparationFormat {
        rgba8_unorm,
        r32_float,
        rgba32_float
    };
    /**
     * @brief 准备资源的缓冲区或明确图像维度种类。
     */
    enum class PreparationKind {
        buffer,
        texture2d,
        texture2d_multisampled,
        texture2d_array,
        texture3d,
        sampler
    };
    /**
     * @brief 准备资源稳定 ID、格点字节需求和图像尺寸参数。
     */
    struct PreparationResource {
        std::string id;
        PreparationKind kind = PreparationKind::buffer;
        std::uint64_t bytes_per_grid_pixel = 0;
        PreparationFormat format = PreparationFormat::rgba8_unorm;
        std::uint32_t layers = 1, depth = 1;
        material::SamplerState sampler{};
        bool operator==(const PreparationResource &) const = default;
    };
    /**
     * @brief 准备阶段绑定的实际读写访问方式。
     */
    enum class PreparationAccess {
        storage_buffer_readwrite,
        storage_buffer_readonly,
        storage_texture_write,
        texture2d,
        texture2d_array,
        texture3d,
        texture2d_multisampled,
        sampler,
        nonfiltering_sampler
    };
    /**
     * @brief 准备资源键到 binding 与访问方式的映射。
     */
    struct PreparationBinding {
        std::uint32_t binding = 0;
        std::string resource;
        PreparationAccess access = PreparationAccess::storage_buffer_readonly;
        bool operator==(const PreparationBinding &) const = default;
    };
    /**
     * @brief 材质执行按 pixel 或 sample 求值的频率。
     */
    enum class Frequency {
        pixel,
        sample
    };
    /**
     * @brief 准备绘制是否使用不透明深度只读输入。
     */
    enum class PreparationDepth {
        disabled,
        opaque_readonly
    };
    /**
     * @brief 准备绘制使用视口或声明格点范围。
     */
    enum class RasterExtent {
        viewport,
        grid
    };
    /**
     * @brief 准备阶段的 fragment、绑定、深度与求值频率。
     */
    struct PreparationGeometry {
        std::string fragment;
        std::vector<PreparationBinding> bindings;
        PreparationDepth depth = PreparationDepth::disabled;
        Frequency frequency = Frequency::pixel;
        RasterExtent extent = RasterExtent::viewport;
        bool operator==(const PreparationGeometry &) const = default;
    };
    /**
     * @brief 具名 compute 入口、绑定及工作组尺寸声明。
     */
    struct ComputePhase {
        std::string phase, entry;
        std::vector<PreparationBinding> bindings;
        std::array<std::uint32_t, 3> workgroup{1, 1, 1};
        bool operator==(const ComputePhase &) const = default;
    };
    /**
     * @brief 具名全屏绘制的 vertex / fragment 与绑定。
     */
    struct FullscreenPhase {
        std::string phase, vertex, fragment;
        std::vector<PreparationBinding> bindings;
        bool operator==(const FullscreenPhase &) const = default;
    };
    /**
     * @brief 完整准备资源、清除和阶段顺序声明。
     */
    struct PreparationProgram {
        struct BufferClear {
            std::string resource;
            std::uint32_t value = 0;
            bool operator==(const BufferClear &) const = default;
        };
        struct ImageClear {
            std::string resource;
            std::array<float, 4> value{};
            bool operator==(const ImageClear &) const = default;
        };
        std::array<std::uint32_t, 2> grid_scale{1, 1};
        std::vector<PreparationResource> resources;
        bool texture_view_metadata = false;
        std::vector<std::uint32_t> resolve_view_bindings;
        PreparationGeometry geometry;
        ComputePhase clear, prefix;
        std::vector<BufferClear> buffer_clears;
        std::vector<ImageClear> image_clears;
        std::optional<FullscreenPhase> background;
        std::vector<PreparationBinding> accumulation_bindings, surface_bindings, resolve_bindings;
        std::optional<ComputePhase> surface_inputs, resolve_compute;
        std::optional<std::uint64_t> uniform_size;
        bool operator==(const PreparationProgram &) const = default;
    };
    /**
     * @brief 输入准备使用的格点、资源、uniform 与 compute 阶段。
     */
    struct InputPreparationProgram {
        std::array<std::uint32_t, 2> grid_scale{1, 1};
        std::uint32_t required_samples = 4;
        std::vector<PreparationResource> resources;
        std::optional<std::uint64_t> uniform_size;
        ComputePhase compute;
        struct ClassPhase {
            FullscreenPhase pass;
            std::string target;
            Frequency frequency = Frequency::sample;
            bool operator==(const ClassPhase &) const = default;
        };
        std::optional<ClassPhase> classification;
        std::vector<PreparationBinding> main_bindings;
        bool operator==(const InputPreparationProgram &) const = default;
    };
    /**
     * @brief 材质累积输出附件的明确格式。
     */
    enum class AccumulationFormat {
        rg11b10_ufloat,
        rgba16_float,
        rgba8_unorm,
        rg8_unorm
    };
    /** @brief 累积合同实际声明的来源深度／模板格式。 */
    enum class AccumulationDepthFormat {
        d32_float_s8_uint
    };
    /**
     * @brief resolve 阶段资源及其材质绑定 / 纹理可用性依赖。
     */
    struct ResolveResource {
        MaterialResource resource;
        std::optional<std::uint32_t> material_binding;
        std::vector<std::uint32_t> texture_availability;
        bool operator==(const ResolveResource &) const = default;
    };
    /**
     * @brief 累积结果 resolve 绘制和输入合同。
     */
    struct ResolveProgram {
        FullscreenPhase pass;
        Frequency frequency = Frequency::pixel;
        /// @brief 生成按本帧真实采样数选择的附件 Load / 尺寸函数；单采样声明使用 Texture2D。
        bool frame_sampled_targets = false;
        /// @brief 有值时必须匹配实际 resolve 目标，不以其它 HDR 格式替代原始量化。
        std::optional<AccumulationFormat> target_format;
        std::optional<std::uint64_t> uniform_size;
        std::vector<ResolveResource> resources;
        /// @brief 必须由当前帧显式提供的 set 3 只读资源，不创建替代图像或采样器。
        std::vector<PreparationBinding> frame_bindings;
        bool operator==(const ResolveProgram &) const = default;
    };
    /**
     * @brief 一个累积组的写入、resolve 及可选准备计划。
     * @note 处理模式由 InstanceSchema 拥有，并共同控制启用条件。
     */
    struct AccumulationProgram {
        std::string group, fragment;
        std::vector<AccumulationFormat> targets;
        /// @brief 非零时要求实际帧使用该采样数，零表示沿用帧配置。
        std::uint32_t required_samples = 0;
        /// @brief 非空时限定实际帧可用的采样数；与必需单值条件共同核验。
        std::vector<std::uint32_t> sample_counts;
        /// @brief 为真时附件及其清除或保留决定必须由帧来源提供，不新建零初始化附件。
        bool source_initialization = false;
        std::optional<AccumulationDepthFormat> source_depth_stencil_format;
        ResolveProgram resolve;
        std::optional<PreparationProgram> preparation;
        /** @brief 显式的相机首命中路径屏幕处理入口；每个完整路径样本单独发布，随后复用本组 resolve。 */
        struct PathScreen {
            std::string source, primary_source, vertex, fragment, resolved;
            bool operator==(const PathScreen &) const = default;
        };
        std::optional<PathScreen> path_screen;
        bool operator==(const AccumulationProgram &) const = default;
    };
    /**
     * @brief 贡献阶段的缓冲区绑定与每格点字节数。
     */
    struct ContributionBuffer {
        PreparationBinding binding;
        std::uint32_t bytes_per_grid_pixel = 0;
        bool operator==(const ContributionBuffer &) const = default;
    };
    /**
     * @brief 贡献阶段的入口、附件位置及格点 / 缓冲区需求。
     * @note 只贡献独立 opaque / cutout 主材质的光栅输出，不取代主材质明确声明的光线命中合同。
     */
    struct ContributionProgram {
        std::string group, vertex, fragment;
        std::vector<AccumulationFormat> targets;
        std::vector<std::uint32_t> output_locations;
        std::array<std::uint32_t, 2> grid_scale{1, 1};
        std::vector<ContributionBuffer> buffers;
        bool operator==(const ContributionProgram &) const = default;
    };
    /** @brief 光照前接收面覆层。片元输出随原始写入属性选择，覆盖保留在各附件的 A。 */
    struct ReceiverOverlay {
        /// @brief 当前主视图深度格式的常量单位及斜率偏移。
        float depth_bias_constant, depth_bias_slope;
        /// @brief 同时写入底色及金属度时，光滑度有独立的覆盖累积。
        bool writes_color;
        /// @brief 法线覆层与颜色覆层同帧时分开输出法线和光滑度。
        std::string split_smoothness_fragment;
    };
    /**
     * @brief 展开后 program 的原生执行合同，包括通道、资源、阶段与频率。
     */
    struct ExecutionSchema {
        std::string id, vertex, fragment, wire_fragment;
        std::uint32_t material_vertex_channels = 0, material_instance_channels = 0;
        bool deforms_vertices = false, dual_sample_inputs = false, fragment_depth_output = false;
        /// @brief 在主视图的不透明颜色之前只写深度，保持颜色和可见性附件原值。
        std::optional<material::CameraDepthBias> depth_only;
        /// @brief 绑定纹理时是否需要几何主 UV。仅依赖其他坐标的程序可显式关闭。
        bool textures_require_primary_uv = true;
        /// @brief 几何提供方必须发布本 mesh 的完整只读 buffer / 已求值局部位置。
        bool mesh_source_buffer = false, prepared_positions = false;
        /// @brief 该程序的光照图 UV 使用标准场景顶点的第二组坐标。
        bool map_surface_lightmap = false;
        /// @brief 显式在单采样路径或延迟背景完成后执行独立四采样相机累积；不授予 ray-hit / 次级输运。
        bool camera_composition = false;
        Frequency frequency = Frequency::pixel;
        std::vector<MaterialResource> resources;
        std::optional<InputPreparationProgram> input_preparation;
        std::optional<AccumulationProgram> accumulation;
        std::optional<ContributionProgram> contribution;
        /// @brief 在 GBuffer 产生后绘制，读取原接收面及有效深度，保持接收面身份和深度。
        std::optional<ReceiverOverlay> receiver_overlay;
    };
}
