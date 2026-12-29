#pragma once
namespace qcodex::database {
    class AssetRepository;
}
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/cache/contracts.hpp>
#include "source_input.hpp"
#include "zone/defaults.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <deque>

namespace qcodex::asset_readers::ff25::native::fastfile {
    struct LoadedZone {
        asset::SourceReceipt source;
        std::shared_ptr<const zone::Session> session;
        std::shared_ptr<const Bytes> native_body;
        asset::SourceIndexTimings timings;
        /// @brief 嵌入对象的真实区域身份；同一容器内不同对象不等同于一个来源会话。
        std::optional<EmbeddedRegion> region;
        std::shared_ptr<const std::vector<iw_fastfile::Blocks::BlockOrigin>> native_prefix_blocks;
        bool native_body_delta = false;
    };
    /** @brief 文件名称提取的原生证据；仅持有文本及来源收据，不保留模型 arena。 */
    struct ModelName {
        std::size_t ordinal = 0;
        std::uint32_t type_hash = 0;
        std::uint64_t key = 0;
        std::string name;
    };
    /** @brief 已完成字段提取的文件模型名称及完整目录槽数；不声明模型载荷全部解析。 */
    struct ModelNames {
        asset::SourceReceipt source;
        asset::SourceIndexTimings timings;
        std::size_t declared_slots = 0;
        std::vector<ModelName> names;
    };
    /** @brief 已核验的模式/流式文件声明；只拥有文本、发生项身份与实际输入租约。 */
    struct SourceRequestFields {
        /// @brief 随拥有型字段存活的成本；先声明以在字段缓冲销毁后结清。
        memory::Lease memory;
        asset::SourceReceipt source;
        std::vector<zone::SourceRequestField> records;
        std::shared_ptr<const asset::ISourceLease> lease;
        /// @brief 真正进入一次原有 available 有序准备时为真，不代表独立字段已准备完整池。
        bool ordered = false;
    };
    class PackageLoader;
    struct PackageRequestState;
    struct CatalogCandidates;
    class PackageInputs;
    /// @brief 顺序复核同一批分区共用的包输入。去重范围仅限单次调用，保留首错。
    bool verify_partition_inputs(
        std::span<const std::shared_ptr<const asset::ISourceLease>> leases, diagnostics::Failure &failure);
    class PackageGraph;
    class PackageReuse;
    struct PreparedPackage;
    class NativePreparations;
    /**
     * @brief 一次同步内容读取的冻结目录借用；只在本对象存活时解析新的外部资产引用。
     * @note 读取图只弱引用请求。已读取的来源和租约由图拥有，不把 IReferences 借用放进共享缓存。
     * 地图预览在冻结目录中按类型和原生键选择外部定义，其他读取沿用原生来源策略。
     */
    class PackageRequest final {
    public:
        /// @brief 同键外部来源的选择策略；地图普通依赖可复用不同 FF 中的同键定义。
        enum class DependencySelection {
            unique,
            equal_values,
            map_catalog,
            /// @brief 组装只需证明首个注册模型或唯一外部发生项可见。
            assembly
        };

        PackageRequest(const PackageLoader &,
            const source::SourceContext &,
            const catalog::IReferences *,
            std::stop_token,
            asset::GeometryReadProgressSink = {},
            DependencySelection = DependencySelection::unique);
        /** @brief 在本会话固定的目录、来源及取消上下文中读取；dependencies 仅选择前置加载策略。 */
        bool open(const std::filesystem::path &,
            zone::Scope,
            bool dependencies,
            std::shared_ptr<const PackageGraph> &,
            diagnostics::Failure &,
            const asset::SourceProgressSink & = {},
            std::optional<EmbeddedRegion> = {},
            PackageReuse * = nullptr,
            std::vector<asset::SourceReceipt> * = nullptr);
        /** @brief 复用同一物理修订与区域的图像记录。地图可批量读取独立内联图像，有池依赖时回退有序解析。
         * @note 图像数据使用已绑定的原生字段。本请求保留范围，调用方仍逐发生项核验原生键。
         */
        bool open_image_records(const asset::AssetRef &,
            std::size_t ordinal,
            std::optional<EmbeddedRegion>,
            std::shared_ptr<const PackageGraph> &,
            diagnostics::Failure &);
        /** @brief 为已准备的不可变原生会话创建本请求专用图；不修改共享缓存中的引用上下文。 */
        bool bind(const PackageGraph &, std::shared_ptr<const PackageGraph> &, diagnostics::Failure &);
        /** @brief 在下一种读取策略开始前释放本请求保留的已读图，继续使用同一冻结目录和可见范围。
         * @note 同步释放本请求的持有项。调用前应完成当前策略的原生视图访问，拥有型结果及其来源租约仍有效。
         */
        void release_read_graphs() noexcept;
        /** @brief 当前读取未替换已使用的来源可见范围，且未切换到含原正文的捕获方式。 */
        bool stable_dependency_resolution() const noexcept;
        /// @brief 在核对地图根发生项后固定本请求的场景来源，供模型依赖按需建立可见范围。
        void set_map_root(const LoadedZone &);
        /// @brief 主请求精确目录查询页数与完整候选命中次数。
        void report_queries(std::uint32_t &pages, std::uint32_t &hits) const;
        ~PackageRequest();
        PackageRequest(const PackageRequest &) = delete;
        PackageRequest &operator=(const PackageRequest &) = delete;

    private:
        friend class PackageLoader;
        std::shared_ptr<PackageRequestState> state;
    };
    class PackageGraph final : public asset::ISourceLease {
    public:
        PackageGraph(
            LoadedZone primary, std::vector<LoadedZone> providers, std::shared_ptr<const asset::ISourceLease> inputs);
        bool verify(diagnostics::Failure &operation_failure) const override;
        /** @brief 核验当前分区的独有输入，批内仅共享首次核验通过的冻结请求清单。
         * @note 调用方持有清单并在同步消费结束、发布前重新核验；普通物理来源仍逐项检查。
         */
        bool verify_partition(
            std::vector<std::shared_ptr<const asset::ISourceLease>> &visibility, diagnostics::Failure &failure) const;
        /// @brief 仅在性能记录期间按会话及稀疏正文身份去重统计当前图和请求的持有量。
        void measure_owners() const;
        /** @brief 在模型测界或几何准备前记录原有借用范围。仅在该图存活且本阶段视图均退出后调用一次。
         * @note 仅回收本轮临时解析，已消费来源租约和组件仍随场景发布。 */
        std::function<void(asset::SourceReceipt &)> model_read_checkpoint() const;
        /// @brief 借用本批来源的 CPU 预算，供装配结果沿用同一记账域。
        const std::shared_ptr<memory::Budget> &memory_budget() const {
            return cpu;
        }
        /** @brief 已绑定的有序包修订，含原生布局、物理输入、区域、目录视图和缓存代次。
         * @note 仅供当前请求复用不含原生视图的派生索引。未绑定时不跨请求复用。
         */
        struct IndexSource {
            std::weak_ptr<cache::ICache> cache;
            std::string revision, scope;
            std::uint64_t epoch = 0;
        };
        const IndexSource &index_source() const {
            return derived_index;
        }
        /// @brief 选档后切换到视图间共享的有序目录候选。修订变化时返回新的空索引。
        bool use_map_candidates(std::shared_ptr<CatalogCandidates> &index, diagnostics::Failure &) const;
        /// @brief 仅冻结当前已消费的输入租约，不持有图和会话。
        std::shared_ptr<const asset::ISourceLease> freeze_inputs() const;
        /// @brief 派生数据命中后将原始来源重新纳入发布核验。
        void include_inputs(const std::shared_ptr<const asset::ISourceLease> &) const;
        // Decoded roster values need input observations, not the native arena.
        std::shared_ptr<const asset::ISourceLease> source_lease() const;
        /** @brief 加载有序原记录时，是否实际查询过外部结构头，包括未解析的查询。 */
        bool consulted_structure_headers() const noexcept {
            return structure_headers_consulted;
        }
        const std::deque<LoadedZone> &zones() const {
            return loaded_zones;
        }
        /// @brief 返回主来源会话使用的冻结布局。
        const ModelLayouts &model_layouts() const {
            return *native_zones.front().session->wire_body().model_layouts;
        }
        /// @brief 借用原生视图所属会话的布局，失败时报告来源无效。
        const ModelLayouts *model_layouts(
            zone::View, diagnostics::Failure &, std::uint32_t *changelist = nullptr) const;
        bool origin(zone::View, const LoadedZone *&operation_output, diagnostics::Failure &operation_failure) const;
        bool bytes(zone::View, ByteSpan &operation_output, diagnostics::Failure &operation_failure) const;
        bool subview(zone::View,
            std::size_t,
            std::size_t,
            zone::View &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool resolve(zone::View,
            std::size_t,
            std::optional<zone::View> &operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @brief 同键名称引用的实际消费范围。
        enum class NameReference {
            regular,
            material_image,
            operator_model,
            /// @brief 缺口后的模型依赖不允许复用按目录首项选出的提供者。
            verified_miss,
            /// @brief 逐值比较模型时核验传递依赖，不能复用普通材质首项。
            model_input
        };
        /// @brief 按原生类型和键读取注册资产，并按已声明的消费范围核验重复发生项。
        bool assets_by_name(std::uint32_t,
            std::uint64_t,
            std::optional<zone::View> &operation_output,
            diagnostics::Failure &operation_failure,
            NameReference use = NameReference::regular) const;
        /** @brief 返回本图已验证的完整外部引用；多个不同目录发生项不能任选其一。 */
        bool asset_reference(zone::View, std::optional<asset::AssetRef> &, diagnostics::Failure &) const;
        /** @brief 返回完整值等价组去重后的完整来源引用；普通拥有型值不借用 IReferences，供依赖发布与准备命中复核，不改变字段代表。 */
        std::vector<asset::AssetRef> equivalent_dependencies() const;
        /// @brief 只追加当前组装键实际使用的请求声明，不引入同批次其他角色的依赖。
        void append_selection_dependencies(std::uint32_t kind, std::uint64_t key, std::vector<asset::AssetRef> &) const;
        /** @brief 将已核验的各物理等值候选追加到发布依赖，按完整发生项去重。 */
        void append_equivalent_dependencies(std::vector<asset::AssetRef> &) const;
        /** @brief 按文件字段声明的完整脚本哈希恢复文本；码域候选须通过原生 XXH3 身份核验。 */
        bool script_string(const LoadedZone &, std::uint64_t, std::string &, diagnostics::Failure &) const;
        /** @brief Character61 的模型脚本字段可由 XModel 原生名称独立证明。
         * @note 只接受完整脚本身份和模型注册键均匹配的原文字节，绑定仍须单独核验可见性。
         */
        bool character_model_text(const LoadedZone &, std::uint64_t, std::string &, diagnostics::Failure &) const;
        /** @brief 只在本图一次测界窗口内借用冻结目录，预读时不打开外包或发布绑定。
         * @note finish 后仍按实际消费时的选择与完整引用比较，未覆盖项走单项复核。
         */
        class ReferenceBatch {
        public:
            explicit ReferenceBatch(const PackageGraph &graph);
            void finish();

        private:
            friend struct PackageRequestState;
            friend class PackageGraph;
            const PackageGraph &graph;
            /// @brief 仅到 finish 为止借用本图稳定区域，正式读取仍按原始来源选择。
            struct Pending {
                const LoadedZone *origin;
                std::uint32_t kind;
                std::uint64_t key;
                NameReference use;
            };
            std::vector<Pending> pending;
            enum class Phase {
                collect,
                select,
                consume
            };
            Phase phase = Phase::collect;
            std::vector<asset::AssetRef> expected;
            std::map<std::tuple<std::filesystem::path, std::uint32_t, std::uint64_t>,
                std::shared_ptr<const std::vector<asset::AssetRef>>>
                pages;
        };
        /** @brief 读取原生资产槽；材质图像可按原生键从加载链或冻结来源取得完整注册的图像。 */
        bool asset_field(zone::View,
            std::size_t,
            std::uint32_t,
            std::optional<zone::View> &operation_output,
            diagnostics::Failure &operation_failure,
            bool material_image = false,
            NameReference use = NameReference::regular,
            ReferenceBatch *batch = nullptr) const;

    private:
        friend class PackageLoader;
        friend class PackageRequest;
        friend struct PackageRequestState;
        friend struct PreparedPackage;
        const std::deque<LoadedZone> &native_chain(zone::View) const;
        bool external_asset(std::uint32_t,
            std::uint64_t,
            std::optional<zone::View> &,
            diagnostics::Failure &,
            const LoadedZone * = nullptr,
            bool material_image = false,
            NameReference use = NameReference::regular,
            ReferenceBatch *batch = nullptr) const;
        bool append(const PackageGraph &, diagnostics::Failure &) const;
        bool registered_target(zone::View, zone::View &operation_output, diagnostics::Failure &operation_failure) const;
        std::deque<LoadedZone> native_zones;
        IndexSource derived_index;
        mutable std::deque<LoadedZone> loaded_zones;
        mutable std::vector<std::deque<LoadedZone>> dependency_chains;
        struct ResolvedAsset {
            /// @brief 分区子图继承已冻结的引用，只有索引和本图解析结果按请求保存。
            std::shared_ptr<const asset::AssetRef> reference;
            zone::View target;
        };
        using ResolutionKey = std::tuple<std::uint64_t, std::uint32_t, std::uint64_t, NameReference>;
        mutable std::map<ResolutionKey, ResolvedAsset> resolved_assets;
        std::weak_ptr<PackageRequestState> request;
        std::shared_ptr<PackageInputs> inputs;
        std::shared_ptr<memory::Budget> cpu;
        mutable memory::Lease dependency_metadata;
        bool structure_headers_consulted = false;
    };
    /** @brief 一次来源批次的读取复用；arena 仍弱引用，仅强持有最近一个不可变物理输入。
     * @note 输入拥有者沿用已有内存登记，每次命中复核 lease；不保存冻结目录或请求取消上下文。
     */
    class InputStamp;
    class PackageReuse final {
    public:
        struct Statistics {
            std::uint64_t loaded = 0, reused = 0;
            asset::SourceIndexTimings timings;
        };
        const Statistics &statistics() const {
            return reuse_statistics;
        }

    private:
        friend class PackageLoader;
        struct Entry {
            asset::SourceReceipt source;
            std::weak_ptr<const zone::Session> session;
        };
        std::map<std::string, Entry> zones;
        /// @brief 同一读取批次固定的物理输入；批次所有者发布前仍须核验图的组合 lease。
        std::map<std::string, std::shared_ptr<const InputStamp>> inputs;
        std::string prepared_input_key;
        std::shared_ptr<const RangedSource> ranged_input;
        std::shared_ptr<const SourceInput> complete_input;
        Statistics reuse_statistics;
    };
    /** @brief 统一来源读取入口；缓存只读会话，带冻结目录的请求独占其按需扩展的引用图。 */
    class PackageLoader final {
    public:
        PackageLoader(std::shared_ptr<cache::ICache> cache,
            std::shared_ptr<const ModelLayouts> layouts,
            database::AssetRepository *request_cache = {});
        const std::shared_ptr<const ModelLayouts> &model_configuration() const {
            return model_layouts;
        }
        /// @brief 返回安装来源绑定的布局。其共享所有权覆盖原生读取和读取结果的寿命。
        std::shared_ptr<const ModelLayouts> model_configuration(const source::SourceContext &) const;
        /** @brief 借用本读取器的同步构建协调器；用于相同来源的本地化表加载。 */
        ReadBuilds &read_builds() const {
            return builds;
        }
        const SourceInputLoader &inputs() const {
            return source_inputs;
        }
        /// @brief 单次可见性解析的待提交声明。批次不持有数据库连接或事务。
        struct RequestBatch {
            std::vector<std::pair<std::string, std::string>> records;
            std::vector<asset::SourceReceipt> receipts;
            std::size_t bytes = 0;
        };
        void flush_requests(RequestBatch &, std::stop_token) const;
        /** @brief 从已固定输入读取全部来源请求字段，可复用逐发生项核验的独立字段缓存。 */
        bool open_source_requests(const source::SourceContext &,
            std::shared_ptr<const RangedSource>,
            RequestBatch &,
            SourceRequestFields &,
            diagnostics::Failure &,
            std::stop_token) const;
        /** @brief 仅为分区读头构造尚未核验的依赖图。物理输入仍逐项核验，不发布缓存。
         * @warning 调用者须在读头后核验完整图，包括读头失败时的来源首错。
         */
        bool prepare_partition(const source::SourceContext &,
            const std::filesystem::path &,
            const PackageGraph &,
            zone::Scope,
            std::shared_ptr<const PackageGraph> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /// @brief 直接使用本次建库或名称补齐已核验的目录；仅有差量正文时再读取完整输入。
        bool open_names(const source::SourceContext &,
            const std::shared_ptr<const RangedSource> &,
            ModelNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            bool prepare_assembly = false) const;
        bool open(const source::SourceContext &,
            const std::filesystem::path &,
            zone::Scope,
            bool dependencies,
            std::shared_ptr<const PackageGraph> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const asset::SourceProgressSink &progress = {},
            std::optional<EmbeddedRegion> region = {},
            PackageReuse *reuse = nullptr,
            std::vector<asset::SourceReceipt> *observed = nullptr) const;

    private:
        friend class PackageRequest;
        friend class PackageGraph;
        void retire(std::map<std::string, std::shared_ptr<const PackageGraph>>) const noexcept;
        bool read(const source::SourceContext &,
            const std::filesystem::path &,
            zone::Scope,
            bool dependencies,
            std::shared_ptr<const PackageGraph> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const asset::SourceProgressSink &progress,
            std::optional<EmbeddedRegion> region,
            PackageReuse *reuse,
            std::vector<asset::SourceReceipt> *observed,
            PackageRequest *request,
            bool share_native_preparation = true) const;

        mutable ReadBuilds builds;
        SourceInputLoader source_inputs;
        std::shared_ptr<const ModelLayouts> model_layouts;
        zone::DefaultsLoader defaults;
        std::shared_ptr<cache::ICache> cache;
        /// @brief 借用宿主数据库的资产仓库，空指针表示不持久化原生解析结果。
        database::AssetRepository *request_cache;
        /// @brief 按完整来源修订复用不可变原生准备，异步结清已退出请求的原生拥有者。
        std::shared_ptr<NativePreparations> preparations;
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile
