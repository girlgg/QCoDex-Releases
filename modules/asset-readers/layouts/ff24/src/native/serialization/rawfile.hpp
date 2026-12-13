#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>

namespace qcodex::asset_readers::ff24::native::serialization::rawfile {
    /// @brief 配置化的原始存储头和未压缩载荷尾部字节数。
    struct Layout {
        iw_fastfile::RecordLayout record;
        std::uint32_t plain_suffix = 0;

        /// @brief 非零压缩长度选择 zlib 字节，否则沿原生 u32 计算未压缩载荷长度。
        std::uint32_t stored_size(std::uint32_t compressed, std::uint32_t plain) const {
            return compressed ? compressed : plain + plain_suffix;
        }
    };
}
