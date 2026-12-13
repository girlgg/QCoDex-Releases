#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transport.hpp"
#include "asset_directory.hpp"
#include <qcodex/asset/source.hpp>
#include "../containers.hpp"
#include <mutex>
#include <string_view>
#include "../../read_builds.hpp"
#include <qcodex/cache/contracts.hpp>

#include "../oodle.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace zone {
        struct PreparedDirectory;
    }
    asset::SourceAdapterDescription source_description();
    asset::SourceAdapterDescription container_description();
    bool checked_source_path(const source::SourceContext &,
        const std::filesystem::path &,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure);
    bool input_observation(const std::vector<asset::SourceComponent> &,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 借用有内容的 FP 供解析；空伴随文件仍属于物理来源和租约。
    const io::ReadOnlyFile *patch_payload(std::span<const std::shared_ptr<const io::ReadOnlyFile>>);
    /// @brief 核对 FF25 文件观察标识的编码和所属来源路径，可用于离线读取已保存的来源凭据。
    bool input_observation_matches(std::string_view token, std::string_view source_path);
    /// @brief 仅在目录成员和实际文件观察全匹配时保留已提交修订。
    bool indexed_input_revision(const source::SourceContext &,
        const asset::SourceAdapterDescription &,
        std::span<const std::shared_ptr<const io::ReadOnlyFile>>,
        std::stop_token,
        std::optional<std::string> &,
        diagnostics::Failure &);
    std::shared_ptr<const asset::ISourceLease> source_lease(
        std::vector<std::shared_ptr<const io::ReadOnlyFile>>, std::shared_ptr<const asset::ISourceLease> parent = {});
    /** @brief 单次来源准备的拥有结果；有效metadata、正文描述和目录随同一来源租约传递。 */
    struct SourceInput {
        asset::SourceReceipt receipt;
        NativePayload payload;
        /// @brief metadata合成前已核验的物理BODY/delta描述，与结果共用文件拥有者。
        BodySource body_source;
        std::optional<EmbeddedRegion> embedded;
        /// @brief metadata目录及可选原生准备的实际存活预算，先于目录状态声明以覆盖析构。
        memory::Lease directory_memory;
        AssetDirectory directory;
        std::shared_ptr<const zone::PreparedDirectory> prepared_directory;
        asset::SourceIndexTimings timings;
    };
    /** @brief 元数据、原生目录前缀和压缩块索引共用同一来源租约；不持有完整正文。 */
    struct RangedSource {
        SourceInput input;
        std::shared_ptr<iw_fastfile::Blocks> blocks;
        std::shared_ptr<const Oodle> decoder;
        Region region;
        std::uint64_t body_size = 0;
        bool available = false;
    };
    /** @brief 为本次解析建立拥有来源的BODY视图；稳定页独立计费，不持有调用者取消标记。 */
    bool ranged_wire(std::shared_ptr<const RangedSource>, WireInput &, diagnostics::Failure &);
    /** @brief 同一已核验 FF/FP 或容器的物理拥有者；仅绑定实际直接输入及缺席补丁状态。 */
    struct PhysicalInputs {
        std::filesystem::path path;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        std::optional<std::string> observation;
        std::optional<std::string> indexed_revision;
        std::shared_ptr<const asset::ISourceLease> lease;
    };
    class SourceInputLoader final {
    public:
        explicit SourceInputLoader(std::shared_ptr<cache::ICache> cache) : cache(std::move(cache)) {}
        /// @brief 来源观察、封装读取及 InputStamp 共用物理输入，命中仍复核 lease 和补丁成员。
        bool observe_inputs(const source::SourceContext &,
            const std::filesystem::path &,
            std::shared_ptr<const PhysicalInputs> &,
            diagnostics::Failure &,
            std::stop_token = {}) const;
        /** @brief 准备有效目录及FF正文块；需要完整BODY delta时available为false。
         * @param[in] input_identity 调用者已冻结的输入身份；为空时观察本次实际FF/FP取得身份。
         * @note 返回值拥有来源lease；是否有FP不代替BODY delta声明，不改变有序解析边界。
         */
        bool range_source(const source::SourceContext &,
            const std::filesystem::path &,
            const std::string &input_identity,
            std::shared_ptr<const RangedSource> &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::SourceProgressSink &,
            std::optional<EmbeddedRegion> = {},
            bool *reused = nullptr) const;
        /** @brief 取得完整正文；prepared存在时沿用其物理输入、有效metadata和目录值，仅补全BODY。
         * @note 不修改共享的prepared；成功结果独立拥有缓冲，仍核验来源和取消状态。
         */
        bool read(const source::SourceContext &,
            const std::filesystem::path &,
            std::shared_ptr<const SourceInput> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const asset::SourceProgressSink &,
            std::optional<EmbeddedRegion> region = {},
            bool *reused = nullptr,
            std::shared_ptr<const RangedSource> prepared = {}) const;
        /** @brief 普通文件全量建库时复用同一份目录和物理租约，仅模型名称需要正文前缀。 */
        bool index_input(const source::SourceContext &,
            const std::filesystem::path &,
            std::shared_ptr<const RangedSource> &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::SourceProgressSink &) const;
        bool open(const source::SourceContext &,
            const std::filesystem::path &,
            SourceInput &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const asset::SourceProgressSink &,
            std::optional<EmbeddedRegion> region = {},
            bool directory_only = false) const;

        /** @brief 列表沿用容器已核验的行和同一文件拥有者，不重新打开或查找locator。 */
        bool open_embedded(const EmbeddedInput &,
            const std::string &indexed_revision,
            SourceInput &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::SourceProgressSink &) const;

    private:
        struct PhysicalSource;
        bool prepare_range(std::shared_ptr<RangedSource> &, diagnostics::Failure &, std::stop_token) const;
        /// @brief 列表借用外部成本窗口；范围及完整输入拥有自己的存储成本记录。
        enum class LoadMode {
            directory,
            ranged,
            complete
        };
        /** @brief 核验安装路径及内嵌定位，取得后续观察和transport共用的物理拥有者。 */
        bool freeze(const source::SourceContext &,
            const std::filesystem::path &,
            std::optional<EmbeddedRegion>,
            PhysicalSource &,
            diagnostics::Failure &,
            std::stop_token) const;
        /** @brief 读取并合成metadata及身份目录；范围调用继续持有目录准备额度至前缀完成。 */
        bool load(const PhysicalSource &,
            SourceInput &,
            diagnostics::Failure &,
            std::stop_token,
            const asset::SourceProgressSink &,
            LoadMode) const;
        /** @brief 在尚未发布的拥有结果上完成BODY及原生目录，再核验来源租约。 */
        bool complete(SourceInput &, diagnostics::Failure &, std::stop_token, const asset::SourceProgressSink &) const;
        std::shared_ptr<cache::ICache> cache;
        mutable ReadBuilds builds;
        bool decoder(std::shared_ptr<const Oodle> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        // The application runtime is shared by every input scope of this loader.
        mutable std::mutex mutex;
        mutable std::shared_ptr<const Oodle> input_decoder;
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile
