#pragma once
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/render/spatial.hpp>
#include <qcodex/render/renderer.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <optional>
#include <map>
#include <span>
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>
#include <qcodex/forward/model_plan.hpp>

namespace qcodex::pipeline::ff {
    /// @brief 模拟输出的场景模型和世界变换。视图另选实际驻留档。
    struct ModelSample {
        std::uint32_t model;
        render::Matrix transform;
        /// @brief 线性 RGB 与原始 A、发光强度。未请求对应列时保持中性。
        std::array<float, 4> color{1, 1, 1, 1}, emission{1, 1, 1, 1};
    };

    /// @brief 以来源空间表示的帧样本，材质序号只对当前场景有效。
    struct QuadSample {
        render::Point3 position{}, size{};
        /// @brief 定向面片的世界轴。条带只提供纵轴，由视图确定横轴。
        render::Point3 horizontal{}, vertical{};
        std::array<float, 2> pivot{};
        std::array<float, 4> color{}, emission{};
        float angle = 0, phase = 0, random_start = 0;
        std::uint32_t material = 0, root_component = 0;
        /// @brief 借用当前场景中的发射器直到本帧打包完成。子级保留自身定义与候选。
        const asset_readers::iw_fastfile::EmitterDefinition *emitter = nullptr;
        std::uint64_t definition = 0;
        std::uint32_t candidate = 0;
        /// @brief 29 号候选原始序号，根自身绘制时为空。
        std::optional<std::uint32_t> parent_slot;
        /// @brief 位 0、1 分别反转 U、V。打包时写入记录控制字的位 24、25。
        std::uint32_t uv_flip = 0;
    };

    /// @brief 投影体以原始场景为坐标系，材质只借用至本帧上传结束。
    struct ImpactSample {
        const asset_readers::iw_fastfile::ImpactMaterial *material = nullptr;
        render::Point3 position, size;
        std::array<render::Point3, 3> axes;
        std::array<float, 4> color;
        std::uint32_t component;
        bool persistent = false;
    };

    /// @brief 当前播放代次的累计接收结果。驻留数包括尚未淡入的记录。
    struct MarkCounters {
        std::uint32_t requests = 0, filtered = 0, unbound = 0, missed = 0, overlap = 0, accepted = 0, expired = 0,
                      evicted = 0, resident = 0;
    };

    /// @brief 一次采样的实际计数，区分空间准入、延迟出生和已停止的在途粒子。
    struct ParticleFrame {
        /// @brief 与模拟共用的视图秒数，驱动材质坐标，独立于粒子出生年龄。
        float seconds = 0;
        std::uint32_t initial = 0, spatial = 0, pending = 0, disabled = 0, missing = 0, filtered = 0;
        std::uint32_t live = 0, definitions = 0, option19 = 0;
        std::uint32_t parents = 0, children = 0, missing_children = 0, compiled = 0;
        std::uint32_t unsupported_children = 0, filtered_children = 0, fields = 0, field_hits = 0;
        /// @brief 仍驻留的父代自启动以来的累计次数，同一时刻多视图重复采样不会递增。
        std::uint32_t root_births = 0;
        /// @brief 距离组件累计提交颗数（含延期）、其中低速回退数，以及实际激活数。
        std::uint32_t distance_submitted = 0, distance_fallback = 0, distance_activated = 0;
        std::uint32_t spawns = 0, soft_stops = 0, hard_stops = 0, child_births = 0;
        std::uint32_t eligible = 0, active = 0, waiting = 0, draining = 0, unsupported = 0;
        /// @brief 行查找失败与逐组件的互斥拒绝原因。距离外仍可能有消退粒子。
        std::uint32_t missing_systems = 0, read_failed = 0, quality_excluded = 0, rejected = 0, outside = 0;
        std::vector<ModelSample> models;
        std::vector<QuadSample> quads;
        std::vector<ImpactSample> marks;
        MarkCounters births;
        std::uint32_t quality = 0;
    };

    /// @brief 同一材质可同时被活投影和出生印记借用。
    struct ImpactBudget {
        std::uint64_t capacity = 0;
        bool births = false;
    };
    using ImpactBudgets = std::map<asset_readers::iw_fastfile::ImpactMaterial, ImpactBudget>;
    const ImpactBudgets &impact_budgets(const SceneEffects &effects);

    /// @brief 冻结首次积分前的投影与来源身份。持久记录不保存帧槽或定义指针。
    struct BirthImpact {
        ImpactSample initial{};
        asset_readers::iw_fastfile::EmitterDefinition::BirthMark timing;
        std::uint64_t table, system, key;
        std::uint32_t emitter, slot;
        std::int64_t created, last_submit;
    };
    using ParticleSystems =
        std::map<std::pair<std::uint64_t, std::uint64_t>, asset_readers::iw_fastfile::ParticleDefinition>;
    /// @brief 在播放锁内完成接收与退休。每个视图从当前定义重取绑定，跨驻留换档不复用图像编号。
    struct BirthImpacts {
        static constexpr unsigned capacity = 2048;
        MarkCounters counters;
        std::vector<BirthImpact> pending, resident;
        void resolve(const SceneEffects &,
            std::span<const PreparedMeshGeometry>,
            const render::VisibilityView &,
            std::int64_t,
            bool);
        void sample(std::int64_t, std::optional<std::uint32_t>, const ParticleSystems &, ParticleFrame &);
    };

