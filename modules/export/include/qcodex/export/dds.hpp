#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::exporting {
    /**
     * @brief 按原生图像布局写出 DDS，保留所选 mip 与格式字段。
     * @note 写出原始来源字节，不读取视口或预览快照。
     */
    bool write_dds(const std::filesystem::path &,
        const asset::SourceImage &,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
} // namespace qcodex::exporting
