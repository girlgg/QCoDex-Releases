#pragma once
#include <map>
#include <set>
#include <qcodex/asset/physics.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/record.hpp>
#include <qcodex/asset/parse_audit.hpp>
#include <qcodex/asset/domains.hpp>
#include <qcodex/asset/native_files.hpp>
#include <qcodex/source/context.hpp>
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/image.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/animation.hpp>
#include <qcodex/asset/audio.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset/names.hpp>
#include <qcodex/asset/labels.hpp>
#include <qcodex/asset/references.hpp>
#include <qcodex/asset/geometry_coverage.hpp>
#include <variant>
#include <qcodex/names/dictionary.hpp>
#include <span>
#include <map>

namespace qcodex::catalog {
    class IReferences;
}
namespace qcodex::asset {
    /// @brief 批量读取时串行借用的提供方工作集。仅持有当前组，切换来源时释放，编码不借用此对象。
    struct RecordBatch {
        /// @brief 私有准备结果由实际提供方解释，持有者仍需核对输入修订和依赖。
        struct Preparation {
            virtual ~Preparation() = default;
        };
        std::shared_ptr<const Preparation> prepared;
        std::uint64_t builds = 0, hits = 0;
    };

    /**
     * @brief 本次读取涉及的物理文件、字节长度及可用的修订值。
     */
    struct SourceComponent {
        std::filesystem::path path;
        std::uint64_t size = 0;
        std::optional<std::string> revision;
        /// @brief 同次已核验物理观察的原始高精度修改时间；缺省时由目录另行观察。
        std::optional<std::int64_t> modified_time;
    };
    /**
     * @brief 本次观察时依赖路径是否存在，用于检测成员集合变化。
     */
    struct SourcePathState {
        std::filesystem::path path;
        bool exists = false;
    };
    /**
     * @brief 提供方声明的原生类型、映射类型和条目槽数量。
     */
    struct SourceTypeCount {
        std::string type_id, native_id;
        std::optional<std::string> native_name;
        std::string display_name;
        std::uint64_t declared_slots = 0;
    };
    /**
     * @brief 保留原始序号的条目身份及可用证据，不以名称可用性替代身份核验。
     */
    struct SourceLocation {
        /// @brief SourceReceipt.components 的槽；范围为该物理文件内字节，不是解压后地址。
        std::uint32_t component = 0;
        std::uint64_t offset = 0, stored_size = 0, logical_offset = 0, logical_size = 0;
        std::vector<std::uint8_t> content_token, metadata;
        /// @brief 当前物理候选的必要原生身份；有歧义时不提升为目录成员的唯一身份。
        std::string native_key, type_id;
    };
    /** @brief 有序原生索引单元及其目录头位置；不代表已选择最终内容版本。 */
    struct SourceIndexUnit {
        std::string key;
        std::uint64_t ordinal = 0;
        std::vector<SourceLocation> locations;
    };
    /** @brief 一条目录成员的原生身份；多位置保存真实候选，不隐式决定来源优先级。 */
    struct SourceIdentityEntry {
        std::uint64_t ordinal = 0;
        std::string type_id;
        std::optional<std::string> native_key;
        bool identity_verified = false;
        bool text_available = false;
        ProviderPayload payload;
        std::optional<std::string> object_key, input_sha256;
        std::optional<NormalizedNameKey> normalized_name_key;
        /// @note 提供方核验的显示回退值，不能作为原生条目身份。
        std::optional<std::string> display_name;
        /// @brief 索引遍历同时取得的文件内名称证据；不改变成员原始身份。
        std::vector<NameEvidence> file_names;
        std::vector<SourceLocation> locations;
    };
    /**
     * @brief 原生遍历停止位置及原因；consumed_bytes 为已消费字节数。
     */
    struct SourceWalkDiagnostic {
        std::string code;
        localization::Text message;
        std::uint64_t ordinal = 0, consumed_bytes = 0;
    };
    /**
     * @brief 保持派生结果的物理输入稳定至发布，并提供读后重新核验能力。
     */
    class ISourceLease;
    /** @brief 可重新打开的关系输入。目录仅用于记录缺席候选和成员范围的变化。 */
    struct RelationInputs {
        std::set<std::filesystem::path> files, absent, directories;
        std::set<const ISourceLease *> visited;
        bool decoder = false;
        bool collect(const std::shared_ptr<const ISourceLease> &);
    };
    class ISourceLease {
    public:
        virtual ~ISourceLease() = default;
        /// @brief 仅在可完整重建该租约时提供关系依赖，未知租约禁止落盘复用。
        virtual bool relation_inputs(RelationInputs &) const {
            return false;
        }
        virtual bool verify(diagnostics::Failure &operation_failure) const = 0;
    };
    inline bool RelationInputs::collect(const std::shared_ptr<const ISourceLease> &lease) {
        return lease && (!visited.insert(lease.get()).second || lease->relation_inputs(*this));
    }
    /** @brief 单个模型的原生材质声明；lods 和槽保留全部声明，不读取几何载荷。 */
    struct ModelMaterialDeclaration {
        AssetRef asset;
        std::vector<ModelLod> lods;
        /// @brief appearance.model_slots 的起始索引及本模型声明的槽数，单位为槽。
        std::uint32_t first_slot = 0, slot_count = 0;
        std::optional<DataDiagnostic> error;
    };
    /**
     * @brief 一次来源批次的模型关系及共享原生支持判断；不证明图像、顶点、编译或 GPU 已可用。
     * @note 仅在整体 lease 核验成功后发布；槽索引指向 appearance.model_slots。
     */
    struct ModelMaterialBatch;
    /**
     * @brief 一次来源读取的身份、物理输入、依赖与 lease 收据。
     * @note 持有 lease 不替代发布前 verify；读取过程得到的引用发现失败单独保存在 reference_error。
     */
    struct SourceReceipt {
        source::FormatIdentity identity;
        std::string adapter_revision, reader_revision;
        std::filesystem::path path;
        std::string format;
        /// @brief 提供方不透明输入修订；不要求或承诺整文件 SHA-256。
        std::string input_sha256;
        std::vector<SourceComponent> components;
        std::vector<SourcePathState> membership;
        bool patched = false;
        /// @note 复用要求每个物理 FF/FP 输入均有 OS 身份 / 修订证明。
        std::optional<std::string> observation_key;
        std::shared_ptr<const ISourceLease> lease;
        std::optional<names::SnapshotState> name_dictionary;
        std::vector<LabelBaseline> label_baseline;
        /// @brief 提供方声明的材质、图像等资产名称查询域。空值表示没有声明。
        std::string label_domain;
        /// @note 记录本次实际消费的定义条目；物理输入保护仍由 lease 持有。
        std::vector<AssetRef> dependencies;
        std::optional<ReferenceDiscovery> reference_discovery;
        std::optional<DataDiagnostic> reference_error;
    };
    /** @brief 来源批次实际拥有的原生材质和模型槽关系；批次结束释放私有原生结构。 */
    struct ModelMaterialBatch : SourceReceipt {
        std::vector<ModelMaterialDeclaration> models;
        AppearanceData appearance;
    };
    /**
     * @brief 一个物理来源读取批次；按完整逻辑来源分组读取，不混合不同对象的材质索引。
     * @note 普通同步调用，不可并发使用；安装上下文、提供方和冻结引用查询须覆盖本对象寿命；read 沿用同一批次取消上下文。实现共享包输入和必要 shader 身份读取。
     */
    class IModelMaterialsReader {
    public:
        virtual ~IModelMaterialsReader() = default;
        virtual bool read(std::span<const AssetRef>, ModelMaterialBatch &, diagnostics::Failure &, std::stop_token) = 0;
    };
    /**
     * @brief 索引各阶段用时，字段单位均为毫秒。
     */
    struct SourceIndexTimings {
        double transport_ms = 0, input_hash_ms = 0, patch_ms = 0, directory_ms = 0;
    };
    /**
     * @brief 来源索引覆盖与计数；过滤类型的完整性不代表整个来源全部类型完整。
     */
    struct SourceIndex : SourceReceipt {
        /// @brief 解析结束后本索引及来源 lease 的保留字节估计；缺省表示提供方尚未声明，不含数据库准备连接。
        std::optional<std::uint64_t> retained_memory_bytes;
        /// @note 过滤索引保留原始 ordinal，只声明选中槽的覆盖，不承诺其他类型完整。
        std::vector<std::string> indexed_types;
        bool selected_types_complete = false;
        SourceIndexTimings timings;
        std::uint64_t effective_body_bytes = 0, scriptstring_slots = 0, declared_asset_slots = 0;
        std::vector<SourceTypeCount> types;
        std::uint64_t indexed_body_bytes = 0;
        std::optional<SourceWalkDiagnostic> identity_diagnostic;
        /// @note 只有全部声明目录身份及所消费输入完成核验后才为 true；不声明所有载荷已读取。
        bool index_complete = false;
        /// @brief 完整索引遍历已同时取得文件名称时声明读取器修订；发布方与目录一起提交完成状态。
        std::optional<std::string> file_name_reader_revision;
    };
    /**
     * @brief 索引及其保留的原生身份条目和来源对象。
     */
    struct SourceInspection : SourceIndex {
        std::vector<SourceIdentityEntry> native_entries;
        std::vector<SourceObject> objects;
    };
    /**
     * @brief 带来源收据的原生解析检查报告。
     */
    struct SourceParseAudit : SourceReceipt {
        ParseAuditData audit;
    };
    /**
     * @brief 同步接收条目和对象流；发布方在事务内核验全局唯一性及嵌入引用。
     */
    class ISourceIndexSink {
    public:
        virtual ~ISourceIndexSink() = default;
        /** @brief 在条目输出前声明稳定来源；允许嵌入来源批次更新，重处理不在同步回调中调度。 */
        virtual bool begin(const SourceIndex &, diagnostics::Failure &) {
            return true;
        }
        virtual bool unit(const SourceIndexUnit &, diagnostics::Failure &) {
            return true;
        }
        virtual bool entry(SourceIdentityEntry, diagnostics::Failure &) = 0;
        virtual bool object(SourceObject, diagnostics::Failure &) = 0;
        /// @note 发布所有者在原子事务中检查全局对象唯一性及嵌入引用，各流内保持原序。
    };
    using SourceDecodeError = DataDiagnostic;
    /**
     * @brief 原生本地化条目；raw 为空指针与已终止的空字符串保持区别。
     */
    struct LocalizedEntry {
        std::uint64_t ordinal = 0, key = 0;
        std::optional<std::uint64_t> registered_key;
        /// @note 原生空指针与已终止的空字符串保持区别。
        std::optional<std::vector<std::uint8_t>> raw;
        std::optional<std::string> text;
        std::optional<SourceDecodeError> decode_error;
    };
    /**
     * @brief 本请求采用的提供方编码标识；空字符串保留提供方默认解释。
     */
    struct LocalizationReadOptions {
        /// @note 提供方拥有的编码身份作用于本次全部行；空值保留既有默认解释。
        std::string encoding;
    };
    /**
     * @brief 带来源收据的本地化读取结果与实际消费计数。
     */
    struct SourceLocalization : SourceReceipt {
        std::string encoding;
        std::uint64_t declared_asset_slots = 0, parsed_asset_slots = 0, consumed_bytes = 0;
        std::vector<LocalizedEntry> entries;
    };
    /**
     * @brief 观察时的来源候选及提供方声明的物理输入，不代表已完成索引。
     */
    struct SourceCandidate {
        std::filesystem::path path;
        std::string provider_key, display_name;
        std::optional<std::string> observation_key;
        /// @note 观察时由提供方声明的物理输入，包含上次成功索引后新出现的可选输入。
        std::vector<SourceComponent> components;
        /// @brief 目录准备工作集估计字节；零时装配方使用统一策略的单项工作窗口。
        std::uint64_t index_memory_bytes = 0;
    };
    /// @brief 批量发现中无法观察的单文件及其原始诊断。
    struct SourceFileFailure {
        std::filesystem::path path;
        diagnostics::Failure failure;
    };
    /// @brief 提供方已发现的候选及可独立跳过的文件，整批失败或取消时不发布。
    struct SourceCandidates {
        std::vector<SourceCandidate> candidates;
        std::vector<SourceFileFailure> failures;
    };
    /**
     * @brief 原始记录数据及其 AssetRef 和来源核验收据。
     */
    struct DataValue;
    struct ScriptGraph;
    struct DataBodyView;
    struct SourceGeometryPreview;
    /// @brief 本发生项实际核验的有效正文坐标，end 是末尾后一字节。
    struct DataBodyRange {
        std::uint64_t begin = 0, end = 0;
        /// @brief true 表示提供方的结构读取器走到了 end，false 表示仅核验了本地原字节的独立边界。
        bool walked = false;
    };
    /// @brief 记录读取用途。粒子结构检查不准备显示资源。
    enum class RecordProjection {
        data,
        original,
        particles,
        /// @brief 额外检查所选粒子的原生依赖，不解码图像。
        particle_dependencies
    };

    /// @brief 按原始次序保存模块，正文缺失时不推断启用状态。
    struct ParticleModuleRecord {
        std::uint32_t state = 0, phase = 0, tag = 0;
        std::optional<bool> enabled;
        std::vector<std::string> candidates;
        /// @brief 提供方从已核验正文读取的诊断值。缺失字段不代表零。
        std::map<std::string, std::uint64_t> inputs;
    };
    /// @brief 数组位置即原始组件序号，问题仅影响本组件的解释。
    struct ParticleComponentRecord {
        std::uint32_t states = 0;
        std::vector<std::uint32_t> state_types;
        std::vector<ParticleModuleRecord> modules;
        std::vector<std::string> issues;
    };
    /// @brief 所选根和可读取子定义的原生声明。按本次解析顺序记录，不作为全局身份。
    struct ParticleDependencies {
        std::vector<std::string> definitions, materials, images, issues;
    };
    /// @brief 原生定义读取结果，未执行图像解码及模拟。
    struct ParticleRecord {
        std::vector<ParticleComponentRecord> components;
        std::optional<ParticleDependencies> dependencies;
    };
    /// @brief 实际候选序号指向本次文档的原生外观表，子序号在同一粒子预览内有效，零表示空槽。
    struct ParticleInputs {
        std::vector<std::uint32_t> materials;
        std::vector<std::uint64_t> children;
    };
    /// @brief 目录打开期间解析的系统与组件，保留原始槽次序，不跨来源复用局部序号。
    struct ParticleDefinition {
        std::uint64_t id = 0;
        std::string key, source_asset_id;
        std::vector<ParticleComponentRecord> components;
        std::vector<ParticleInputs> inputs;
    };
    /// @brief 由提供方按实际原生技术与槽生成的预览绑定。空请求表示输入未核验通过。
    struct ParticleBinding {
        std::uint32_t material = 0;
        std::string source_asset_id;
        std::vector<std::uint32_t> requests;
        std::map<std::string, std::uint32_t> images;
    };
    /// @brief 仅供活动文档检查，不参与渲染和导出。可跳转的资产 ID 必须属于同一来源收据。
    struct ParticlePreview {
        std::vector<ParticleDefinition> systems;
        std::vector<ParticleBinding> bindings;
    };
    /// @brief 从原生容器恢复的逻辑文件，字节不含容器压缩层和存储后缀。
    struct DecodedFile {
        std::string extension;
        std::vector<std::uint8_t> bytes;
        /// @brief 已核验结构的离线指令或链接记录清单，不执行脚本。
        std::string listing;
    };
    struct SourceRecord : SourceReceipt {
        /// @brief 与 data 同次读取发布，受同一来源租约保护。
        std::shared_ptr<const DecodedFile> decoded_file;
        AssetRef asset;
        RecordData record;
        std::shared_ptr<const ParticleRecord> particles;
        /// @brief 提供方已发布的数据预览字段，拥有字典值和真实资产引用。
        std::shared_ptr<const DataValue> data;
        /// @brief 仅结构化投影失败时的真实原因，原始记录仍可查看。
        std::optional<diagnostics::Failure> data_failure;
        /// @brief 结构化投影包含尚未解释的内容。
        bool data_partial = false;
        /// @brief 配置正文在 data 根对象中的字段下标。按冻结来源完整读取，和原始布局字段分开。
        std::optional<std::size_t> configuration_field;
        /// @brief 按原生对象身份共享的脚本配置，独立于通用结构观察字段。
        std::shared_ptr<const ScriptGraph> script_graph;
        /// @brief 同一资产从原始记录所携带的独立几何预览，保留该条目的来源身份。
        std::shared_ptr<const SourceGeometryPreview> geometry_preview;
        /// @brief 只有来源读者能证明此发生项的边界时才提供。
        std::optional<DataBodyRange> data_body_range;
        /// @brief 原始资产查看请求独占的正文访问；不写入预览文档或普通记录缓存。
        std::shared_ptr<const DataBodyView> body;
        /** @brief 声库中已核验的别名及其样本目录键。若有未解析的样本槽，保留空项。 */
        struct SoundBank {
            std::string sample_type;
            std::map<std::uint64_t, std::vector<std::optional<std::string>>> aliases;
        };
        std::optional<SoundBank> sound_bank;
    };
    /**
     * @brief 单条文本及其原始条目、解码诊断和来源收据。
     */
    struct SourceText : SourceReceipt {
        AssetRef asset;
        LocalizedEntry entry;
    };
    /**
     * @brief 来源图像及保持物理输入可核验的收据。
     */
    struct SourceImage : SourceReceipt {
        AssetRef asset;
        ImageData image;
    };
    /**
     * @brief 材质中指定声明索引的图像与来源收据。
     */
    struct SourceMaterialImage : SourceReceipt {
        std::uint32_t image_index = 0;
        MaterialImage image;
    };
    /// @brief 根来源确认的渲染版本线索，不改变原始资产绑定和读取布局。
    struct GeometryOrigin {
        std::string installation_candidate;
        std::optional<std::uint32_t> effective_changelist;
    };
    /**
     * @brief 模型几何及可用的外观、原生导出数据和来源收据。
     */
    struct SourceModel : SourceReceipt, GeometryOrigin {
        AssetRef asset;
        ModelGeometry model;
        std::optional<AppearanceData> appearance;
        /// @brief 当前 LOD 的原始字段已读取并核验，不代表图像或其他 LOD 已加载。
        bool native_fields_loaded = false;
        std::shared_ptr<const ModelPhysics> physics;
        std::optional<DataDiagnostic> physics_diagnostic;
    };
    /**
     * @brief 原生动画数据及其绑定来源与核验收据。
     */
    struct SourceAnimation : SourceReceipt {
        AssetRef asset;
        AnimationData data;
    };
    /**
     * @brief 骨架及提供方给出的参考姿态限制，不推断未验证的变形支持。
     */
    struct SourceSkeleton : SourceReceipt {
        AssetRef asset;
        SkeletonData skeleton;
        /// @note 原始绑定动画导出还核验模型所选 LOD 的变形限制，由提供方从原生数据投影。
        std::optional<DeformationRestriction> reference_pose_only;
    };
    /**
     * @brief 音频数据、原始引用及来源收据。
     */
    struct SourceAudio : SourceReceipt {
        AssetRef asset;
        AudioData data;
    };
    /**
     * @brief 场景几何、可用外观及原始来源核验收据。
     */
    struct SourceScene : SourceReceipt, GeometryOrigin {
        /// @brief 地形分块的无光照表面。按场景槽绑定，颜色是 sRGB，法线、粗糙度与遮蔽为线性 RGBA8。
        struct SurfaceTile {
            std::uint32_t slot = 0, edge = 0;
            std::vector<std::uint8_t> color, normal, roughness, occlusion;
        };
        std::vector<SurfaceTile> surface_tiles;
        /// @brief 提供方核验的地被放置序号及材质索引到覆盖图像表下标的映射。
        std::vector<std::uint32_t> ground_cover;
        std::map<std::uint32_t, std::uint32_t> coverage_images;
        AssetRef asset;
        SceneGeometry scene;
        std::optional<AppearanceData> appearance;
        /// @brief 地图使用场景的原始照明；组装物件可沿用普通预览灯组。
        bool map_scene = true;
        /// @brief 独立粒子活动目录的导航和绑定证据，不向离线归档保存目录导航状态。
        std::shared_ptr<const ParticlePreview> particle_preview;
    };
    /**
     * @brief 仅证明已发布 draw unit 覆盖的预览投影，不能作为完整模型 / 场景导出输入。
     * @note 预览投影只证明已发布绘制单元，不证明完整模型或场景；严格模型 / 导出入口使用独立类型，不能误收该替代值。
     */
    struct SourceGeometryPreview : SourceReceipt, GeometryOrigin {
        /// @brief 与已发布批次实际档的交集。只有同一块所有者才算免解码。
        struct MapOverlap {
            std::uint32_t common = 0, reused = 0, retired = 0;
            std::uint64_t reused_bytes = 0, retired_bytes = 0;
        };
        /// @brief 提供方私有的地图读取状态，仅随活动取景来源存活，不写入归档。
        struct MapState {
            virtual ~MapState() = default;
            /// @brief 对照仍存活的旧批次，不查询全局最近请求。
            virtual MapOverlap overlap(const MapState &) const {
                return {};
            }
        };
        std::shared_ptr<MapState> map_state;
        /// @brief 一次来源读取的分区、模型索引和基础档需求统计，字节为解码通道估算。
        struct MapReads {
            std::uint32_t partitions = 0, surface_partitions = 0, partition_hits = 0;
            /// @brief 主读取请求中实际查询的依赖目录页数及复用完整候选列表的次数。
            std::uint32_t dependency_pages = 0, dependency_hits = 0;
            std::uint32_t surfaces = 0, reused_surfaces = 0;
            std::uint32_t indexed = 0, measured = 0, unlocated = 0, missing = 0;
            std::uint32_t levels = 0, common_levels = 0;
            /// @brief 实际非空基础模型档、其中的替代档、免解码档与直接共享网格的档数。
            std::uint32_t actual_levels = 0, substitute_levels = 0, reused_levels = 0, shared_levels = 0;
            /// @brief 同一来源直接借用的表面和模型档通道与原生证据容量，不含场景索引。
            std::uint64_t shared_surface_bytes = 0, shared_model_bytes = 0;
            std::uint64_t bytes = 0, common_bytes = 0;
            /// @brief 独立新增块、其余场景自有几何容量及可暂持的整批模型成本估计，单位字节。
            std::uint64_t new_model_bytes = 0, local_geometry_bytes = 0, transfer_bytes = 0;
            /// @brief 已验证存活且参与本次选档的档数和实际容量，准入估计以字节计。
            std::uint32_t available_levels = 0;
            std::uint64_t available_bytes = 0, geometry_estimate = 0;
        } map_reads;
        AssetRef asset;
        SceneGeometry scene;
        std::optional<AppearanceData> appearance;
        GeometryCoverage coverage;
        std::optional<SkeletonData> skeleton;
        std::optional<std::uint32_t> selected_lod;
        std::shared_ptr<const ModelPhysics> physics;
        std::optional<DataDiagnostic> physics_diagnostic;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!scene.instances.empty() || !scene.model_instances.empty()) {
                if (!scene.validate(operation_failure)) {
                    return false;
                }
            } else if (!scene.meshes.empty()) {
                operation_failure =
                    diagnostics::Failure{"invalid_preview", "Preview meshes have no verified placements"};
                return false;
            }
            if (skeleton) {
                if (!skeleton->validate(operation_failure)) {
                    return false;
                }
            }
            std::vector<std::uint32_t> proofs(scene.meshes.size());
            for (const auto &mesh : scene.meshes) {
                if (mesh.skin) {
                    if (!skeleton || !skeleton->bind_pose_verified) {
                        operation_failure =
                            diagnostics::Failure{"invalid_preview", "Preview skin requires a verified bind skeleton"};
                        return false;
                    }
                    if (!mesh.skin->validate(mesh.positions.size(), skeleton->bones.size(), operation_failure)) {
                        return false;
                    }
                }
            }
            for (const auto &unit : coverage.units) {
                if (unit.asset != asset && std::ranges::find(dependencies, unit.asset) == dependencies.end()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_preview", "Preview unit has no verified source occurrence"};
                    return false;
                }
                if (unit.mesh) {
                    if (*unit.mesh >= scene.meshes.size() || unit.diagnostic || unit.capability != "geometry") {
                        operation_failure =
                            diagnostics::Failure{"invalid_preview", "Unavailable preview unit has a drawable mesh"};
                        return false;
                    }
                    const auto &mesh = scene.meshes[*unit.mesh];
                    if (unit.surface != mesh.surface_index || unit.material_slot != scene.meshes.slot(*unit.mesh) ||
                        ++proofs[*unit.mesh] != 1) {
                        operation_failure =
                            diagnostics::Failure{"invalid_preview", "Preview mesh source mapping is inconsistent"};
                        return false;
                    }
                }
            }
            if (std::ranges::any_of(proofs, [](auto count) {
                return count != 1;
            })) {
                operation_failure =
                    diagnostics::Failure{"invalid_preview", "Preview mesh has no unique source coverage proof"};
                return false;
            }
            return true;
        }
    };
    using GeometryPreviewSource = std::variant<std::shared_ptr<const SourceModel>,
        std::shared_ptr<const SourceScene>,
        std::shared_ptr<const SourceGeometryPreview>>;
    using GeometryPreviewOptions = std::variant<ModelReadOptions, SceneReadOptions>;
    /**
     * @brief 带完整来源收据的材质、外观和检查信息。
     */
    struct SourceMaterial : SourceReceipt {
        AssetRef asset;
        AppearanceData appearance;
        std::uint32_t material = 0;
        std::string inspection_json;
    };
    /**
     * @brief 提供方声明的原始文件及其来源身份和 lease。
     */
    struct SourceNative : SourceReceipt {
        AssetRef asset;
        std::vector<NativeFile> files;
    };
    /**
     * @brief 特定原生范围的文件内名称证据及读取器修订。
     */
    struct SourceNames : SourceReceipt {
        SourceIndexTimings timings;
        FileNameTarget target;
        std::string name_reader_revision;
        std::vector<OccurrenceName> names;
    };
    /**
     * @brief 一条显示文本、原始键与输入摘要及条目位置。
     */
    struct DisplayNameText {
        std::string text, key, input_sha256;
        std::filesystem::path source;
        std::uint64_t ordinal = 0;
        bool operator==(const DisplayNameText &) const = default;
    };
    /**
     * @brief 内部名称和各语言显示值 / 独立失败，不改变原始身份。
     */
    struct DisplayNames {
        std::string internal_name;
        std::optional<DisplayNameText> chinese, english;
        std::optional<DataDiagnostic> chinese_error, english_error;
        /// @brief 原始文本及来源证据；来源未声明语言时不归入已确认语言栏。
        std::vector<DisplayNameText> unbound;
        bool operator==(const DisplayNames &) const = default;
    };
    /**
     * @brief 显示名称读取目标的完整 AssetRef。
     */
    struct DisplayNameTarget {
        AssetRef asset;
    };
    /**
     * @brief 单条目显示名称和实际读取失败；复用失败仍保持失败状态。
     */
    struct OccurrenceDisplayNames {
        AssetRef asset;
        DisplayNames names;
        /// @note 批次独立保留逐目标失败，不丢弃其他目标；只有提供方可依据输入、成员及查找证明声明失败可稳定复用，复用失败仍是读取失败。
        std::optional<DataDiagnostic> read_error;
        bool reusable_failure = false;
        /// @brief 内部名已从本条目独立核验；翻译读取失败时仍可单独发布该展示事实，不标记翻译就绪。
        bool internal_name_verified = false;
        bool operator==(const OccurrenceDisplayNames &) const = default;
    };
    /**
     * @brief 明确域 / 键在某目录和类型集合中的查找证据。
     */
    struct DisplayNameLookup {
        std::filesystem::path directory;
        std::vector<std::string> type_ids;
        std::string domain, key;
        std::uint16_t bit_width = 0;
        std::vector<AssetRef> matches;
        /// @brief 发起本次查找的名称目标，空候选也可据此跟踪后续新增的语言条目。
        std::string owner_asset_id;
    };
    /**
     * @brief 批次显示名称结果及全部物理来源、查找和成员证明。
     */
    struct SourceDisplayNames {
        std::vector<OccurrenceDisplayNames> entries;
        std::vector<SourceReceipt> sources;
        std::vector<DisplayNameLookup> lookups;
        std::vector<SourcePathState> membership;
    };
    /**
     * @brief 一个串行来源工作可跨发布批次保留的提供方名称读取准备能力。
     * @note 单个串行来源工作可跨发布批次保留提供方准备。
     */
    /** @brief 名称读取的实际来源和已结算目标数；总量为本次有界读取批次。 */
    struct DisplayNameProgress {
        std::string phase;
        std::filesystem::path source;
        std::uint64_t completed = 0, total = 0;
    };
    using DisplayNameProgressSink = std::function<void(const DisplayNameProgress &)>;
    class ISourceDisplayNamesReader {
    public:
        virtual ~ISourceDisplayNamesReader() = default;
        /** @brief 借用本次同步工作进度；读取者串行使用，不保留任务或前端对象。 */
        virtual void set_progress(const DisplayNameProgressSink &) {}
        virtual bool read(std::span<const DisplayNameTarget>,
            SourceDisplayNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) = 0;
    };
    /**
     * @brief 提供方拥有的完整格式身份、修订和实际类型 / 编码能力声明。
     */
    struct SourceAdapterDescription {
        source::FormatIdentity identity;
        std::string adapter_revision, reader_revision;
        std::string discovery_scope = "adapter-sources";
        std::string name_reader_revision;
        /// @note 诊断目录扫描保留这些提供方类型的失败 / 未准备条目，逐条目可用性另外报告。
        std::vector<std::string> material_type_ids;
        /// @note 提供方声明哪些磁盘输入或嵌入对象承载资产条目；容器对象仍可经 objects() 查询。
        std::vector<std::string> asset_source_formats, asset_object_formats;
        std::vector<std::string> display_name_domains;
        std::string display_name_reader_revision;
        std::vector<std::string> localization_encodings;
        /// @brief 来源是否位于 asset_root 的递归子目录；由实际格式声明，不扩大其他读取器的输入范围。
        bool recursive_sources = false;
    };
    /**
     * @brief 原始来源读取的传输、补丁、目录或正文阶段。
     */
    enum class SourcePhase {
        transport,
        patch,
        directory,
        content
    };
    /**
     * @brief 当前来源阶段的 completed/total，计量方式由实际阶段定义。
     */
    struct SourceProgress {
        SourcePhase phase = SourcePhase::transport;
        std::uint64_t completed = 0, total = 0;
    };
    using SourceProgressSink = std::function<void(const SourceProgress &)>;
    /**
     * @brief 提供方拥有的同步原始读取合同，私有载荷仅在此解释；调用状态与输出业务值分开。
     */
    class ISourceAdapter {
    public:
        virtual ~ISourceAdapter() = default;
        /**
         * @brief 独立读取原始资产文件，输出含核验收据，不消费缩略图或预览副本。
         */
        virtual bool native_asset(const source::SourceContext &,
            const AssetRef &,
            SourceNative &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        virtual SourceAdapterDescription descriptor() const = 0;
        /**
         * @brief 返回是否识别候选路径的业务值；函数返回值表示检查调用状态。
         */
        virtual bool recognizes(
            const std::filesystem::path &, bool &operation_output, diagnostics::Failure &, std::stop_token) const {
            operation_output = true;
            return true;
        }
        virtual std::vector<SourceTypeCount> declared_types() const = 0;
        virtual std::vector<DomainDeclaration> domains() const = 0;
        virtual bool discover(const source::SourceContext &,
            SourceCandidates &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
        /// @note 检查清单保留未支持来源文件，作为待解释工作项。
        virtual bool audit_sources(const source::SourceContext &c,
            std::vector<SourceCandidate> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token s) const {
            SourceCandidates discovered;
            if (!discover(c, discovered, operation_failure, s)) {
                return false;
            }
            operation_output = std::move(discovered.candidates);
            return true;
        }
        virtual bool discover_types(const source::SourceContext &game,
            std::span<const std::string>,
            SourceCandidates &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) const {
            return discover(game, operation_output, operation_failure, stop);
        }
        virtual bool observe(const source::SourceContext &,
            const std::filesystem::path &,
            SourceCandidate &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
        virtual bool inspect(const source::SourceContext &,
            const std::filesystem::path &,
            SourceInspection &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            const SourceProgressSink &) const = 0;
        virtual bool audit(const source::SourceContext &,
            const std::filesystem::path &,
            const ParseAuditOptions &,
            SourceParseAudit &,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const {
            operation_failure =
                diagnostics::Failure{"unsupported_operation", "This provider has no basic parsing audit reader"};
            return false;
        }
        virtual bool index(const source::SourceContext &,
            const std::filesystem::path &,
            ISourceIndexSink &,
            SourceIndex &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const SourceProgressSink &) const = 0;
        virtual bool index_types(const source::SourceContext &,
            const std::filesystem::path &,
            std::span<const std::string>,
            ISourceIndexSink &,
            SourceIndex &,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const SourceProgressSink &) const {
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message("message.source.this_provider_has_no_filtered_source_index")};
            return false;
        }
        virtual bool file_names_needed(const FileNameTarget &) const = 0;
        virtual bool file_names(const source::SourceContext &,
            const FileNameTarget &,
            SourceNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
        virtual bool display_names(const source::SourceContext &,
            std::span<const DisplayNameTarget>,
            SourceDisplayNames &,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences * = nullptr) const {
            operation_failure = diagnostics::Failure{"unsupported_names",
                qcodex::localization::message("message.source.this_provider_has_no_localized_display_names")};
            return false;
        }
        virtual bool open_display_names(const source::SourceContext &,
            const AssetRef &,
            std::unique_ptr<ISourceDisplayNamesReader> &operation_output,
            diagnostics::Failure &) const {
            operation_output = std::move(std::unique_ptr<ISourceDisplayNamesReader>{});
            return true;
        }
        virtual bool localize(const source::SourceContext &,
            const std::filesystem::path &,
            SourceLocalization &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            const SourceProgressSink &,
            const LocalizationReadOptions & = {}) const = 0;
        virtual bool record_available(const AssetRef &) const = 0;
        /// @brief 是否声明独立的原生引用读取，不依赖模型、材质或动画执行准备。
        virtual bool references_available(const AssetRef &) const {
            return false;
        }
        /**
         * @brief 按冻结资产读取提供方声明的原生引用；配置资产无需冒充模型或完整导出正文。
         * @note 返回实际读取收据和有向图，未知字段及多来源候选保留真实诊断；发布由 Catalog 核验。
         */
        virtual bool references(const source::SourceContext &,
            const AssetRef &,
            SourceReceipt &,
            diagnostics::Failure &failure,
            std::stop_token,
            const catalog::IReferences *) const {
            failure = {"unsupported_references", "The provider has no native reference reader for this asset"};
            return false;
        }
        virtual bool record(const source::SourceContext &,
            const AssetRef &,
            SourceRecord &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences * = nullptr,
            bool include_body = false) const = 0;
        virtual bool record_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            std::shared_ptr<const SourceRecord> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references = nullptr,
            RecordProjection projection = RecordProjection::data,
            RecordBatch * = nullptr) const {
            if (projection == RecordProjection::particles || projection == RecordProjection::particle_dependencies) {
                operation_failure = {"unsupported_layout", "Particle inspection is unavailable for this format"};
                return false;
            }
            qcodex::asset::SourceRecord value_value;
            if (!record(installation,
                    ref,
                    value_value,
                    operation_failure,
                    stop,
                    references,
                    projection == RecordProjection::original)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceRecord>(std::move(value_value)));
            return true;
        }
        virtual bool text(const source::SourceContext &,
            const AssetRef &,
            SourceText &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
        virtual bool image_available(const AssetRef &) const = 0;
        virtual bool image(const source::SourceContext &,
            const AssetRef &,
            const ImageReadOptions &,
            SourceImage &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        /** @brief 打开物理来源材质普查批次；默认明确报告不支持，不退回完整预览。 */
        virtual bool open_model_materials(const source::SourceContext &,
            const AssetRef &,
            std::unique_ptr<IModelMaterialsReader> &,
            diagnostics::Failure &failure,
            std::stop_token,
            const catalog::IReferences *) const {
            failure = {"unsupported_material_source", "The provider has no native model material census"};
            return false;
        }
        virtual bool model_available(const AssetRef &) const = 0;
        virtual bool model(const source::SourceContext &,
            const AssetRef &,
            const ModelReadOptions &,
            SourceModel &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        virtual bool animation_available(const AssetRef &) const = 0;
        virtual bool animation(const source::SourceContext &,
            const AssetRef &,
            const AnimationReadOptions &,
            SourceAnimation &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        virtual bool skeleton(const source::SourceContext &,
            const AssetRef &,
            SourceSkeleton &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        virtual bool audio_available(const AssetRef &) const = 0;
        virtual bool audio(const source::SourceContext &,
            const AssetRef &,
            SourceAudio &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences * = nullptr,
            const AudioReadOptions & = {}) const = 0;
        virtual bool scene_available(const AssetRef &) const = 0;
        virtual bool scene(const source::SourceContext &,
            const AssetRef &,
            const SceneReadOptions &,
            SourceScene &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        virtual bool geometry_preview(const source::SourceContext &context,
            const AssetRef &ref,
            const GeometryPreviewOptions &options,
            GeometryPreviewSource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            if (const auto *model = std::get_if<ModelReadOptions>(&options)) {
                std::shared_ptr<const qcodex::asset::SourceModel> value_value;
                if (!model_shared(context, ref, *model, value_value, operation_failure, stop, references)) {
                    return false;
                }
                operation_output = std::move(GeometryPreviewSource{std::move(value_value)});
                return true;
            }
            std::shared_ptr<const qcodex::asset::SourceScene> value_value;
            if (!scene_shared(context,
                    ref,
                    std::get<SceneReadOptions>(options),
                    value_value,
                    operation_failure,
                    stop,
                    references)) {
                return false;
            }
            operation_output = std::move(GeometryPreviewSource{std::move(value_value)});
            return true;
        }
        virtual bool material_available(const AssetRef &) const = 0;
        virtual bool material(const source::SourceContext &,
            const AssetRef &,
            const MaterialReadOptions &,
            SourceMaterial &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        /// @note 读取器发布不可变结果，提供方可在此复用已解码来源。
        virtual bool image_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            const ImageReadOptions &options,
            std::shared_ptr<const SourceImage> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            qcodex::asset::SourceImage value_value;
            if (!image(installation, ref, options, value_value, operation_failure, stop, references)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceImage>(std::move(value_value)));
            return true;
        }
        virtual bool model_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            const ModelReadOptions &options,
            std::shared_ptr<const SourceModel> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            qcodex::asset::SourceModel value_value;
            if (!model(installation, ref, options, value_value, operation_failure, stop, references)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceModel>(std::move(value_value)));
            return true;
        }
        virtual bool animation_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            const AnimationReadOptions &options,
            std::shared_ptr<const SourceAnimation> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            qcodex::asset::SourceAnimation value_value;
            if (!animation(installation, ref, options, value_value, operation_failure, stop, references)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceAnimation>(std::move(value_value)));
            return true;
        }
        virtual bool audio_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            std::shared_ptr<const SourceAudio> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references = nullptr,
            const AudioReadOptions &options = {}) const {
            qcodex::asset::SourceAudio value_value;
            if (!audio(installation, ref, value_value, operation_failure, stop, references, options)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceAudio>(std::move(value_value)));
            return true;
        }
        virtual bool scene_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            const SceneReadOptions &options,
            std::shared_ptr<const SourceScene> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            qcodex::asset::SourceScene value_value;
            if (!scene(installation, ref, options, value_value, operation_failure, stop, references)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceScene>(std::move(value_value)));
            return true;
        }
        virtual bool material_shared(const source::SourceContext &installation,
            const AssetRef &ref,
            const MaterialReadOptions &options,
            std::shared_ptr<const SourceMaterial> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const catalog::IReferences *references) const {
            qcodex::asset::SourceMaterial value_value;
            if (!material(installation, ref, options, value_value, operation_failure, stop, references)) {
                return false;
            }
            operation_output = std::move(std::make_shared<const SourceMaterial>(std::move(value_value)));
            return true;
        }
        virtual bool material_image(const source::SourceContext &,
            const SourceReceipt &,
            const MaterialImage &,
            std::uint32_t,
            const ImageReadOptions &,
            SourceMaterialImage &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const = 0;
        /**
         * @brief 经提供方重新准备覆盖后的材质来源输入，不只修改 GPU 打包参数。
         */
        virtual bool material_preview(const SourceReceipt &,
            const AppearanceData &,
            std::uint32_t index,
            const material::InstanceDesc &,
            MaterialPreviewPurpose purpose,
            MeshView,
            const SceneGeometry *,
            MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
    };
} // namespace qcodex::asset
