#pragma once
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
    class PackageInputs;
    class PackageGraph;
    class PackageReuse;
    struct PreparedPackage;
    class NativePreparations;
    /**
     * @brief 一次同步内容读取的冻结目录借用；只在本对象存活时解析新的外部资产引用。
     * @note 读取图只弱引用请求。已读取的来源和租约由图拥有，不把 IReferences 借用放进共享缓存。
     * 材质和 TechSet 引用在原生可见范围内按类型和原生键选择。
     */
    class PackageRequest final {
    public:
        /// @brief 同键外部来源的选择策略；等值与图像首项均要求已核验的地图来源范围。
        enum class DependencySelection {
            unique,
            equal_values,
            first_visible_image
        };

        PackageRequest(const PackageLoader &,
            const source::SourceContext &,
            const catalog::IReferences *,
            std::stop_token,
            asset::GeometryReadProgressSink = {},
            DependencySelection = DependencySelection::unique);
        /** @brief 在同一冻结目录内读取伴随资产，复用原世界来源已核验的可见范围。
         * @param[in] world_request 持有原世界范围的同步来源请求。
         * @param[in] world_zone 已读取的原世界来源，按物理修订和区域核对范围。
         * @param[in] dependency_selection 伴随资产自己的原生依赖选择策略。
         * @note 图、依赖选择和已解析资产属于各自请求。
         */
        PackageRequest(const PackageRequest &world_request,
            const LoadedZone &world_zone,
            DependencySelection dependency_selection);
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
        /** @brief 复用同一物理修订与区域的原生图像有序范围，保留类型完成边界。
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
            operator_model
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
        /** @brief 将已核验的各物理等值候选追加到发布依赖，按完整发生项去重。 */
        void append_equivalent_dependencies(std::vector<asset::AssetRef> &) const;
        /** @brief 按文件字段声明的完整脚本哈希恢复文本；码域候选须通过原生 XXH3 身份核验。 */
        bool script_string(const LoadedZone &, std::uint64_t, std::string &, diagnostics::Failure &) const;
        /** @brief 读取原生资产槽；材质图像可按原生键从加载链或冻结来源取得完整注册的图像。 */
        bool asset_field(zone::View,
            std::size_t,
            std::uint32_t,
            std::optional<zone::View> &operation_output,
            diagnostics::Failure &operation_failure,
            bool material_image = false) const;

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
            bool operator_model = false) const;
        bool append(const PackageGraph &, diagnostics::Failure &) const;
        bool registered_target(zone::View, zone::View &operation_output, diagnostics::Failure &operation_failure) const;
        std::deque<LoadedZone> native_zones;
        mutable std::deque<LoadedZone> loaded_zones;
        mutable std::vector<std::deque<LoadedZone>> dependency_chains;
        struct ResolvedAsset {
            asset::AssetRef reference;
            zone::View target;
        };
        using ResolutionKey = std::tuple<std::uint64_t, std::uint32_t, std::uint64_t, bool>;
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
            std::filesystem::path request_cache = {});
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
        /** @brief 从已固定输入读取全部来源请求字段，可复用逐发生项核验的独立字段缓存。 */
        bool open_source_requests(const source::SourceContext &,
            std::shared_ptr<const RangedSource>,
            SourceRequestFields &,
            diagnostics::Failure &,
            std::stop_token) const;
        // Explicit frozen prerequisites avoid re-discovering sibling directories for
        // every declared member. The returned graph retains the parent input lease;
        // callers verify the combined request before publication.
        bool open_dependent(const source::SourceContext &,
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
            std::stop_token) const;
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
        /// @brief 本地可重建的 FF 请求声明目录；空路径表示此读取器未装配磁盘缓存。
        std::filesystem::path request_cache;
        /// @brief 按完整来源修订复用不可变原生准备，异步结清已退出请求的原生拥有者。
        std::shared_ptr<NativePreparations> preparations;
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile
