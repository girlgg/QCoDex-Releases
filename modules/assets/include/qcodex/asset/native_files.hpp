#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>
namespace qcodex::asset {
    /**
     * @brief 共享不可变字节存储中的有界范围，不承载 arena 或宿主指针。
     * @note storage 延长字节所有权；bytes 返回的 span 仍须在该存储存活期间使用。
     */
    struct SourceByteRange {
        std::shared_ptr<const std::vector<std::uint8_t>> storage;
        /**
         * @brief 相对 storage 起点的偏移及范围长度，单位字节。
         */
        std::size_t offset = 0, length = 0;
        /**
         * @brief 核验所有者和边界后发布借用 span；无存储的零长度范围有效。
         */
        bool bytes(std::span<const std::uint8_t> &operation_output, diagnostics::Failure &operation_failure) const {
            if (!storage) {
                if (!offset && !length) {
                    operation_output = std::move(std::span<const std::uint8_t>{});
                    return true;
                }
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.native-files.raw_byte_range_has_no_owner")};
                return false;
            }
            if (offset > storage->size() || length > storage->size() - offset) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.native-files.raw_byte_range_exceeds_the_source")};
                return false;
            }
            operation_output = std::move(std::span(*storage).subspan(offset, length));
            return true;
        }
    };
    /**
     * @brief 一个原始导出文件的相对路径、提供方角色及共享字节范围。
     */
    struct NativeFile {
        std::filesystem::path path;
        std::string role, metadata_json = "{}";
        SourceByteRange data;
    };
} // namespace qcodex::asset
