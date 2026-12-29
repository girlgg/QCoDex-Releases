#pragma once
#include <qcodex/forward/model_plan.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <bitset>

namespace qcodex::pipeline::bf {
    /// @brief 按独立碎片生成参数计算初始范围。未识别的程序不推断空间语义。
    std::optional<render::SpatialBounds> spawn_bounds(const SceneGeometry &);

    /// @brief 两个计算阶段共享的 t4 记录。仅 known 置位的字可供程序读取。
    struct EmitterProperties {
        std::array<std::uint32_t, 408> words{};
        std::bitset<408> known;
        std::string simulation_sha256, spawn_sha256;
    };

    /// @brief 单个 BF 发射器在已提交帧末的环形队列。组剩余寿命按秒计。
    struct EmitterClock {
        std::uint32_t first = 0, last = 0, live = 0, generated = 0;
        /// @brief 本次时钟步请求的生成槽数，未确认 GPU 调度。
        std::uint32_t requested = 0;
        float accumulator = 0, rate = 0;
        EmitterProperties properties;
        /// @brief 单视图、无关联实例时的生成与模拟 b0，按原生字序保存。
        std::array<std::uint32_t, 12> spawn_constants{};
        std::array<std::uint32_t, 16> simulation_constants{};
        /// @brief 独立发射器随机序列与构造时的固定采样。
        std::uint32_t seed = 0;
        float initial_random = 0;
        /// @brief 上次提交的三个原生仿射行与未消费的位移余量。
        std::array<float, 12> rows{};
        float distance = 0;
        std::vector<float> remaining;
    };

    /// @brief 单个独立预览的 t10。投影、逆投影、相机后向轴、眼点 xyz 和深度纹素尺寸有来源。
    struct ParticleView {
        render::Matrix clip{}, unproject{};
        std::array<float, 24> reserved_before_eye{};
        std::array<float, 4> backward{};
        std::array<float, 3> eye{};
        std::array<float, 54> reserved_before_projection{};
        /// @brief 逆投影矩阵的第二列第二行，供近眼弹壳缩放使用。
        float inverse_projection_y = 0;
        std::array<float, 38> reserved_before_depth_eye{};
        /// @brief 深度视图眼点。独立主视图与生成视图共用相机。
        std::array<float, 3> depth_eye{};
        std::array<float, 65> reserved_before_texel{};
        std::array<float, 2> texel{};
        std::array<float, 30> reserved_tail{};
    };
    static_assert(sizeof(ParticleView) == 1024 && offsetof(ParticleView, unproject) == 64 &&
        offsetof(ParticleView, backward) == 224 && offsetof(ParticleView, eye) == 240 &&
        offsetof(ParticleView, inverse_projection_y) == 468 && offsetof(ParticleView, depth_eye) == 624 &&
        offsetof(ParticleView, texel) == 896);

    /// @brief t11 的独立场景输入。没有地形页表时不可读取后续地形参数。
    struct ParticleGlobals {
        float scene_time = 0, terrain_enabled = 0;
        std::array<float, 38> reserved{};
    };
    static_assert(sizeof(ParticleGlobals) == 160);

    /// @brief 同一模型的各发射器共用预览时间，以秒计。切换档位或后退时重建。
    struct ParticleFrame {
        double time = 0;
        std::uint32_t quality = 0;
        ParticleView view;
        ParticleGlobals globals;
        std::vector<EmitterClock> emitters;
    };

    /// @brief 单视图的间接计算计划。历史粒子按视图共享，常量、属性和命令仅写当前槽。
    struct ParticleExecution {
        std::string root;
        std::string unavailable;
        /// @brief 按生成和模拟程序共同选择粒子布局与碰撞模型。
        enum class Layout {
            box,
            polar,
            cluster,
            anchored,
            atlas,
            shell
        };
        std::vector<Layout> layouts;
        /// @brief 分组网格的格距和每组槽数，非正槽数表示使用成员容量。
        std::optional<std::array<std::uint32_t, 4>> grid;
        std::size_t count = 0;
        std::uint32_t capacity = 0;
        bool append(ModelDraws &, diagnostics::Failure &);
        bool write(
            render::PassRenderer &, const ParticleFrame &, bool advance, std::string &, diagnostics::Failure &) const;
    };

