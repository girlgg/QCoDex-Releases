#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/transport.hpp"
#include <qcodex/asset/source.hpp>

namespace qcodex::asset_readers::ff25::native {
    // Native table ordinal distinguishes duplicate full keys in the same package.
    struct EmbeddedRegion {
        std::uint64_t ordinal = 0, key = 0, offset = 0, size = 0;
        bool operator==(const EmbeddedRegion &) const = default;
    };
    /** @brief 容器目录已核验行的独立定位与文件拥有者；不借用目录窗口字节。 */
    class EmbeddedInput final {
    public:
        const auto &file() const {
            return source;
        }
        const EmbeddedRegion &region() const {
            return locator;
        }

    private:
        friend class ContainerDirectory;
        std::shared_ptr<const io::ReadOnlyFile> source;
        EmbeddedRegion locator;
    };
    bool container_source(const std::filesystem::path &);
    class ContainerDirectory final {
    public:
        static bool open(const std::filesystem::path &,
            ContainerDirectory &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /// @brief 使用来源准备已打开的容器，核验相同的头部与范围，不重复打开物理文件。
        static bool open(std::shared_ptr<const io::ReadOnlyFile>,
            ContainerDirectory &,
            diagnostics::Failure &,
            std::stop_token = {});
        bool rows(std::uint64_t first,
            std::size_t count,
            fastfile::Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool object(fastfile::ByteSpan row,
            std::uint64_t ordinal,
            asset::SourceObject &operation_output,
            diagnostics::Failure &operation_failure) const;
        /** @brief 从本目录读取的行生成拥有来源的定位；正文格式仍由FF transport核验。 */
        bool embedded_input(
            fastfile::ByteSpan row, std::uint64_t ordinal, EmbeddedInput &, diagnostics::Failure &) const;
        // I/O may be reordered inside a window; publication keeps table order.
        bool fastfile_flags(fastfile::ByteSpan rows,
            std::vector<std::uint8_t> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool fastfile_magic(const asset::SourceObject &,
            bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool verify_region(const EmbeddedRegion &, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool remote() const {
            return is_remote;
        }
        std::uint64_t count() const {
            return entry_count;
        }
        const auto &file() const {
            return container_file;
        }
        const auto &header() const {
            return container_header;
        }
        ContainerDirectory() = default;

    private:
        std::shared_ptr<const io::ReadOnlyFile> container_file;
        fastfile::Bytes container_header;
        std::uint64_t entry_count = 0, at = 0;
        bool is_remote = false;
    };
} // namespace qcodex::asset_readers::ff25::native
