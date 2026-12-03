#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    /** @brief 从固定 FF24 码域及已核验的 kind59 原生引用读取文本；不以词库或文件名代替正文。
     * @note 只准备最后一个本地化记录所需的有序前缀；输出记录实际解析范围及逐条解码失败。
     */
    bool localize(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const std::filesystem::path &,
        asset::SourceLocalization &,
        diagnostics::Failure &,
        std::stop_token,
        const asset::SourceProgressSink &,
        const asset::LocalizationReadOptions &);
    bool file_names_needed(const asset::FileNameTarget &);
    bool file_names(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::FileNameTarget &,
        asset::SourceNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff24::catalog_detail