    /// @brief 地图直接根实例的生成与模拟计划。只为已经核验的程序分配紧凑的 t4 行与独立粒子区。
    struct WorldParticles {
        std::string root;
        struct Member {
            std::size_t index;
            bool simulate;
            std::uint32_t capacity;
        };
        std::vector<Member> members;
        /// @brief 区段借用视图持有的场景载荷，属性索引引用本视图的紧密 GPU 表。
        struct Volume {
            std::span<const std::uint8_t> section;
            std::array<std::string, 5> images;
            std::vector<std::uint32_t> properties;
            std::string instances;
            std::uint32_t capacity = 0;
        };
        std::vector<Volume> volumes;
        /// @brief 场景静态全局风的原生 t16 前 41 字。未解析时掩码为零。
        std::array<std::uint32_t, 41> wind{};
        std::uint32_t scene_required = 0, volume_deferred = 0;
        bool append(ModelDraws &, const materials::PreparedImageUploads &, diagnostics::Failure &);
        bool write(render::PassRenderer &,
            const ParticleFrame &,
            bool advance,
            ViewObservations &,
            diagnostics::Failure &) const;
    };

    /// @brief 从上一提交点准备当前调度。成功只发布候选状态，未提交帧不可推进历史。
    bool prepare_emitters(const asset::ProviderPayload &,
        double,
        std::uint32_t,
        const render::Matrix &clip,
        const std::array<float, 3> &eye,
        VkExtent2D extent,
        const ParticleFrame &,
        ParticleFrame &,
        std::string &,
        diagnostics::Failure &);

    /// @brief 复制本帧 BF 光照计算的只读输入，调用结束后来源可释放。
    void upload_storage(render::PassPlan &plan, const std::string &key, const auto &values) {
        const auto bytes = std::as_bytes(std::span(values));
        plan.resources.emplace_back(key,
            render::PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
            true);
    }

    /** @brief 借用紧邻 GESH 的同层网格字节和系数图的起始行，仅在当前计划组装期间有效。 */
    struct ProbeGridLayer {
        std::span<const std::uint8_t> bytes;
        std::uint32_t row, positions;
    };
    /// @brief 按已验证的网格位置和局部砖表组织探针的分散写入。
    bool append_probe_grid(ModelDraws &, std::span<const ProbeGridLayer>, diagnostics::Failure &);

    /** @brief 当前场景初始选择。网格序号指向本计划实际上传的切片，诊断可包含非活动层。 */
    struct ProbeLighting {
        bool dense = false;
        std::uint32_t slices = 0;
        std::optional<std::uint32_t> active;
        bool enabled() const {
            return dense || active.has_value();
        }
    };

    /** @brief 水面初始视图的根中心、细分参数与动态叶节点缓冲。 */
    struct OceanTree {
        std::string leaves;
        /// @brief 独立海洋边界提取使用的眼点相对反投影行和前向单位向量。
        std::string height_projection;
        std::array<float, 20> parameters{};
        /// @brief 作者重叠层开关、XYZ 缩放、XZ 剪切和旋转角（弧度）。
        std::array<float, 7> overlap{};
        std::uint32_t height = 0;
        /// @brief 以源坐标的相机和裁剪矩阵选择叶节点，写入当前帧的编号与拼接标志。
        bool update(
            render::PassRenderer &, const render::Matrix &, const std::array<float, 3> &, diagnostics::Failure &) const;
    };
    /// @brief 按层号紧密读回 BF 采样图，格式限 RGBA8_UNORM 或 RGBA16_SFLOAT。
    void capture_mips(render::PassPlan &plan,
        const std::string &image,
        const std::string &capture,
        VkExtent2D extent,
        unsigned levels,
        VkFormat format);
    /// @brief 只有完整的静态混合海面来源才能自动加入场景光照合成。
    bool has_static_ocean(const ModelDraws &);
    /// @brief 明确区分独立中间图、场景合成及从合成着色器直接捕获各项输入。
    enum class OceanComposition {
        disabled,
        scene,
        terms
    };
    /// @brief 按屏幕材质依赖与捕获请求生成海洋级联、深度和水线。
    bool append_ocean(ModelDraws &,
        const materials::PreparedImageUploads &,
        const std::string &view_buffer,
        OceanTree &,
        bool water_screen,
        OceanComposition composition,
        diagnostics::Failure &);
    /// @brief 从六面预乘光照生成局部反射的七级镜面卷积及覆盖率。
    void append_box_cube(render::PassPlan &, const std::string &root, bool project_sh);
    /// @brief 按当前视图请求生成静态远景、环境输入和分层光照图集。
    bool append_environment(
        ModelDraws &, const render::PassGraphics &, bool sample_lightmaps, ProbeLighting &, diagnostics::Failure &);
    /// @brief 从已验证的 BF 几何与本视图参数生成绘制计划，供同步及异步编译共用。
    bool build_frame(std::shared_ptr<const SceneGeometry>,
        const materials::PreparedImageUploads &,
        SceneView,
        std::string prefix,
        SceneDraft &,
        diagnostics::Failure &,
        std::stop_token,
        std::shared_ptr<const SceneGeometryRecipe>);
}
