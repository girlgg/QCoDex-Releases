#include <qcodex/compression/zip.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <zlib.h>

namespace qcodex::compression {
    namespace {
        unsigned le16(std::span<const std::byte> bytes, std::size_t offset) {
            return std::to_integer<unsigned>(bytes[offset]) | (std::to_integer<unsigned>(bytes[offset + 1]) << 8);
        }

        std::uint32_t le32(std::span<const std::byte> bytes, std::size_t offset) {
            return le16(bytes, offset) | (le16(bytes, offset + 2) << 16);
        }

        bool invalid(diagnostics::Failure &failure, const char *message) {
            failure = {"invalid_zip", message};
            return false;
        }
    }

    bool read_zip_directory(const io::ReadOnlyFile &file,
        std::vector<ZipEntry> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        constexpr std::size_t end_size = 22, entry_size = 46;
        const auto size = file.opened_observation().size;
        if (size < end_size) {
            return invalid(failure, "ZIP is missing its end record");
        }
        const auto tail_size = static_cast<std::size_t>((std::min)(size, std::uint64_t{end_size + 65535}));
        std::vector<std::byte> tail;
        if (!file.read_bytes(size - tail_size, tail_size, tail, failure, stop)) {
            return false;
        }
        auto end = tail_size - end_size;
        while (le32(tail, end) != 0x06054b50u || le16(tail, end + 20) != tail_size - end - end_size) {
            if (end == 0) {
                return invalid(failure, "ZIP end record was not found");
            }
            --end;
        }
        const auto count = le16(tail, end + 10);
        const auto bytes = le32(tail, end + 12);
        const auto offset = le32(tail, end + 16);
        if (le16(tail, end + 4) || le16(tail, end + 6) || le16(tail, end + 8) != count || count == 65535 ||
            bytes > 4u * 1024 * 1024 || bytes < count * entry_size ||
            std::uint64_t{offset} + bytes != size - tail_size + end) {
            return invalid(failure, "ZIP central directory is unsupported or exceeds its limits");
        }
        std::vector<std::byte> directory;
        if (!file.read_bytes(offset, bytes, directory, failure, stop)) {
            return false;
        }
        std::vector<ZipEntry> entries;
        entries.reserve(count);
        std::size_t at = 0;
        for (unsigned i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (directory.size() - at < entry_size || le32(directory, at) != 0x02014b50u) {
                return invalid(failure, "Invalid ZIP central directory entry");
            }
            const auto length = le16(directory, at + 28);
            const auto record_size = entry_size + length + le16(directory, at + 30) + le16(directory, at + 32);
            const auto local = le32(directory, at + 42);
            const auto compressed = le32(directory, at + 20);
            const auto size = le32(directory, at + 24);
            if (!length || record_size > directory.size() - at || le16(directory, at + 34) ||
                std::uint64_t{local} + 30 + compressed > offset || size == UINT32_MAX) {
                return invalid(failure, "ZIP entry extends beyond the archive data");
            }
            entries.push_back({std::string(reinterpret_cast<const char *>(directory.data() + at + entry_size), length),
                local,
                compressed,
                size,
                le32(directory, at + 16),
                static_cast<std::uint16_t>(le16(directory, at + 10)),
                static_cast<std::uint16_t>(le16(directory, at + 8))});
            at += record_size;
        }
        if (at != directory.size()) {
            return invalid(failure, "Unexpected data in ZIP central directory");
        }
        output = std::move(entries);
        return true;
    }

    bool read_zip_entry(const io::ReadOnlyFile &file,
        const ZipEntry &entry,
        std::vector<std::byte> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::array<std::byte, 30> header{};
        if (!file.read_into(entry.local_offset, header, failure, stop)) {
            return false;
        }
        const auto length = le16(header, 26);
        if (le32(header, 0) != 0x04034b50u || length != entry.name.size() || le16(header, 8) != entry.method ||
            le16(header, 6) != entry.flags || (entry.flags & 0x41u) || (entry.method != 0 && entry.method != 8)) {
            return invalid(failure, "ZIP entry type or local header is unsupported");
        }
        const auto name_offset = std::uint64_t{entry.local_offset} + header.size();
        std::vector<std::byte> name;
        if (!file.read_bytes(name_offset, length, name, failure, stop)) {
            return false;
        }
        if (std::string_view(reinterpret_cast<const char *>(name.data()), name.size()) != entry.name) {
            return invalid(failure, "ZIP filename differs from the central directory");
        }
        std::vector<std::byte> data;
        if (!file.read_bytes(name_offset + length + le16(header, 28), entry.compressed_size, data, failure, stop)) {
            return false;
        }
        if (entry.method == 8) {
            std::vector<std::byte> decoded((std::max)(entry.size, 1u));
            z_stream stream{};
            stream.next_in = reinterpret_cast<Bytef *>(data.data());
            stream.avail_in = entry.compressed_size;
            stream.next_out = reinterpret_cast<Bytef *>(decoded.data());
            stream.avail_out = static_cast<uInt>(decoded.size());
            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
                return invalid(failure, "Could not initialize ZIP deflate decoder");
            }
            const auto result = inflate(&stream, Z_FINISH);
            inflateEnd(&stream);
            if (result != Z_STREAM_END || stream.total_in != entry.compressed_size || stream.total_out != entry.size) {
                return invalid(failure, "ZIP entry length differs from its deflate stream");
            }
            decoded.resize(entry.size);
            data = std::move(decoded);
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (data.size() != entry.size || crc32(0, reinterpret_cast<const Bytef *>(data.data()), entry.size) != entry.crc) {
            return invalid(failure, "ZIP entry size or CRC differs from the central directory");
        }
        output = std::move(data);
        return true;
    }
}
