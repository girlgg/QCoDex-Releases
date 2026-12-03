#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
#include "streams.hpp"
#include <qcodex/compression/lz4.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <deque>
#include <format>
#include <mutex>
namespace qcodex::asset_readers::ff24::native {
    namespace {
        // Index rows have a fixed physical extent. Comparators and lookups read only
        // compile-time bounded fields, so they have no failure or cancellation path.
        template<std::size_t At> std::uint64_t row64(const std::array<std::uint8_t, 20> &row) {
            static_assert(At + 8 <= 20);
            std::uint64_t value = 0;
            for (std::size_t n = 0; n < 8; ++n) {
                value |= std::uint64_t(row[At + n]) << (n * 8);
            }
            return value;
        }

        bool read_bytes(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            const auto length = file.opened_observation().size;
            if (at > length || size > length - at) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_physical_extent_differs")};
                return false;
            }
            Bytes bytes(size);
            if (!file.read_into(at, std::as_writable_bytes(std::span(bytes)), operation_failure, cancel)) {
                return false;
            }

            operation_output = std::move(bytes);
            return true;
        }
        bool discover(const std::filesystem::path &root,
            std::vector<std::filesystem::path> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::vector<std::filesystem::path> paths;
            // 登记安装子目录时，流包直接位于该根；完整安装仍使用三个既有子目录。
            for (const auto name : {L"", L"cod23", L"zone", L"xpak_cache"}) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto dir = root / name;
                std::filesystem::file_status type;
                if (!io::query_link_status(dir, type, operation_failure)) {
                    return false;
                }
                if (!std::filesystem::exists(type)) {
                    continue;
                }
                if (!std::filesystem::is_directory(type) || std::filesystem::is_symlink(type)) {
                    operation_failure = diagnostics::Failure{"invalid_stream",
                        localization::message("message.streams.iw_ff24_stream_root_is_not_an_ordinary_directory")};
                    return false;
                }
                std::error_code error;
                std::filesystem::directory_iterator entries(dir, error), end;
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
                for (; entries != end; entries.increment(error)) {
                    if (error) {
                        operation_failure = diagnostics::Failure{
                            "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                        return false;
                    }
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &entry = *entries;
                    std::filesystem::file_status type;
                    if (!io::query_link_status(entry.path(), type, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_regular_file(type) && !std::filesystem::is_symlink(type) &&
                        (io::filename_equals(entry.path().extension(), L".xsub") ||
                            io::filename_equals(entry.path().extension(), L".xpak"))) {
                        std::filesystem::path path;
                        if (!io::resolve_path(entry.path(), path, operation_failure)) {
                            return false;
                        }
                        paths.push_back(std::move(path));
                    }
                }
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
            }
            std::ranges::sort(paths);
            if (paths.size() > 4096) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    localization::message("message.streams.iw_ff24_local_stream_package_count_exceeds_original_limit")};
                return false;
            }
            operation_output = std::move(paths);
            return true;
        }

        bool slice(ByteSpan b,
            std::size_t at,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            if (at > b.size() || size > b.size() - at) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_container_is_truncated")};
                return false;
            }
            operation_output = b.subspan(at, size);
            return true;
        }
    } // namespace
    bool Streams::read_index(const io::ReadOnlyFile &file,
        const std::filesystem::path &path,
        std::uint64_t offset,
        std::size_t size,
        std::shared_ptr<const Streams::Index> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        struct Remembered {
            std::filesystem::path path;
            std::string revision;
            std::shared_ptr<const Index> index;
        };
        static std::mutex mutex;
        static std::deque<Remembered> cache;
        const auto revision = file.opened_observation().revision_key();
        if (revision) {
            std::scoped_lock lock(mutex);
            for (const auto &old : cache) {
                if (old.path == path && old.revision == *revision) {
                    operation_output = old.index;
                    return true;
                }
            }
        }
        auto result = std::make_shared<Index>();
        Bytes raw;
        if (!read_bytes(file, offset, size, raw, operation_failure, cancel)) {
            return false;
        }
        result->rows.resize(size / 20);
        for (std::size_t n = 0; n < result->rows.size(); ++n) {
            if (!(n & 4095)) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            std::copy_n(raw.begin() + n * 20, 20, result->rows[n].begin());
        }
        std::ranges::sort(result->rows, {}, [](const auto &row) {
            return row64<0>(row);
        });
        if (!file.verify(operation_failure)) {
            return false;
        }

        if (revision && size <= 256 * 1024 * 1024) {
            std::scoped_lock lock(mutex);
            std::erase_if(cache, [&](const auto &old) {
                return old.path == path;
            });
            std::size_t bytes = 0;
            for (const auto &old : cache) {
                bytes += old.index->rows.capacity() * 20;
            }
            while (!cache.empty() && (cache.size() >= 4096 || bytes + size > 256 * 1024 * 1024)) {
                bytes -= cache.front().index->rows.capacity() * 20;
                cache.pop_front();
            }
            cache.push_back({path, *revision, result});
        }
        operation_output = std::move(result);
        return true;
    }
    bool Streams::open(const std::filesystem::path &installation,
        Streams &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Streams result;
        if (!result.initialize(installation, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Streams::initialize(
        const std::filesystem::path &installation, diagnostics::Failure &operation_failure, std::stop_token cancel) {
        std::filesystem::path root;
        if (!io::resolve_path(installation, root, operation_failure)) {
            return false;
        }
        this->root = std::move(root);
        std::vector<std::filesystem::path> paths;
        if (!discover(this->root, paths, operation_failure, cancel)) {
            return false;
        }
        this->paths = std::move(paths);
        std::size_t index_bytes = 0;
        for (const auto &path : this->paths) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            Package p;
            p.path = path;
            io::ReadOnlyFile read_2;
            if (!io::ReadOnlyFile::open(path, read_2, operation_failure)) {
                return false;
            }
            p.index = std::make_shared<io::ReadOnlyFile>(std::move(read_2));
            const auto size = p.index->opened_observation().size;
            Bytes h;
            if (!read_bytes(*p.index, 0, 0x7e8, h, operation_failure, cancel)) {
                return false;
            }
            std::uint32_t read_3;
            if (!u32(h, 0, read_3, operation_failure)) {
                return false;
            }
            bool condition_read_4 = static_cast<bool>(read_3 != 0x4950414b);
            if (!condition_read_4) {
                condition_read_4 = static_cast<bool>(h[6] != 23 || h[7]);
            }
            if (condition_read_4) {
                operation_failure = diagnostics::Failure{"unsupported_stream",
                    qcodex::localization::message("message.streams.iw_ff24_package_is_not_kapi_v23")};
                return false;
            }

            std::uint32_t read_5;
            if (!u32(h, 16, read_5, operation_failure)) {
                return false;
            }
            p.kind = read_5;
            bool condition_read_7 = static_cast<bool>(p.kind != 2);
            if (condition_read_7) {
                std::uint32_t read_6;
                if (!u32(h, 20, read_6, operation_failure)) {
                    return false;
                }
                condition_read_7 = static_cast<bool>(read_6);
            }
            bool condition_read_8 = static_cast<bool>(condition_read_7);
            if (!condition_read_8) {
                condition_read_8 = static_cast<bool>(p.kind < 1 || p.kind > 4);
            }
            if (condition_read_8) {
                operation_failure = diagnostics::Failure{"unsupported_stream",
                    qcodex::localization::message("message.streams.iw_ff24_kapi_data_kind_is_not_implemented")};
                return false;
            }

            std::uint64_t count;
            if (!u64(h, 0x7a0, count, operation_failure)) {
                return false;
            }
            std::uint64_t at;
            if (!u64(h, 0x7a8, at, operation_failure)) {
                return false;
            }
            std::uint64_t length;
            if (!u64(h, 0x7b0, length, operation_failure)) {
                return false;
            }
            if (at < 0x7e8 || at > size || length > size - at || count > UINT64_MAX / 20 || count * 20 != length) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_index_extent_differs")};
                return false;
            }
            if (length > 256 * 1024 * 1024 - index_bytes) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.streams.iw_ff24_aggregate_stream_index_exceeds_original_256_mib_limit")};
                return false;
            }
            index_bytes += static_cast<std::size_t>(length);
            bool condition_read_10 = static_cast<bool>(p.kind == 4);
            if (condition_read_10) {
                std::uint64_t read_9;
                if (!u64(h, 24, read_9, operation_failure)) {
                    return false;
                }
                condition_read_10 = static_cast<bool>(read_9 != size);
            }
            if (condition_read_10) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_cdn_declared_physical_length_differs")};
                return false;
            }

            std::shared_ptr<const Index> read_11;
            if (!read_index(*p.index, path, at, static_cast<std::size_t>(length), read_11, operation_failure, cancel)) {
                return false;
            }
            p.entries = std::move(read_11);
            if (p.kind == 3) {
                p.data = p.index;
            } else if (p.kind == 1) {
                auto data_path = path;
                data_path.replace_extension(L".xpakdata");
                std::filesystem::file_status type;
                if (!io::query_link_status(data_path, type, operation_failure)) {
                    return false;
                }
                if (std::filesystem::exists(type)) {
                    if (!std::filesystem::is_regular_file(type) || std::filesystem::is_symlink(type)) {
                        operation_failure = diagnostics::Failure{"invalid_stream",
                            localization::message("message.streams.iw_ff24_xpakdata_is_not_an_ordinary_file")};
                        return false;
                    }
                    io::ReadOnlyFile file;
                    if (!io::ReadOnlyFile::open(data_path, file, operation_failure)) {
                        return false;
                    }
                    p.data = std::make_shared<io::ReadOnlyFile>(std::move(file));
                }
            }

            packages.push_back(std::move(p));
        }
        return verify(operation_failure);
    }
    bool Streams::verify(diagnostics::Failure &operation_failure) const {
        for (const auto &p : packages) {
            if (!p.index->verify(operation_failure)) {
                return false;
            }

            if (p.data) {
                if (!p.data->verify(operation_failure)) {
                    return false;
                }
            }
            if (p.kind == 1) {
                auto path = p.path;
                path.replace_extension(L".xpakdata");
                std::filesystem::file_status status;
                if (!io::query_status(path, status, operation_failure)) {
                    return false;
                }
                if (std::filesystem::exists(status) != bool(p.data)) {
                    operation_failure = diagnostics::Failure{
                        "source_changed", localization::message("message.streams.iw_ff24_xpakdata_membership_changed")};
                    return false;
                }
            }
        }
        std::vector<std::filesystem::path> paths;
        if (!discover(this->root, paths, operation_failure, {})) {
            return false;
        }
        if (paths != this->paths) {
            operation_failure = diagnostics::Failure{
                "source_changed", localization::message("message.streams.iw_ff24_stream_package_membership_changed")};
            return false;
        }
        return true;
    }

    std::vector<std::shared_ptr<const io::ReadOnlyFile>> Streams::leases() const {
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> result;
        for (const auto &p : packages) {
            result.push_back(p.index);
            if (p.data && p.data != p.index) {
                result.push_back(p.data);
            }
        }
        return result;
    }
    bool Streams::cdn_entry(std::uint64_t key,
        CdnEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        std::optional<CdnEntry> found;
        for (const auto &p : packages) {
            if (p.kind == 4) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &rows = p.entries->rows;
                auto it = std::ranges::lower_bound(rows, key, {}, [](const auto &row) {
                    return row64<0>(row);
                });
                for (; it != rows.end() && row64<0>(*it) == key; ++it) {
                    const auto packed = row64<8>(*it);
                    CdnEntry e{key,
                        static_cast<std::size_t>((packed >> 1) & 0x3fffffff),
                        static_cast<std::uint8_t>(packed & 1),
                        p.path,
                        *p.index->opened_observation().revision_key()};
                    if (!e.size || e.size > 128 * 1024 * 1024) {
                        operation_failure = diagnostics::Failure{"invalid_stream",
                            qcodex::localization::message(
                                "message.streams.iw_ff24_cdn_wire_extent_exceeds_original_range")};
                        return false;
                    }
                    if (found && (found->size != e.size || found->flags != e.flags)) {
                        operation_failure = diagnostics::Failure{"ambiguous_stream",
                            qcodex::localization::message(
                                "message.streams.iw_ff24_complete_key_has_conflicting_cdn_descriptors")};
                        return false;
                    }
                    found = std::move(e);
                }
            }
        }
        if (!found) {
            operation_failure = diagnostics::Failure{"missing_cdn",
                qcodex::localization::message(
                    "message.streams.cdn_has_no_descriptor_for", {std::format("{:016x}", key)})};
            return false;
        }
        operation_output = *found;
        return true;
    }
    bool Streams::resource_size(
        std::uint64_t key, std::size_t &output, diagnostics::Failure &failure, std::stop_token stop) const {
        std::optional<std::size_t> found;
        for (const auto &package : packages) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (package.kind != 2 && package.kind != 3) {
                continue;
            }
            const auto &rows = package.entries->rows;
            auto at = std::ranges::lower_bound(rows, key, {}, [](const auto &row) {
                return row64<0>(row);
            });
            for (; at != rows.end() && row64<0>(*at) == key; ++at) {
                std::uint32_t logical;
                if (!u32(*at, 16, logical, failure)) {
                    return false;
                }
                if (!logical || logical > 512u * 1024u * 1024u) {
                    failure = {"invalid_stream", "FF24 resource index declares an invalid logical decoded size"};
                    return false;
                }
                if (found && *found != logical) {
                    failure = {
                        "ambiguous_stream", "FF24 complete resource key has conflicting native index logical sizes"};
                    return false;
                }
                found = logical;
            }
        }
        if (!found) {
            failure = {"missing_stream",
                std::format("FF24 resource {:016x} has no local KAPI/XSUB logical-size declaration", key)};
            return false;
        }
        output = *found;
        return true;
    }
    bool Streams::read(std::uint64_t key,
        std::size_t expected,
        const compression::Oodle &decoder,
        StreamData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if (!key || !expected || expected > 512 * 1024 * 1024) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message(
                    "message.streams.iw_ff24_stream_key_output_extent_exceeds_original_range")};
            return false;
        }
        std::optional<StreamData> found;
        bool cdn = false, indexed = false;
        for (const auto &p : packages) {
            if (p.kind == 2) {
                const auto &rows = p.entries->rows;
                auto it = std::ranges::lower_bound(rows, key, {}, [](const auto &row) {
                    return row64<0>(row);
                });
                for (; it != rows.end() && row64<0>(*it) == key; ++it) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    indexed = true;
                    const auto packed = row64<8>(*it);
                    const auto shard = packed >> 55;
                    std::string stem;
                    if (!io::encode_path(p.path.stem(), stem, operation_failure)) {
                        return false;
                    }
                    std::filesystem::path read_1;
                    if (!io::decode_path(std::format("{}-{:05}.xsub", stem, shard), read_1, operation_failure)) {
                        return false;
                    }
                    const auto path = p.path.parent_path() / std::move(read_1);
                    const auto data = std::ranges::find_if(packages, [&](const auto &d) {
                        return d.kind == 3 && d.path == path;
                    });
                    if (data == packages.end()) {
                        continue;
                    }
                    const auto &entries = data->entries->rows;
                    auto row = std::ranges::lower_bound(entries, key, {}, [](const auto &v) {
                        return row64<0>(v);
                    });
                    bool matched = false;
                    for (; row != entries.end() && row64<0>(*row) == key; ++row) {
                        if (row64<8>(*row) == (packed & ((1ull << 55) - 1)) &&
                            std::equal(row->begin() + 16, row->end(), it->begin() + 16)) {
                            matched = true;
                        }
                    }
                    if (!matched) {
                        operation_failure = diagnostics::Failure{"invalid_stream",
                            qcodex::localization::message(
                                "message.streams.iw_ff24_xpak_full_key_shard_location_differs_from_its_xsub_index")};
                        return false;
                    }
                }
            }
        }
        for (const auto &p : packages) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &rows = p.entries->rows;
            auto it = std::ranges::lower_bound(rows, key, {}, [](const auto &row) {
                return row64<0>(row);
            });
            for (; it != rows.end() && row64<0>(*it) == key; ++it) {
                indexed = true;
                if (p.kind == 4) {
                    cdn = true;
                    continue;
                }
                if (p.kind == 2 || !p.data) {
                    continue;
                }
                const auto packed = row64<8>(*it);
                const auto at = (packed >> 32) * 128;
                const auto length = (packed >> 1) & 0x3fffffff;
                if (length > 512 * 1024 * 1024) {
                    operation_failure = diagnostics::Failure{"invalid_stream",
                        qcodex::localization::message("message.streams.iw_ff24_stored_stream_exceeds_original_range")};
                    return false;
                }
                Bytes read_2;
                if (!read_bytes(*p.data, at, static_cast<std::size_t>(length), read_2, operation_failure, cancel)) {
                    return false;
                }
                Bytes bytes;
                if (!decode_stream(std::move(read_2), key, expected, decoder, bytes, operation_failure, cancel)) {
                    return false;
                }
                if (!p.data->verify(operation_failure)) {
                    return false;
                }

                if (p.index != p.data) {
                    if (!p.index->verify(operation_failure)) {
                        return false;
                    }
                }
                if (found && found->bytes != bytes) {
                    operation_failure = diagnostics::Failure{"ambiguous_stream",
                        qcodex::localization::message(
                            "message.streams.iw_ff24_complete_stream_key_has_conflicting_content")};
                    return false;
                }
                std::string read_3;
                if (!io::encode_path(p.path, read_3, operation_failure)) {
                    return false;
                }
                found = StreamData{std::move(bytes), std::format("{}#{:016x}", std::move(read_3), key)};
            }
        }
        if (!found) {
            operation_failure = diagnostics::Failure{cdn ? "missing_cdn" : "missing_stream",
                qcodex::localization::message("message.streams.iw_ff24_stream_is_absent_locally",
                    {std::format("{:016x}", key), indexed ? " (indexed)" : ""})};
            return false;
        }
        operation_output = std::move(*found);
        return true;
    }
    bool decode_stream(ByteSpan raw,
        std::uint64_t key,
        std::size_t expected,
        const compression::Oodle &decoder,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        return decode_stream(
            raw, key, StreamExtent{expected, expected}, decoder, operation_output, operation_failure, cancel);
    }

    bool decode_stream(ByteSpan raw,
        std::uint64_t key,
        StreamExtent extent,
        const compression::Oodle &decoder,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (raw.size() < 2 || raw[0] != 0x1d || raw[1] != 0xf0) {
            if (!extent.contains(raw.size())) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_raw_stream_length_differs")};
                return false;
            }
            operation_output = Bytes(raw.begin(), raw.end());
            return true;
        }
        Bytes output(extent.maximum, 0);
        std::vector<std::pair<std::size_t, std::size_t>> ranges, inputs;
        std::size_t segment = 0;
        while (segment < raw.size()) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            ByteSpan h;
            if (!slice(raw, segment, 23, h, operation_failure)) {
                return false;
            }
            bool condition_read_3 = static_cast<bool>(h[0] != 0x1d);
            if (!condition_read_3) {
                bool condition_read_2 = static_cast<bool>(h[1] != 0xf0);
                if (!condition_read_2) {
                    std::uint64_t read_1;
                    if (!u64(h, 2, read_1, operation_failure)) {
                        return false;
                    }
                    condition_read_2 = static_cast<bool>(read_1 != key);
                }
                condition_read_3 = static_cast<bool>(condition_read_2);
            }
            if (condition_read_3) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_segment_full_key_differs")};
                return false;
            }

            const auto count = h[22];
            if (!count) {
                break;
            }
            const auto table_end = segment + 23 + std::size_t(count) * 21;
            ByteSpan table;
            if (!slice(raw, segment + 23, std::size_t(count) * 21, table, operation_failure)) {
                return false;
            }
            auto end = table_end;
            for (std::size_t n = 0; n < count; ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto d = table.subspan(n * 21, 21);
                std::uint32_t packed;
                if (!u32(d, 1, packed, operation_failure)) {
                    return false;
                }
                std::uint32_t size;
                if (!u32(d, 5, size, operation_failure)) {
                    return false;
                }
                std::uint32_t read_4;
                if (!u32(d, 9, read_4, operation_failure)) {
                    return false;
                }
                const auto at = segment + read_4;
                std::uint32_t read_5;
                if (!u32(d, 13, read_5, operation_failure)) {
                    return false;
                }
                const auto out = std::size_t(read_5);
                if (at < table_end || !packed || !size || size > 16 * 1024 * 1024 || at > raw.size() ||
                    packed > raw.size() - at || out > extent.maximum || size > extent.maximum - out) {
                    operation_failure = diagnostics::Failure{"invalid_stream",
                        qcodex::localization::message("message.streams.iw_ff24_stream_block_extent_differs")};
                    return false;
                }
                if (ranges.size() >= 1000000) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message(
                            "message.streams.iw_ff24_stream_block_count_exceeds_original_limit")};
                    return false;
                }
                const auto data = raw.subspan(at, packed);
                Bytes bytes;
                switch (d[0]) {
                case 0: {
                    bytes.assign(data.begin(), data.end());
                    break;
                }
                case 3: {
                    std::vector<std::uint8_t> read_7;
                    if (!compression::decode_lz4(data, size, read_7, operation_failure, cancel)) {
                        return false;
                    }
                    bytes = std::move(read_7);
                    break;
                }
                case 6: {
                    std::vector<std::uint8_t> read_9;
                    if (!decoder.decompress(data, size, read_9, operation_failure, cancel)) {
                        return false;
                    }
                    bytes = std::move(read_9);
                    break;
                }
                default: {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.streams.iw_ff24_stream_codec_is_not_implemented", {d[0]})};
                    return false;
                }
                }
                if (bytes.size() != size) {
                    operation_failure = diagnostics::Failure{"invalid_stream",
                        qcodex::localization::message("message.streams.iw_ff24_decoded_stream_block_length_differs")};
                    return false;
                }
                std::copy(bytes.begin(), bytes.end(), output.begin() + out);
                ranges.emplace_back(out, out + size);
                inputs.emplace_back(at, at + packed);
                end = (std::max)(end, at + packed);
            }
            segment = (end + 127) / 128 * 128;
        }
        std::ranges::sort(ranges);
        std::ranges::sort(inputs);
        for (std::size_t n = 1; n < inputs.size(); ++n) {
            if (inputs[n - 1].second > inputs[n].first) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_input_blocks_overlap")};
                return false;
            }
        }
        std::size_t covered = 0;
        for (const auto &[at, end] : ranges) {
            if (at != covered) {
                operation_failure = diagnostics::Failure{"invalid_stream",
                    qcodex::localization::message("message.streams.iw_ff24_stream_output_has_gaps_or_overlaps")};
                return false;
            }
            covered = end;
        }
        if (!extent.contains(covered)) {
            operation_failure = diagnostics::Failure{"invalid_stream",
                qcodex::localization::message("message.streams.iw_ff24_stream_decoded_extent_differs")};
            return false;
        }
        output.resize(covered);
        operation_output = std::move(output);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
