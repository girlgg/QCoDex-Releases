#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/io/read_only_file.hpp>
#include "../native/fastfile.hpp"
#include "../native/serialization/index.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    asset::SourceAdapterDescription description();
    bool checked_path(const source::SourceContext &,
        const std::filesystem::path &,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure);
    bool paired_patch(const std::filesystem::path &,
        std::optional<std::filesystem::path> &operation_output,
        diagnostics::Failure &operation_failure);
    class SourceLease final : public asset::ISourceLease {
    public:
        SourceLease() = default;
        static bool open(const std::filesystem::path &,
            SourceLease &operation_output,
            diagnostics::Failure &operation_failure,
            const source::SourceContext *installation = nullptr,
            std::stop_token cancel = {},
            std::shared_ptr<const io::ReadOnlyFile> opened_file = {});
        bool relation_inputs(asset::RelationInputs &inputs) const override {
            inputs.files.insert(file->path());
            if (patch) {
                inputs.files.insert(patch->path());
            } else {
                auto path = file->path();
                inputs.absent.insert(path.replace_extension(L".fp"));
            }
            return true;
        }
        bool verify(diagnostics::Failure &operation_failure) const override;
        /// @brief 仅在实际读取时查找可复用的已提交逻辑修订。
        bool bind_indexed_revision(const source::SourceContext &, diagnostics::Failure &, std::stop_token);
        std::vector<asset::SourceComponent> components() const;
        bool observation_key(
            std::optional<std::string> &operation_output, diagnostics::Failure &operation_failure) const;
        /// @brief 复核租约后返回目录绑定修订，旧修订仅在完整物理成员一致时保留。
        bool verified_observation_key(
            std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token) const;
        std::shared_ptr<const io::ReadOnlyFile> file, patch;

    private:
        std::optional<std::string> observation, indexed_revision;
    };
    /** @brief 来源物理租约、块索引、有效补丁正文及目录的共享只读准备；不含结构解析游标。 */
    struct PreparedSource {
        std::shared_ptr<const SourceLease> lease;
        std::shared_ptr<const native::Reader::Input> input;
        native::Reader::Statistics statistics;
        std::uint64_t retained_memory_bytes = 0;
    };
    /** @brief 已完成原生布局核验的紧凑身份与顺手取得的名称事实；不保留可写逻辑页或解析游标。 */
    struct PreparedIndex {
        std::shared_ptr<const PreparedSource> source;
        asset::SourceIndex facts;
        native::serialization::Index records;
    };
    /** @brief 同一运行时缓存复用已核验正文，每次消费者独立创建 Reader 及序列化状态。 */
    bool prepare_source(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const std::filesystem::path &,
        const compression::Oodle &,
        std::shared_ptr<const PreparedSource> &,
        diagnostics::Failure &,
        std::stop_token,
        bool directory_input = false,
        bool *reused = nullptr);
    /** @brief 复用同一物理观察下的完整紧凑索引；等待者保留自己的取消，发布前仍核验 lease。 */
    bool prepare_index(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const std::filesystem::path &,
        std::shared_ptr<const PreparedIndex> &,
        diagnostics::Failure &,
        std::stop_token,
        const asset::SourceProgressSink & = {},
        bool *reused = nullptr);
    /** @brief 将紧凑身份按来源交给现有准备 sink；不构建完整 inspection 或内容载荷。 */
    bool index(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const std::filesystem::path &,
        asset::ISourceIndexSink &,
        asset::SourceIndex &,
        diagnostics::Failure &,
        std::stop_token,
        const asset::SourceProgressSink &);
    /** @brief 从已核验紧凑事实投影文件名称，不重新遍历原生正文。 */
    bool index_names(const PreparedIndex &, asset::SourceNames &, diagnostics::Failure &, std::stop_token);
    bool inspect(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const std::filesystem::path &,
        asset::SourceInspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const asset::SourceProgressSink &);
} // namespace qcodex::asset_readers::ff24::catalog_detail
