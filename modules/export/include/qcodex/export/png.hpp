#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting {
    /**
     * @brief PNG 导出的显式曝光（0.25..4）与可选 0..3 通道；变换在编码前完成，Alpha 不乘曝光。
     */
    struct PngOptions {
        float exposure = 1;
        std::optional<std::uint32_t> channel;
    };
    bool write_png(const std::filesystem::path &,
        const asset::SourceImage &,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        const PngOptions &options = {});
} // namespace qcodex::exporting
