#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstddef>
#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

namespace qcodex::io {
    class ReadOnlyFile;
}

namespace qcodex::compression {
    /** @brief 经典单卷 ZIP 中央目录记录。名称作为字节串提供，不用作磁盘输出路径。 */
    struct ZipEntry {
        std::string name;
        std::uint32_t local_offset = 0, compressed_size = 0, size = 0, crc = 0;
        std::uint16_t method = 0, flags = 0;
    };

    /// @brief 从借用句柄读取有界中央目录，不解释或提取 ZIP64、多卷及加密附件。
    bool read_zip_directory(const io::ReadOnlyFile &,
        std::vector<ZipEntry> &,
        diagnostics::Failure &,
        std::stop_token = {});

    /** @brief 从生成 entry 的同一文件读取 stored/deflate 正文，核对长度和 CRC 后发布输出。
     * @note 调用方根据业务限制检查 entry 的输入与输出大小，并登记工作内存。
     */
    bool read_zip_entry(const io::ReadOnlyFile &,
        const ZipEntry &,
        std::vector<std::byte> &,
        diagnostics::Failure &,
        std::stop_token = {});
}