    /// @brief 视图共享的四边形材质需求，容量尚未按 GPU 批次上限裁剪。
    struct QuadBudget {
        asset_readers::iw_fastfile::QuadMaterial material;
        std::uint64_t capacity = 0;
    };
    /// @brief 只借用场景定义，实例及播放时钟仍由运行时独占。
    const std::map<std::uint32_t, QuadBudget> &quad_budgets(const SceneEffects &effects);
    inline render::Point3 particle_cross(const render::Point3 &a, const render::Point3 &b) {
        return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    }

    bool prepare_particles(const asset::SceneGeometry &, SceneGeometry &, diagnostics::Failure &);
    /// @brief 一个模型各驻留档共享子面实例流，几何与材质仍由普通模型计划持有。
    struct ModelLevels {
        render::DistanceLod lod;
        std::vector<const render::InstanceSet *> streams;
        std::uint32_t capacity = 0;
    };
    using ModelStreams = std::map<std::uint32_t, ModelLevels>;
    const ModelStreams &model_streams(const SceneEffects &);
    bool prepare_model_instances(const asset::SceneGeometry &,
        SceneGeometry &,
        const std::map<std::uint32_t, std::uint64_t> &,
        ModelStreams &,
        diagnostics::Failure &);
    /// @brief 视图独占实例前缀，主色、深度和太阳投影复用同一档及变换。
    struct ModelParticles {
        struct Batch {
            std::string resource;
            std::vector<render::SceneInstance> instances;
        };
        std::map<const render::InstanceSet *, Batch> batches;
        void prepare(SceneDraft &);
        bool write(render::PassRenderer &,
            const SceneEffects &,
            const render::VisibilityView &,
            const ParticleFrame &,
            ViewObservations &,
            diagnostics::Failure &);
    };
    void sample_particles(SceneEffects &,
        const render::FrameSnapshot &,
        const render::VisibilityView &view,
        std::optional<std::uint32_t> weather_row,
        ParticleFrame &,
        std::span<const PreparedMeshGeometry> meshes = {});
    std::span<const std::uint8_t> mark_slots(const SceneEffects &effects);
    bool world_mark_receiver(const SceneEffects &, const PreparedMeshGeometry &);

    /// @brief 一个四边形只占一条记录，索引模板和每帧上传由所有阶段共享。
    struct QuadRecord {
        render::Point3 position{};
        float scene_level = 0;
        std::array<std::uint32_t, 3> shape{};
        std::uint32_t control = 0;
        std::array<std::uint32_t, 2> tint{};
        std::uint32_t emission = 0, intensity = 0, light_uv = 0, phase = 0, weight = 0;
    };
    /// @brief 视图私有的投影记录与图像绑定，复用粒子实例和材质纹理上传。
    struct ImpactDraws {
        struct Record {
            std::array<float, 4> center, axis, u, v, color, tint, ranges;
        };
        struct Batch {
            std::string records;
            std::array<std::string, 4> textures;
            std::vector<Record> instances;
            bool births = false;
            std::uint32_t capacity = 0;
        };
        std::map<asset_readers::iw_fastfile::ImpactMaterial, Batch> batches;
        void prepare(ModelDraws &, const materials::PreparedImageUploads &);
        bool preview = false, active = false, births = false;
        /// @brief 统计本计划的许可世界网格和实际配对绘制，区分几何接收与相机通道。
        std::uint32_t world_meshes = 0, paired_meshes = 0, receiver_draws = 0;
        std::uint32_t supplemental_draws = 0;
        /// @brief 接收槽按原生声明统计，与多档网格和帧内绘制数独立。
        std::uint32_t allowed_slots = 0, unresolved_slots = 0, material_disabled_slots = 0, surface_disabled_slots = 0;
        void append(ModelDraws &, std::string_view shader, bool supplemental = false);
        bool write(render::PassRenderer &, const ParticleFrame &, ViewObservations &, diagnostics::Failure &);
    };

    static_assert(sizeof(QuadRecord) == 60);

    /// @brief 按真实绑定分批，缓冲只在所属执行器的帧槽内写入。
    struct QuadDraws {
        struct Batch {
            asset_readers::iw_fastfile::QuadMaterial material;
            std::array<std::string, asset_readers::iw_fastfile::QuadMaterial::slots.size()> textures;
            std::string records;
            std::uint32_t capacity = 0;
            std::vector<QuadRecord> packed;
        };
        std::map<std::uint32_t, Batch> batches;
        std::map<std::uint32_t, std::string_view> missing;
        std::string indices;
        /// @brief 同一级的三次滤波共享间接参数，无可见偏移时写入零组。
        std::string filter_dispatch;
        std::array<VkDispatchIndirectCommand, 4> filter_groups{};
        std::uint32_t unbound = 0;
        bool independent = false;
        /// @brief 只为普通颜色批次安排探针与消光。偏移批次仍共享记录上传。
        bool has_color = false, has_offset = false, vector_path = false;
        void offset(ModelDraws &, std::string_view quad, std::string_view filter) const;
        void prepare(ModelDraws &, const materials::PreparedImageUploads &);
        void extinction(ModelDraws &, std::string_view source) const;
        void composite(ModelDraws &, std::string_view source, std::string_view lighting, std::string_view grid) const;
        bool write(render::PassRenderer &,
            const render::VisibilityView &,
            const ParticleFrame &,
            ViewObservations &,
            diagnostics::Failure &);
    };
}
