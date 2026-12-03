#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/compression/oodle.hpp>
#include <map>

namespace qcodex::asset_readers::frostbite {
    /** @brief 当前 TOC 引用的普通物理输入；不保存解包资源，也不选择 Data/Update 的隐式优先级。 */
    struct DirectoryInputs final : asset::ISourceLease {
        std::filesystem::path root, toc;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        std::map<std::string, std::vector<std::uint32_t>> cas_files;
        std::map<std::int32_t, std::string> install_bundles;
        std::vector<std::uint8_t> directory;
        asset::SourceReceipt receipt;
        std::shared_ptr<compression::Oodle> decoder;
        bool verify(diagnostics::Failure &) const override;
    };
    source::FormatDescriptor format_descriptor();
    asset::SourceAdapterDescription source_descriptor();
    bool prepare_inputs(const source::SourceContext &,
        const std::filesystem::path &,
        std::shared_ptr<DirectoryInputs> &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 按已登记的物理范围读取完整 CAS 数据，核对压缩块和可用的声明长度。 */
    bool read_cas(const io::ReadOnlyFile &,
        std::uint64_t offset,
        std::uint64_t stored_size,
        std::optional<std::uint64_t> expected,
        std::shared_ptr<compression::Oodle> &,
        std::vector<std::uint8_t> &,
        diagnostics::Failure &,
        std::stop_token);
    bool read_directory(const std::shared_ptr<DirectoryInputs> &,
        asset::ISourceIndexSink *,
        asset::SourceInspection &,
        diagnostics::Failure &,
        std::stop_token);
}
