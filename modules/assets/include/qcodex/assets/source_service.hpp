#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::assets {
    /** @brief 一个发现失败的真实来源及原始诊断；来源身份不编码进候选文件名。 */
    struct DiscoveryFailure {
        source::SourceContext source;
        diagnostics::Failure failure;
        /// @brief 失败的文件路径；空路径表示整成员的发现失败。
        std::filesystem::path file;
    };
    /**
     * @brief 来源发现报告；候选仅含成功来源，计数为完成枚举的成员数。
     * @note 同步发现成功返回表示报告有效；failures 非空表示部分或整体发现失败。
     * 取消及报告构造失败不发布输出，调用方不得据部分报告删除未发现来源的旧内容。
     */
    struct SourceDiscovery {
        std::vector<asset::SourceCandidate> candidates;
        std::vector<DiscoveryFailure> failures;
        std::uint64_t completed_sources = 0;
    };
    /**
     * @brief 已装配格式的来源能力、原生类型和领域声明。
     */
    struct SourceMetadata {
        asset::SourceAdapterDescription source;
        std::vector<asset::SourceTypeCount> types;
        std::vector<asset::DomainDeclaration> domains;
    };
    /**
     * @brief 持有提供方实现并按完整格式身份分派读取，统一核验绑定与来源。
     */
    class SourceService final {
    public:
        explicit SourceService(std::vector<std::unique_ptr<asset::ISourceAdapter>>);
        std::optional<SourceMetadata> metadata(const source::FormatIdentity &) const;
        /// @note 返回的不可变声明在此 Service 存活期间有效。
        const asset::DomainDeclaration *domain(const source::SourceContext &, std::string_view type_id) const;
        bool descriptor(const source::SourceContext &,
            asset::SourceAdapterDescription &operation_output,
            diagnostics::Failure &operation_failure) const;
        /**
         * @brief 路径用途的分派：无身份时优先物理容器，指定身份时只匹配该格式。
         * @note 多个合法候选须唯一识别，否则返回歧义诊断；探测继承调用方取消。
         */
        bool context(const source::SourceContext &,
            const std::filesystem::path &,
            const source::SourceContext *&operation_output,
            diagnostics::Failure &operation_failure,
            std::string_view reader_revision = {},
            std::stop_token cancel = {},
            const source::FormatIdentity *identity = nullptr) const;
        /** @brief 按资产完整身份选择嵌入资产读取上下文，不按物理容器优先级猜测。 */
        bool context(const source::SourceContext &,
            const asset::AssetRef &,
            const source::SourceContext *&,
            diagnostics::Failure &,
            std::stop_token cancel = {}) const;
        bool declared_types(const source::SourceContext &,
            std::vector<asset::SourceTypeCount> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool discover(const source::SourceContext &,
            SourceDiscovery &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool discover_types(const source::SourceContext &,
            std::span<const std::string>,
            SourceDiscovery &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool observe(const source::SourceContext &,
            const std::filesystem::path &,
            asset::SourceCandidate &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool inspect(const source::SourceContext &,
            const std::filesystem::path &,
            asset::SourceInspection &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::SourceProgressSink &progress = {}) const;
        bool audit(const source::SourceContext &,
            const std::filesystem::path &,
            asset::SourceParseAudit &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ParseAuditOptions &options = {},
            std::stop_token = {},
            const catalog::IReferences * = nullptr) const;
        bool audit_sources(const source::SourceContext &,
            std::vector<asset::SourceCandidate> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool index(const source::SourceContext &,
            const std::filesystem::path &,
            asset::ISourceIndexSink &,
            asset::SourceIndex &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::SourceProgressSink &progress = {}) const;
        bool index_types(const source::SourceContext &,
            const std::filesystem::path &,
            std::span<const std::string>,
            asset::ISourceIndexSink &,
            asset::SourceIndex &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::SourceProgressSink &progress = {}) const;
        bool file_names_needed(const source::SourceContext &,
            const asset::FileNameTarget &,
            bool &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool file_names(const source::SourceContext &,
            const asset::FileNameTarget &,
            asset::SourceNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool display_names(const source::SourceContext &,
            std::span<const asset::DisplayNameTarget>,
            asset::SourceDisplayNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr,
            const asset::DisplayNameProgressSink &progress = {}) const;
        bool open_display_names(const source::SourceContext &,
            const asset::AssetRef &,
            std::unique_ptr<asset::ISourceDisplayNamesReader> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool localize(const source::SourceContext &,
            const std::filesystem::path &,
            asset::SourceLocalization &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const asset::SourceProgressSink &progress = {},
            const asset::LocalizationReadOptions & = {}) const;
        /// @brief 查询实际提供方是否声明独立原生引用读取能力，不读取正文。
        bool references_available(const source::SourceContext &, const asset::AssetRef &) const;
        /** @brief 按实际提供方重读原生引用并核验完整来源收据，成功才交付发现图。 */
        bool references(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceReceipt &,
            diagnostics::Failure &,
            std::stop_token = {},
            const catalog::IReferences * = nullptr) const;
        bool native_asset(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceNative &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool record(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceRecord &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool record_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceRecord> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr,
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
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool image_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceImage> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ImageReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool record_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool image_available(const source::SourceContext &, const asset::AssetRef &) const;
        /** @brief 打开同一物理来源的同步普查批次；Service、安装上下文和 references 须覆盖读取器寿命。 */
        bool open_model_materials(const source::SourceContext &,
            const asset::AssetRef &,
            std::unique_ptr<asset::IModelMaterialsReader> &,
            diagnostics::Failure &,
            std::stop_token,
            const catalog::IReferences *) const;
        /** @brief 按提供方核验完整来源分组并执行无几何、图像读取的材质普查。 */
        bool model_materials(const source::SourceContext &,
            std::span<const asset::AssetRef>,
            asset::ModelMaterialBatch &,
            diagnostics::Failure &,
            std::stop_token,
            const catalog::IReferences *,
            asset::IModelMaterialsReader *prepared = nullptr) const;
        bool model_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool geometry_preview(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::GeometryPreviewOptions &,
            asset::GeometryPreviewSource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool model(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceModel &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ModelReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool model_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceModel> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ModelReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool animation_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool animation(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceAnimation &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::AnimationReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool animation_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceAnimation> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::AnimationReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;

        bool skeleton(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceSkeleton &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool audio_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool audio(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceAudio &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr,
            const asset::AudioReadOptions & = {}) const;
        bool audio_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceAudio> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr,
            const asset::AudioReadOptions & = {}) const;
        bool scene_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool scene(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceScene &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SceneReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool scene_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceScene> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::SceneReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool material_available(const source::SourceContext &, const asset::AssetRef &) const;
        bool material(const source::SourceContext &,
            const asset::AssetRef &,
            asset::SourceMaterial &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::MaterialReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool material_shared(const source::SourceContext &,
            const asset::AssetRef &,
            std::shared_ptr<const asset::SourceMaterial> &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::MaterialReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
        bool material_image(const source::SourceContext &,
            const asset::SourceReceipt &,
            const asset::AppearanceData &,
            std::uint32_t,
            asset::SourceMaterialImage &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::ImageReadOptions &options = {},
            std::stop_token cancel = {},
            const catalog::IReferences *references = nullptr) const;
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

    private:
        /** @brief 一次同步读取借用的上下文和提供方，均由调用方及 Service 保持存活。 */
        struct ReadBinding {
            const source::SourceContext *context = nullptr;
            const asset::ISourceAdapter *provider = nullptr;
        };
        bool prepare_read(const source::SourceContext &,
            const asset::AssetRef &,
            ReadBinding &,
            diagnostics::Failure &,
            std::stop_token) const;
        const asset::SourceAdapterDescription &description(const asset::ISourceAdapter &) const;
        bool discover_selected(const source::SourceContext &,
            std::span<const std::string>,
            bool filter_types,
            SourceDiscovery &,
            diagnostics::Failure &,
            std::stop_token) const;

        bool adapter(const source::SourceContext &,
            const asset::ISourceAdapter *&operation_output,
            diagnostics::Failure &operation_failure) const;
        bool preview(const asset::SourceReceipt &,
            const asset::AppearanceData *,
            asset::MeshView,
            const asset::SceneGeometry *,
            std::uint32_t,
            const material::InstanceDesc &,
            asset::MaterialPreviewPurpose,
            asset::MaterialPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;

        std::vector<std::unique_ptr<asset::ISourceAdapter>> adapters;
        std::vector<SourceMetadata> source_metadata;
    };
} // namespace qcodex::assets
