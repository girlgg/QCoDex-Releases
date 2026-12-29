#pragma once
#include <qcodex/delegates/event.hpp>
#include <qcodex/database/maintenance.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/names/exchange.hpp>
#include <memory>
#include <map>
#include <set>
#include <atomic>
#include <functional>
namespace qcodex::names {
    class DictionaryService;
}
namespace qcodex::database {
    class Database;
    class ReferenceRepository;
    struct DefinitionInputs;
}
namespace qcodex::sources {
    class ResourceService;
}

namespace qcodex::catalog {
    /// @brief 为与目录完整匹配的物理成员查找已有来源修订，允许旧目录继续使用原资产绑定。
    bool retained_source_revision(const database::Database &,
        const source::FormatIdentity &,
        std::string_view adapter,
        std::string_view reader,
        std::span<const source::ObservedFile>,
        std::stop_token,
        std::optional<std::string> &,
        diagnostics::Failure &);

    /** @brief 成功提交后的来源批次事实；同步通知，仅在回调期间借用，不表示全部业务索引已就绪。 */
    struct IndexCommit {
        std::filesystem::path path;
        std::string catalog_id, source_id, revision;
        std::vector<std::string> type_ids;
        std::uint64_t entries = 0;
        /// @brief 本次提交实际失效的定义 / 名称来源，供应用按依赖补齐后续处理。
        std::vector<std::filesystem::path> affected_sources;
    };
    /** @brief 成功提交的名称批次；名称只改变显示，资产身份和已打开资源保持独立。 */
    struct NamesCommit {
        std::filesystem::path path;
        std::string revision;
        std::uint64_t changed = 0;
    };
    struct CatalogState;
    /**
     * @brief 名称读取与发布报告；计数字段说明实际成果，所有 *_ms 字段单位为毫秒。
     */
    struct DisplayNameRefresh {
        /// @brief 互斥的唯一目标结果；完成数为 read + reused + failed。
        std::uint64_t read = 0, reused = 0, failed = 0;
        /// @brief unavailable 是成功读取或复用中没有中英文译名的子集，不另加入完成数。
        std::uint64_t unavailable = 0;
        /// @brief 来源组调用失败数；不与逐目标 failed 相加。
        std::uint64_t source_failures = 0;
        bool changed = false, cancelled = false;
        localization::Text error;
        std::string diagnostic;
        double total_ms = 0, check_ms = 0, read_ms = 0, publish_ms = 0, wait_ms = 0;
    };
    /**
     * @brief 固定目录代次与名称视图的读取会话，供一致查询和导出规划使用。
     * @note 会话拥有只读事务与不可变名称缓存快照，不可并发调用同一会话；Sources 必须覆盖会话寿命。移动转移会话所有权；规划引用不替代执行时的原始来源重读和 lease 核验。
     */
    class ReadSession final : public catalog::IReferences {
    public:
        /// @brief 当前只读会话绑定的安装根，路径由目录版本确定。
        const std::filesystem::path &installation_root() const;
        /** @brief 冻结目录内容、词库及编码配置的定义读取修订；不随名称或引用图写入改变。 */
        bool definition_revision(std::string &, database::DefinitionInputs &, diagnostics::Failure &) const;
        /** @brief 原生关系修订只依赖目录及读取配置，词库切换不使原始关系失效。 */
        bool native_definition_revision(std::string &, database::DefinitionInputs &, diagnostics::Failure &) const;
        /// @brief 返回与当前固定目录查询一致的词库快照身份。
        bool dictionary_state(names::SnapshotState &, diagnostics::Failure &) const;
        bool reference_revision(std::string &, diagnostics::Failure &) const override;
        bool reference_window(const std::filesystem::path &directory,
            std::string_view type,
            std::string_view domain,
            std::span<const ReferenceKey> keys,
            std::uint32_t limit,
            std::vector<std::vector<asset::AssetRef>> &rows,
            diagnostics::Failure &failure) const override;
        ReadSession();
        ~ReadSession() override;
        ReadSession(ReadSession &&) noexcept;
        ReadSession &operator=(ReadSession &&) noexcept;
        bool query(
            catalog::CatalogPage &, diagnostics::Failure &, const catalog::CatalogQuery &request = {}) const override;
        bool sources(
            catalog::CatalogSources &, diagnostics::Failure &, const catalog::CatalogSourceQuery &request = {}) const;
        /** @brief 独立读取来源状态列表；不随资产分页重复返回。 */
        bool source_status(std::vector<CatalogSource> &, diagnostics::Failure &) const;
        bool match_direct_names(const std::filesystem::path &directory,
            std::string_view type,
            std::uint64_t (*hash_name)(std::string_view),
            std::uint64_t key,
            std::vector<std::string> &ids,
            diagnostics::Failure &failure) const override;
        /// @brief 在本次目录和词库快照内批量解析显示标签，只更新传入的资产 ID 对应的名称。
        bool asset_labels(std::map<std::string, std::string> &, diagnostics::Failure &) const;
        bool reference(std::string_view id, asset::AssetRef &, diagnostics::Failure &) const override;
        bool verify_references(std::span<const asset::AssetRef>, diagnostics::Failure &) const override;
        bool asset(std::string_view id, catalog::CatalogEntry &, diagnostics::Failure &) const override;

    private:
        friend class Service;
        bool definition_revision(
            std::string &, database::DefinitionInputs &, diagnostics::Failure &, bool with_dictionary) const;
        bool reference_batch(std::span<const asset::AssetRef>,
            std::map<std::string, std::pair<asset::AssetRef, std::uint64_t>> &,
            diagnostics::Failure &) const;
        bool locate(std::string_view,
            CatalogEntry &,
            std::uint64_t &file,
            diagnostics::Failure &,
            bool references_only = false) const;
        struct Impl;
        explicit ReadSession(std::unique_ptr<Impl>);
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 普通目录刷新请求，包含来源、选定文件与发布进度回调。
     */
    struct RefreshRequest {
        source::SourceContext source;
        SourceSelection sources;
        bool force_reindex = false;
        bool refresh_names = false;
        catalog::CatalogProgressSink publications;
        /// @brief 显式预处理完整组装及地图关系；基础刷新只补齐名称。
        bool refresh_definitions = false;
        /// @brief 只允许使用当前操作新发现的安装清单。
        bool fresh_discovery = false;
    };
    /**
     * @brief 普通名称索引请求，包含重试失败项策略与进度回调。
     */
    struct NameIndexRequest {
        source::SourceContext source;
        bool retry_failed = false;
        catalog::CatalogProgressSink progress;
        std::optional<std::vector<std::filesystem::path>> discovered_sources;
    };
    /** @brief 下一项来源准备的准入状态；blocked 表示先消费在途成果再重试。 */
    enum class PreparationNext {
        ready,
        blocked,
        done
    };
    /** @brief 一项普通来源处理及其串行消费回调；字节额度随真实输入持有。
     * @note prepare 只修改本项私有输入。complete 在调用线程串行执行；more_ready 表示还有已完成项可立即消费。
     */
    struct SourcePreparation {
        std::uint64_t bytes = 0;
        std::function<void(std::stop_token)> prepare;
        std::function<void(const std::optional<diagnostics::Failure> &, bool more_ready)> complete;
    };
    /** @brief 来源准备流水的普通函数合同；调用者选择逐项或有界并行执行。
     * @note next、complete、retained_bytes 与 safe_point 在同一调用线程串行执行；函数返回前必须结清所有已准入项。
     */
    struct SourcePreparations {
        std::uint64_t byte_limit = 0;
        std::function<PreparationNext(std::uint64_t available_bytes, SourcePreparation &)> next;
        std::function<std::uint64_t()> retained_bytes;
        std::function<bool()> safe_point;
    };
    /** @brief 在普通目录调用与应用异步入口之间调度一组来源工作。 */
    using RunSourcePreparations =
        std::function<bool(const SourcePreparations &, diagnostics::Failure &, std::stop_token)>;
    /** @brief 刷新调用者提供的来源处理策略与普通进度 / 安全点；空策略逐项直接处理。 */
    struct RefreshExecution {
        RunSourcePreparations prepare_sources;
        /// @brief 本次资产行已稳定，允许独立显示名称与目录收尾、文件名称并行；不在写锁内回调。
        std::function<void(const source::SourceContext &)> directory_committed;
        CatalogProgressSink progress;
        std::function<bool()> safe_point;
    };
    /**
     * @brief 组织目录、名称、引用与来源读取；普通调用直接执行，持久化统一经 Database。
     */
    class Service final {
    public:
        /// @brief 借用与本目录共用连接池的引用仓库。
        const database::ReferenceRepository &relations() const;
        Service(database::Database &,
            std::filesystem::path staging,
            const sources::ResourceService &,
            const assets::SourceService &,
            const names::DictionaryService &,
            std::shared_ptr<cache::ICache>);
        /// @brief 共享 CPU 资源成本账本；显存策略由渲染装配单独消费。
        std::shared_ptr<memory::Budget> memory_budget() const {
            return memory->budget();
        }
        bool initialize(diagnostics::Failure &);
        /**
         * @brief 检查名称读取能力；bool 输出为能力值，函数返回值为检查状态。
         */
        bool display_names_available(const source::SourceContext &,
            std::string_view domain,
            bool &operation_output,
            diagnostics::Failure &operation_failure) const;
        /** @brief 分出待读取目标并报告复用结果；复用的读取失败仍计入 reused.failed。
         * @note 数据库就绪标记只代表成功；可复用失败保留完整诊断，随进程内名称视图失效。
         */
        /** @brief 一次核对名称修订与组装覆盖，返回待补齐来源及缺失投影的根身份。
         * @note 来源及依赖变更已由目录刷新失效；指定空范围返回空集合。
         */
        bool pending_display_name_sources(const source::SourceContext &,
            std::span<const std::string> types,
            std::span<const std::string> browser_types,
            std::set<std::string> &missing_roots,
            const SourceSelection &,
            std::vector<std::filesystem::path> &,
            diagnostics::Failure &,
            std::stop_token = {}) const;
        bool pending_display_names(const source::SourceContext &,
            std::span<const asset::DisplayNameTarget>,
            std::vector<asset::DisplayNameTarget> &operation_output,
            DisplayNameRefresh &reused,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            bool retry_failed = false,
            database::DefinitionInputs *checked_inputs = nullptr) const;
        /** @brief 刷新一个名称批次；词库换版时丢弃旧结果，以最新快照重读。
         * @param[in,out] reader 可借用同一来源的预备读取器，重试时重新绑定冻结目录。
         */
        bool refresh_display_names(const source::SourceContext &,
            std::span<const asset::DisplayNameTarget>,
            DisplayNameRefresh &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            bool reuse = true,
            const catalog::CatalogProgressSink &progress = {},
            bool retry_failed = false,
            asset::ISourceDisplayNamesReader *reader = nullptr) const;
        /** @brief 核验并发布名称；read_inputs 借用实际读取时的冻结目录及词库证明，变化则拒绝旧结果。 */
        bool publish_display_names(const source::SourceContext &,
            const asset::SourceDisplayNames &,
            bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const CatalogProgressSink &progress = {},
            const database::DefinitionInputs *read_inputs = nullptr) const;
        bool compact(const source::SourceContext &,
            database::Maintenance &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        const asset::DomainDeclaration *domain(const source::SourceContext &, std::string_view type_id) const;
        /** @brief 观察实际完成的来源事务提交；回调在刷新调用线程同步执行。 */
        delegates::SubscriptionView<void(const IndexCommit &)> index_committed() const {
            return index_commit.Subscriptions();
        }
        delegates::SubscriptionView<void(const NamesCommit &)> names_committed() const {
            return names_commit.Subscriptions();
        }
        /** @brief 同步完成目录与请求的名称刷新；报告保留取消或失败前实际已提交的成果。 */
        catalog::CatalogRefresh refresh(
            RefreshRequest, const RefreshExecution &execution = {}, std::stop_token stop = {}) const;
        bool query(const source::SourceContext &,
            catalog::CatalogPage &,
            diagnostics::Failure &,
            const catalog::CatalogQuery &request = {},
            std::stop_token cancel = {}) const;
        /**
         * @brief 建立固定目录和名称视图的 ReadSession；失败时提供诊断。
         */
        bool read_session(
            const source::SourceContext &, ReadSession &, diagnostics::Failure &, std::stop_token cancel = {}) const;
        bool sources(const source::SourceContext &,
            catalog::CatalogSources &,
            diagnostics::Failure &,
            const catalog::CatalogSourceQuery &request = {},
            std::stop_token cancel = {}) const;
        /** @brief 实时界面的独立来源状态请求；不读取资产正文。 */
        bool source_status(const source::SourceContext &,
            std::vector<CatalogSource> &,
            diagnostics::Failure &,
            std::stop_token = {}) const;
        bool locate_page(const source::SourceContext &,
            const catalog::CatalogQuery &,
            std::uint32_t number,
            std::uint64_t generation,
            catalog::CatalogPage &,
            diagnostics::Failure &,
            std::stop_token = {},
            const catalog::CatalogProgressSink &progress = {}) const;
        bool name_status(const source::SourceContext &,
            asset::NameIndexStatus &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool name_index_available(
            const source::SourceContext &, bool &operation_output, diagnostics::Failure &operation_failure) const;
        bool asset_names(const source::SourceContext &,
            std::string_view asset_id,
            names::ResolvedName &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /** @brief 直接索引并发布名称；safe_point 仅在新文件读取前调用。 */
        asset::NameIndexReport index_names(NameIndexRequest,
            std::stop_token stop = {},
            const CatalogProgressSink &observe = {},
            const std::function<bool()> &safe_point = {}) const;

        /// @brief 按冻结引用复查本地发现的来源观察值。
        bool verify_name_target(
            const source::SourceContext &, const asset::AssetRef &, diagnostics::Failure &, std::stop_token) const;
        bool export_missing_names(const source::SourceContext &,
            const std::filesystem::path &,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool name_targets(const source::SourceContext &,
            const names::TargetExportRequest &,
            names::TargetSelection &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool resolve_name_targets(const source::SourceContext &,
            std::string_view,
            std::span<const std::string>,
            bool dry_run,
            std::vector<names::ResolvedTarget> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool apply_name_import(const source::SourceContext &,
            std::span<const names::ImportApplication>,
            const names::FinalizeImport &,
            names::ResultsImportReport &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool applied_name_imports(const source::SourceContext &,
            names::AppliedImportView &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool clear_name_imports(const source::SourceContext &,
            std::string_view envelope,
            names::ClearImports &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /// @brief 独立重读原生配置引用并核验来源后发布；慢读取不持有数据库快照。
        bool discover_references(const source::SourceContext &,
            const asset::AssetRef &,
            std::optional<asset::DataDiagnostic> &,
            diagnostics::Failure &,
            std::stop_token) const;
        bool publish_references(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::SourceReceipt &,
            std::optional<asset::DataDiagnostic> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool references(const source::SourceContext &,
            const asset::ReferenceRequest &,
            asset::ReferenceGraph &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool asset(const source::SourceContext &,
            std::string_view id,
            catalog::CatalogEntry &,
            diagnostics::Failure &,
            std::stop_token cancel = {}) const;
        bool objects(const source::SourceContext &,
            catalog::CatalogObjectPage &operation_output,
            diagnostics::Failure &operation_failure,
            const catalog::CatalogObjectQuery &request = {},
            std::stop_token cancel = {}) const;
        /** @brief 来源级解析检查按需借用冻结目录；无外部引用的结构读取不要求已建目录。 */
        bool audit(const source::SourceContext &,
            const std::filesystem::path &,
            asset::SourceParseAudit &,
            diagnostics::Failure &,
            const asset::ParseAuditOptions & = {},
            std::stop_token = {}) const;
        bool native_asset(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceNative &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool record(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceRecord &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool record_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceRecord> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            asset::RecordProjection projection = asset::RecordProjection::data,
            asset::RecordBatch *batch = nullptr) const;
        bool text(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceText &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool image(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceImage &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ImageReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool image_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceImage> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ImageReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool geometry_preview(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::GeometryPreviewOptions &,
            asset::GeometryPreviewSource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool model(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceModel &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ModelReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool model_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceModel> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ModelReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool animation_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool animation(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceAnimation &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::AnimationReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool animation_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceAnimation> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::AnimationReadOptions &options = {},
            std::stop_token cancel = {}) const;

        bool skeleton(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceSkeleton &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool audio_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool audio(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceAudio &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::AudioReadOptions & = {}) const;
        bool audio_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceAudio> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::AudioReadOptions & = {}) const;
        bool scene(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceScene &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SceneReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool scene_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceScene> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SceneReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool material(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceMaterial &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::MaterialReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool material_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceMaterial> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::MaterialReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool material_image(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::SourceReceipt &,
            const asset::AppearanceData &,
            std::uint32_t,
            asset::SourceMaterialImage &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ImageReadOptions &options = {},
            std::stop_token cancel = {}) const;
        bool material_preview(const asset::SourceModel &,
            std::uint32_t,
            const material::InstanceDesc &,
            asset::MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            asset::MaterialPreviewPurpose purpose = asset::MaterialPreviewPurpose::geometry,
            const asset::AppearanceData *images = nullptr) const;
        bool material_preview(const asset::SourceScene &,
            std::uint32_t,
            const material::InstanceDesc &,
            asset::MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            asset::MaterialPreviewPurpose purpose = asset::MaterialPreviewPurpose::geometry,
            const asset::AppearanceData *images = nullptr) const;
        bool material_preview(const asset::SourceGeometryPreview &,
            std::uint32_t,
            const material::InstanceDesc &,
            asset::MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            asset::MaterialPreviewPurpose purpose = asset::MaterialPreviewPurpose::geometry,
            const asset::AppearanceData *images = nullptr) const;
        bool material_preview(const asset::SourceMaterial &,
            std::uint32_t,
            const material::InstanceDesc &,
            asset::MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            asset::MaterialPreviewPurpose purpose = asset::MaterialPreviewPurpose::geometry,
            const asset::AppearanceData *images = nullptr) const;
        /** @brief 发布前，在同一目录读视图核验来源收据中的所有引用及其物理输入。 */
        bool verify_source_receipt(
            const source::SourceContext &, const asset::SourceReceipt &, diagnostics::Failure &, std::stop_token) const;

        /// @brief 冻结来源的文件句柄和依赖快照，不持有数据库事务。
        struct SourceRead;
        /// @brief 首次使用或来源变化时打开输入，同组后续发生项仍核验完整引用、目录依赖和文件状态。
        bool check_frozen_source(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const SourceRead> &,
            diagnostics::Failure &,
            std::stop_token) const;

    private:
        bool refresh_display_names_once(const source::SourceContext &,
            std::span<const asset::DisplayNameTarget>,
            DisplayNameRefresh &,
            diagnostics::Failure &,
            std::stop_token,
            bool reuse,
            const CatalogProgressSink &,
            bool retry_failed,
            asset::ISourceDisplayNamesReader *) const;
        struct RefreshOperation;
        struct NameRun;
        asset::NameIndexReport run_names(NameIndexRequest,
            std::stop_token,
            const CatalogProgressSink &,
            const std::function<bool()> &,
            const RunSourcePreparations & = {}) const;
        bool verify_indexed_source(
            const source::SourceContext &, const asset::AssetRef &, diagnostics::Failure &, std::stop_token) const;
        bool prepare_read(const source::SourceContext &,
            const asset::AssetRef &,
            CatalogEntry &,
            SourceRead &,
            diagnostics::Failure &,
            std::stop_token) const;
        bool verify_read(const source::SourceContext &,
            const asset::AssetRef &,
            CatalogEntry &,
            const SourceRead &,
            diagnostics::Failure &,
            std::stop_token) const;
        bool verify_receipt(const source::SourceContext &,
            const asset::SourceReceipt &,
            SourceRead &,
            diagnostics::Failure &,
            std::stop_token) const;
        database::Database &database;
        std::shared_ptr<CatalogState> state;
        std::filesystem::path root;
        const sources::ResourceService &formats;
        const assets::SourceService &source_service;
        const names::DictionaryService &names;
        std::shared_ptr<cache::ICache> memory;
        delegates::Event<void(const IndexCommit &)> index_commit;
        delegates::Event<void(const NamesCommit &)> names_commit;
    };
} // namespace qcodex::catalog
