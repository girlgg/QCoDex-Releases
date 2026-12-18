#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "bytes.hpp"
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/compression/oodle.hpp>
#include <array>
#include <functional>
namespace qcodex::asset_readers::ff24::native {
    struct StreamData {
        Bytes bytes;
        std::string source;
    };
    using StreamReader = std::function<bool(std::uint64_t, std::size_t, StreamData &, diagnostics::Failure &)>;
    struct CdnEntry {
        std::uint64_t key = 0;
        std::size_t size = 0;
        std::uint8_t flags = 0;
        std::filesystem::path catalog;
        std::string catalog_revision;
    };
    /// @brief 解包后对象的允许字节范围，含格式允许的尾部填充。
    struct StreamExtent {
        std::size_t minimum, maximum;
        bool contains(std::size_t size) const {
            return minimum <= size && size <= maximum;
        }
    };
    bool decode_stream(ByteSpan,
        std::uint64_t,
        StreamExtent,
        const compression::Oodle &,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool decode_stream(ByteSpan,
        std::uint64_t,
        std::size_t,
        const compression::Oodle &,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    class Streams final {
    public:
        Streams() = default;
        static bool open(const std::filesystem::path &installation,
            Streams &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        // Checks the actual read files. ContentLease verifies the complete locked
        // package snapshot and membership again before any provider publication.
        bool read(std::uint64_t,
            std::size_t,
            const compression::Oodle &,
            StreamData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool cdn_entry(
            std::uint64_t, CdnEntry &operation_output, diagnostics::Failure &operation_failure, std::stop_token) const;
        /** @brief 按完整资源键取得本地 KAPI/XSUB 原生目录的解码长度。
         * @note 同键多个目录长度必须一致；不使用 XAnim wrapper 的未核验外流字段推定长度。
         */
        bool resource_size(std::uint64_t, std::size_t &, diagnostics::Failure &, std::stop_token) const;
        bool verify(diagnostics::Failure &operation_failure) const;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> leases() const;

    private:
        bool initialize(const std::filesystem::path &, diagnostics::Failure &operation_failure, std::stop_token);
        using Row = std::array<std::uint8_t, 20>;
        struct Index {
            std::vector<Row> rows;
        };
        struct Package {
            std::filesystem::path path;
            std::shared_ptr<const io::ReadOnlyFile> index, data;
            std::shared_ptr<const Index> entries;
            std::uint32_t kind = 0;
            /// @brief KAPI v23 索引头 +0x14，位置高字中用于选择 XSUB 的位数。
            std::uint32_t shard_bits = 0;
        };
        static bool read_index(const io::ReadOnlyFile &,
            const std::filesystem::path &,
            std::uint64_t,
            std::size_t,
            std::shared_ptr<const Index> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        std::filesystem::path root;
        std::vector<std::filesystem::path> paths;
        std::vector<Package> packages;
    };
} // namespace qcodex::asset_readers::ff24::native
