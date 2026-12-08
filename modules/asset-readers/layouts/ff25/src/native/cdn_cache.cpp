#include <qcodex/io/file_lock.hpp>
#include <qcodex/localization/message.hpp>
// KAPI type 1 cache pairs.
#include "cdn_cache.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <winioctl.h>
#include <algorithm>
#include <functional>
#include <charconv>
#include <condition_variable>
#include <chrono>
#include <deque>
#include <format>
#include <map>
#include <mutex>
#define XXH_INLINE_ALL
#include <xxhash.h>

namespace qcodex::asset_readers::ff25::native::cdn_cache::storage {
    /// @brief 回执内的来源身份；保留未知扩展，完整身份比较不会将其误认为当前请求。
    struct ReceiptIdentity : Identity {
        std::map<std::string, glz::raw_json, std::less<>> extra;
    };
    /// @brief 已发布原始/解码字节的回执；offset/decoded_size 均以字节计。
    struct Receipt {
        std::uint64_t offset = 0;
        ReceiptIdentity entry;
        std::string url;
        std::uint64_t decoded_size = 0;
        std::string wire_sha256, decoded_sha256;
        std::map<std::string, glz::raw_json, std::less<>> extra;
    };
    struct Document {
        std::vector<Receipt> objects;
        std::string schema;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::cdn_cache::storage::ReceiptIdentity> {
    using T = qcodex::asset_readers::ff25::native::cdn_cache::storage::ReceiptIdentity;
    static constexpr auto value = glz::object("catalog",
        &T::catalog,
        "catalog_sha256",
        &T::catalog_sha256,
        "family",
        &T::family,
        "flags",
        qcodex::serialization::IntegerField<&T::flags>::value,
        "format_version",
        &T::format_version,
        "key",
        &T::key,
        "provider",
        &T::provider,
        "size",
        qcodex::serialization::IntegerField<&T::size>::value);
    static constexpr auto unknown_read = &T::extra;
    static constexpr auto unknown_write = &T::extra;
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::cdn_cache::storage::Receipt> {
    using T = qcodex::asset_readers::ff25::native::cdn_cache::storage::Receipt;
    static constexpr auto value = glz::object("decoded_sha256",
        &T::decoded_sha256,
        "decoded_size",
        qcodex::serialization::IntegerField<&T::decoded_size>::value,
        "entry",
        &T::entry,
        "offset",
        qcodex::serialization::IntegerField<&T::offset>::value,
        "url",
        &T::url,
        "wire_sha256",
        &T::wire_sha256);
    static constexpr auto unknown_read = &T::extra;
    static constexpr auto unknown_write = &T::extra;
};
namespace qcodex::asset_readers::ff25::native::cdn_cache {

    namespace {
        using namespace fastfile;
        using storage::Receipt;
        constexpr std::size_t header_size = 0x7e8, index_size = 0x88000, bank_a = 0x8000, bank_b = 0x48000,
                              bank_size = 0x40000, max_rows = bank_size / 20;
        constexpr auto schema = "qcodex.kapi-cache-receipts/1";
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_cdn_cache", std::move(message)};
        }
        diagnostics::Failure io_failure(std::error_code error) {
            return {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
        }
        bool bytes(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Bytes out(size);
            if (!file.read_into(at, std::as_writable_bytes(std::span(out)), operation_failure, stop)) {
                return false;
            }

            operation_output = std::move(out);
            return true;
        }
        bool digest(ByteSpan data,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(data), hash_value, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        void put(Bytes &data, std::size_t at, std::uint64_t value, unsigned size = 8) {
            for (unsigned i = 0; i < size; ++i) {
                data.at(at + i) = static_cast<std::uint8_t>(value >> (i * 8));
            }
        }
        /// @brief 旧收据身份以整份目录摘要编码；兼容读取仍核对完整 CDN 对象描述及内容。
        bool same_identity(const Identity &stored, const Identity &current) {
            if (stored == current) {
                return true;
            }
            const bool legacy =
                stored.catalog_sha256.size() == 64 && std::ranges::all_of(stored.catalog_sha256, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            });
            return legacy && stored.catalog == current.catalog && stored.family == current.family &&
                stored.flags == current.flags && stored.format_version == current.format_version &&
                stored.key == current.key && stored.provider == current.provider && stored.size == current.size;
        }
        bool index_digest(
            ByteSpan rows, Bytes &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) {
            Bytes raw(8);
            put(raw, 0, XXH64(rows.data(), rows.size(), 0));
            std::string hash;
            if (!digest(raw, hash, operation_failure, stop)) {
                return false;
            }
            Bytes result(32);
            const auto hex = [](char c) {
                return c <= '9' ? c - '0' : c - 'a' + 10;
            };
            for (std::size_t i = 0; i < 32; ++i) {
                result[i] = static_cast<std::uint8_t>((hex(hash[i * 2]) << 4) | hex(hash[i * 2 + 1]));
            }
            operation_output = std::move(result);
            return true;
        }
        std::filesystem::path sibling(std::filesystem::path path, const wchar_t *extension) {
            path.replace_extension(extension);
            return path;
        }
        struct Row {
            std::uint64_t key = 0, packed = 0;
            std::uint32_t decoded = 0;
            std::uint64_t offset() const {
                return (packed >> 32) * 128;
            }
            std::size_t size() const {
                return (packed >> 1) & 0x3fffffff;
            }
        };
        struct Index {
            Bytes header;
            std::vector<Row> rows;
        };
        struct Metadata {
            std::map<std::uint64_t, Receipt> objects;
        };
        template<class T> struct Remembered {
            std::string revision;
            std::shared_ptr<const T> value;
            std::size_t bytes = 0;
        };
        std::mutex cache_mutex;
        std::map<std::filesystem::path, Remembered<Index>> indices;
        std::map<std::filesystem::path, Remembered<Metadata>> receipts;

        bool index(const std::shared_ptr<io::ReadOnlyFile> &file,
            std::shared_ptr<const Index> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto revision = file->opened_observation().revision_key();
            if (revision) {
                const std::lock_guard lock(cache_mutex);
                const auto old = indices.find(file->path());
                if (old != indices.end() && old->second.revision == *revision) {
                    operation_output = old->second.value;
                    return true;
                }
            }
            if (file->opened_observation().size != index_size) {
                operation_failure = invalid(localization::message("message.cdn-cache.kapi_cache_index_size_differs"));
                return false;
            }
            auto out = std::make_shared<Index>();
            Bytes header;
            if (!bytes(*file, 0, header_size, header, operation_failure, stop)) {
                return false;
            }
            out->header = std::move(header);
            const auto &h = out->header;
            std::uint64_t count;
            if (!u64(h, 0x7a0, count, operation_failure)) {
                return false;
            }
            std::uint64_t at;
            if (!u64(h, 0x7a8, at, operation_failure)) {
                return false;
            }
            std::uint64_t size;
            if (!u64(h, 0x7b0, size, operation_failure)) {
                return false;
            }
            std::uint64_t kind;
            if (!u64(h, 16, kind, operation_failure)) {
                return false;
            }
            std::uint64_t length;
            if (!u64(h, 24, length, operation_failure)) {
                return false;
            }
            std::uint64_t published_count;
            if (!u64(h, 0x788, published_count, operation_failure)) {
                return false;
            }
            if (!std::equal(
                    h.begin(), h.begin() + 8, std::array<std::uint8_t, 8>{'K', 'A', 'P', 'I', 3, 0, 23, 0}.begin()) ||
                kind != 1 || length != index_size || count > max_rows || published_count != count ||
                size != count * 20 || (at != bank_a && at != bank_b)) {
                operation_failure =
                    invalid(localization::message("message.cdn-cache.kapi_cache_header_or_bank_differs"));
                return false;
            }
            Bytes raw;
            if (!bytes(*file, at, static_cast<std::size_t>(size), raw, operation_failure, stop)) {
                return false;
            }
            Bytes hash;
            if (!index_digest(raw, hash, operation_failure, stop)) {
                return false;
            }
            if (!std::equal(hash.begin(), hash.end(), h.begin() + 0x130)) {
                operation_failure = invalid(localization::message("message.cdn-cache.kapi_cache_index_digest_differs"));
                return false;
            }
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint64_t key;
                if (!u64(raw, n * 20, key, operation_failure)) {
                    return false;
                }
                std::uint64_t packed;
                if (!u64(raw, n * 20 + 8, packed, operation_failure)) {
                    return false;
                }
                std::uint32_t decoded;
                if (!u32(raw, n * 20 + 16, decoded, operation_failure)) {
                    return false;
                }
                Row row{key, packed, decoded};
                if (!row.size() || !row.decoded || row.offset() % 4096 ||
                    (!out->rows.empty() && row.key < out->rows.back().key)) {
                    operation_failure = invalid(localization::message("message.cdn-cache.kapi_cache_row_differs"));
                    return false;
                }
                out->rows.push_back(row);
            }
            if (!file->verify(operation_failure)) {
                return false;
            }

            if (revision) {
                const std::lock_guard lock(cache_mutex);
                indices[file->path()] = {*revision, out, raw.size()};
            }
            operation_output = std::move(out);
            return true;
        }
        bool metadata(const std::shared_ptr<io::ReadOnlyFile> &file,
            std::shared_ptr<const Metadata> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto revision = file->opened_observation().revision_key();
            if (revision) {
                const std::lock_guard lock(cache_mutex);
                const auto old = receipts.find(file->path());
                if (old != receipts.end() && old->second.revision == *revision) {
                    operation_output = old->second.value;
                    return true;
                }
            }
            const auto size = file->opened_observation().size;
            if (size > SIZE_MAX) {
                operation_failure = invalid("KAPI receipts exceed addressable memory");
                return false;
            }
            Bytes raw;
            if (!bytes(*file, 0, static_cast<std::size_t>(size), raw, operation_failure, stop)) {
                return false;
            }
            storage::Document document;
            const auto input = std::string_view(reinterpret_cast<const char *>(raw.data()), raw.size());
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, input)) {
                operation_failure = invalid(glz::format_error(error, input));
                return false;
            }
            if (document.schema != schema || document.objects.size() > max_rows) {
                operation_failure =
                    invalid(localization::message("message.cdn-cache.kapi_receipt_schema_or_capacity_differs"));
                return false;
            }
            auto out = std::make_shared<Metadata>();
            for (auto &receipt : document.objects) {
                const auto offset = receipt.offset;
                out->objects[offset] = std::move(receipt);
            }
            if (!file->verify(operation_failure)) {
                return false;
            }

            if (revision) {
                const std::lock_guard lock(cache_mutex);
                receipts[file->path()] = {*revision, out, static_cast<std::size_t>(size)};
            }
            operation_output = std::move(out);
            return true;
        }
        bool packages(const std::filesystem::path &directory,
            bool owned,
            std::vector<std::filesystem::path> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::vector<std::filesystem::path> paths;
            std::filesystem::file_status status;
            if (!io::query_status(directory, status, operation_failure)) {
                return false;
            }
            if (!std::filesystem::exists(status)) {
                operation_output = std::move(paths);
                return true;
            }
            std::error_code error;
            std::filesystem::directory_iterator entries(directory, error), end;
            if (error) {
                operation_failure = io_failure(error);
                return false;
            }
            for (; entries != end; entries.increment(error)) {
                if (error) {
                    operation_failure = io_failure(error);
                    return false;
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &f = *entries;
                std::filesystem::file_status type;
                if (!io::query_link_status(f.path(), type, operation_failure)) {
                    return false;
                }
                if (!std::filesystem::is_regular_file(type) || std::filesystem::is_symlink(type) ||
                    !io::filename_equals(f.path().extension(), L".xpak")) {
                    continue;
                }
                if (owned) {
                    std::string name;
                    if (!io::encode_path(f.path().filename(), name, operation_failure)) {
                        return false;
                    }
                    if (!name.starts_with("cache_")) {
                        continue;
                    }
                }
                paths.push_back(f.path());
            }
            if (error) {
                operation_failure = io_failure(error);
                return false;
            }
            std::ranges::sort(paths);
            operation_output = std::move(paths);
            return true;
        }
        /** @brief 仅接收当前已完成的下载；span 借用到对应 publish 同步返回。 */
        struct Pending {
            Descriptor descriptor;
            ByteSpan wire, decoded;
            std::stop_token stop;
            bool done = false, success = false;
            diagnostics::Failure failure;
        };
        /** @brief 同目录调用在有限窗口合包；当前调用者执行写入，不等待未来任务或占用额外线程。 */
        struct Publications {
            std::mutex mutex;
            std::condition_variable changed;
            std::deque<std::shared_ptr<Pending>> ready;
            bool writing = false;
        };
        std::mutex publications_mutex;
        std::map<std::filesystem::path, std::weak_ptr<Publications>> publications;

        void cache_context(
            diagnostics::Failure &failure, std::string_view operation, const std::filesystem::path &path) {
            std::string name;
            diagnostics::Failure ignored;
            if (!io::encode_path(path, name, ignored)) {
                name = "<unencodable path>";
            }
            failure.message = localization::Text(std::format("{} [{}]: ", operation, name)) + failure.message;
        }
        /** @brief 本次独占的新包；索引发布前失败时仅删除本次创建的文件。中断残留没有 .xpak 入口。 */
        struct Unpublished {
            std::vector<std::filesystem::path> files;
            std::filesystem::path staging_directory;
            bool committed = false;
            ~Unpublished() {
                if (!committed) {
                    for (const auto &path : files) {
                        DeleteFileW(path.c_str());
                    }
                }
                if (!staging_directory.empty()) {
                    RemoveDirectoryW(staging_directory.c_str());
                }
            }
        };
        /** @brief 仅对私有暂存索引启用卷的透明压缩或稀疏分配；逻辑原生字节和统一解析格式不变。 */
        bool write_index(const std::filesystem::path &path,
            ByteSpan native,
            std::size_t count,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto handle = CreateFileW(
                path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (handle == INVALID_HANDLE_VALUE) {
                failure = io_failure(std::error_code(static_cast<int>(GetLastError()), std::system_category()));
                cache_context(failure, "create staged native index", path);
                return false;
            }
            DWORD received = 0;
            USHORT compression = COMPRESSION_FORMAT_DEFAULT;
            const bool compressed =
                DeviceIoControl(
                    handle, FSCTL_SET_COMPRESSION, &compression, sizeof(compression), nullptr, 0, &received, nullptr) !=
                0;
            if (!compressed && !DeviceIoControl(handle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &received, nullptr)) {
                // 卷不支持透明压缩或稀疏文件时仍写相同的完整原生格式。
                CloseHandle(handle);
                DeleteFileW(path.c_str());
                return io::publish_new_atomically(
                    path, [&](const io::StreamWriter &write, diagnostics::Failure &issue) {
                    return write(std::as_bytes(native), issue);
                }, failure, stop);
            }
            const auto write = [&](std::uint64_t offset, ByteSpan bytes) {
                LARGE_INTEGER at;
                at.QuadPart = static_cast<LONGLONG>(offset);
                DWORD written = 0;
                if (!SetFilePointerEx(handle, at, nullptr, FILE_BEGIN) ||
                    !WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)) {
                    return false;
                }
                if (written != bytes.size()) {
                    SetLastError(ERROR_WRITE_FAULT);
                    return false;
                }
                return true;
            };
            LARGE_INTEGER length;
            length.QuadPart = index_size;
            const bool written = SetFilePointerEx(handle, length, nullptr, FILE_BEGIN) && SetEndOfFile(handle) &&
                (compressed
                        ? write(0, native)
                        : write(0, native.first(header_size)) && write(bank_a, native.subspan(bank_a, count * 20))) &&
                FlushFileBuffers(handle);
            const auto error = GetLastError();
            const bool closed = CloseHandle(handle) != 0;
            if (!written || !closed) {
                failure = io_failure(
                    std::error_code(static_cast<int>(written ? GetLastError() : error), std::system_category()));
                cache_context(failure, "write/flush/close staged native index", path);
                DeleteFileW(path.c_str());
                return false;
            }
            if (stop.stop_requested()) {
                DeleteFileW(path.c_str());
                failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }
        bool publish_batch(const std::filesystem::path &directory,
            const std::vector<std::shared_ptr<Pending>> &batch,
            diagnostics::Failure &failure) {
            std::stop_source cancellation;
            std::vector<std::unique_ptr<std::stop_callback<std::function<void()>>>> cancellations;
            for (const auto &item : batch) {
                cancellations.push_back(std::make_unique<std::stop_callback<std::function<void()>>>(item->stop, [&] {
                    if (std::ranges::all_of(batch, [](const auto &entry) {
                        return entry->stop.stop_requested();
                    })) {
                        cancellation.request_stop();
                    }
                }));
            }
            const auto stop = cancellation.get_token();
            std::error_code error;
            std::filesystem::create_directories(directory, error);
            if (error) {
                failure = io_failure(error);
                cache_context(failure, "create native cache directory", directory);
                return false;
            }
            // 跨进程锁只覆盖回执复核、封包与发布，不覆盖 HTTP、解码或 GPU 工作。
            io::FileLock writer;
            if (!io::FileLock::acquire(directory / L"writer.lock", writer, failure, stop)) {
                cache_context(failure, "lock native cache publication", directory / L"writer.lock");
                return false;
            }
            std::vector<std::filesystem::path> paths;
            if (!packages(directory, true, paths, failure, stop)) {
                return false;
            }
            std::vector<Receipt> existing;
            for (const auto &path : paths) {
                io::ReadOnlyFile index_input;
                if (!io::ReadOnlyFile::open(path, index_input, failure)) {
                    cache_context(failure, "open published native cache index", path);
                    return false;
                }
                auto index_file = std::make_shared<io::ReadOnlyFile>(std::move(index_input));
                std::shared_ptr<const Index> table;
                if (!index(index_file, table, failure, stop)) {
                    cache_context(failure, "read published native cache index", path);
                    return false;
                }
                const bool relevant = std::ranges::any_of(batch, [&](const auto &item) {
                    const auto &d = item->descriptor;
                    const auto row = std::ranges::lower_bound(table->rows, d.key, {}, &Row::key);
                    return row != table->rows.end() && row->key == d.key;
                });
                if (!relevant) {
                    continue;
                }
                io::ReadOnlyFile input;
                if (!io::ReadOnlyFile::open(sibling(path, L".meta"), input, failure)) {
                    cache_context(failure, "open published native cache receipts", sibling(path, L".meta"));
                    return false;
                }
                auto file = std::make_shared<io::ReadOnlyFile>(std::move(input));
                std::shared_ptr<const Metadata> meta;
                if (!metadata(file, meta, failure, stop)) {
                    cache_context(failure, "read published native cache receipts", file->path());
                    return false;
                }
                for (const auto &[offset, receipt] : meta->objects) {
                    existing.push_back(receipt);
                }
            }
            std::vector<std::shared_ptr<Pending>> objects;
            std::vector<std::pair<std::shared_ptr<Pending>, std::shared_ptr<Pending>>> duplicates;
            storage::Document document{{}, schema};
            std::uint64_t extent = 0;
            for (const auto &item : batch) {
                if (item->stop.stop_requested()) {
                    item->failure = diagnostics::cancellation_failure();
                    continue;
                }
                const auto &d = item->descriptor;
                std::string wire_hash, decoded_hash;
                if (!digest(item->wire, wire_hash, item->failure, item->stop) ||
                    !digest(item->decoded, decoded_hash, item->failure, item->stop)) {
                    continue;
                }
                const auto old = std::ranges::find_if(existing, [&](const Receipt &receipt) {
                    return receipt.entry.extra.empty() && same_identity(receipt.entry, d.identity) &&
                        receipt.url == d.url;
                });
                if (old != existing.end()) {
                    if (old->wire_sha256 != wire_hash || old->decoded_sha256 != decoded_hash ||
                        old->decoded_size != d.decoded_size) {
                        item->failure = {"ambiguous_stream", "Published native cache differs from downloaded object"};
                    } else {
                        item->success = true;
                    }
                    continue;
                }
                const auto same = std::ranges::find_if(objects, [&](const auto &previous) {
                    return previous->descriptor.identity == d.identity && previous->descriptor.url == d.url;
                });
                if (same != objects.end()) {
                    if (!std::ranges::equal((*same)->wire, item->wire) ||
                        !std::ranges::equal((*same)->decoded, item->decoded)) {
                        item->failure = {"ambiguous_stream", "Concurrent native cache objects disagree"};
                    } else {
                        duplicates.emplace_back(item, *same);
                    }
                    continue;
                }
                objects.push_back(item);
                Receipt receipt{extent, {d.identity, {}}, d.url, d.decoded_size, wire_hash, decoded_hash, {}};
                document.objects.push_back(std::move(receipt));
                extent = (extent + item->wire.size() + 4095) & ~std::uint64_t{4095};
            }
            if (objects.empty()) {
                return true;
            }
            // 保留原生固定索引布局；每包最多 64 MiB（单个原生对象可超过此软目标）。
            Bytes native(index_size);
            std::copy_n(std::array<std::uint8_t, 8>{'K', 'A', 'P', 'I', 3, 0, 23, 0}.begin(), 8, native.begin());
            put(native, 8, 1, 4);
            put(native, 16, 1);
            put(native, 24, index_size);
            put(native, 0x788, objects.size());
            put(native, 0x798, extent);
            put(native, 0x7a0, objects.size());
            put(native, 0x7a8, bank_a);
            put(native, 0x7b0, objects.size() * 20);
            put(native, 0x7c0, bank_a);
            put(native, 0x7d8, bank_a);
            std::vector<Row> rows;
            for (std::size_t n = 0; n < objects.size(); ++n) {
                const auto &d = objects[n]->descriptor;
                rows.push_back({d.key,
                    ((document.objects[n].offset / 128) << 32) | (std::uint64_t(d.wire_size) << 1) | d.flags,
                    static_cast<std::uint32_t>(d.decoded_size)});
            }
            std::ranges::sort(rows, {}, &Row::key);
            for (std::size_t n = 0; n < rows.size(); ++n) {
                put(native, bank_a + n * 20, rows[n].key);
                put(native, bank_a + n * 20 + 8, rows[n].packed);
                put(native, bank_a + n * 20 + 16, rows[n].decoded, 4);
            }
            Bytes hash;
            if (!index_digest(ByteSpan(native).subspan(bank_a, rows.size() * 20), hash, failure, {})) {
                return false;
            }
            std::copy(hash.begin(), hash.end(), native.begin() + 0x130);
            std::string text;
            if (const auto json_error = glz::write<serialization::JsonWriteOptions{}>(document, text)) {
                failure = invalid(glz::format_error(json_error, text));
                return false;
            }
            std::uint32_t next_segment = 1;
            for (const auto &published : paths) {
                std::string name;
                if (!io::encode_path(published.filename(), name, failure)) {
                    return false;
                }
                if (name.starts_with("cache_") && name.ends_with("_2.xpak")) {
                    std::uint32_t number = 0;
                    const auto digits = std::string_view(name).substr(6, name.size() - 13);
                    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), number);
                    if (parsed.ec == std::errc{} && parsed.ptr == digits.data() + digits.size()) {
                        if (number == UINT32_MAX) {
                            failure = invalid(
                                localization::message("message.cdn-cache.owned_kapi_segment_numbers_exhausted"));
                            return false;
                        }
                        next_segment = (std::max)(next_segment, number + 1);
                    }
                }
            }
            std::filesystem::path path;
            for (std::uint32_t n = next_segment;; ++n) {
                std::filesystem::path name;
                if (!io::decode_path(std::format("cache_{:08}_2.xpak", n), name, failure)) {
                    return false;
                }
                auto candidate = directory / name;
                bool occupied = false;
                for (const auto *extension : {L".xpak", L".xpakdata", L".meta"}) {
                    std::filesystem::file_status status;
                    if (!io::query_link_status(sibling(candidate, extension), status, failure)) {
                        return false;
                    }
                    occupied = occupied || std::filesystem::exists(status);
                }
                std::filesystem::file_status staging_status;
                if (!io::query_link_status(
                        directory / (L".staging-" + candidate.stem().native()), staging_status, failure)) {
                    return false;
                }
                if (!occupied && !std::filesystem::exists(staging_status)) {
                    path = std::move(candidate);
                    break;
                }
                if (n == UINT32_MAX) {
                    failure = invalid(localization::message("message.cdn-cache.owned_kapi_segment_numbers_exhausted"));
                    return false;
                }
            }
            Unpublished publication;
            publication.staging_directory = directory / (L".staging-" + path.stem().native());
            if (!std::filesystem::create_directory(publication.staging_directory, error)) {
                failure = io_failure(error ? error : std::make_error_code(std::errc::file_exists));
                cache_context(failure, "create private native staging package", publication.staging_directory);
                return false;
            }
            const auto staged_index = publication.staging_directory / path.filename();
            const auto data_path = sibling(staged_index, L".xpakdata");
            const auto meta_path = sibling(staged_index, L".meta");
            // 三件套全部在不参与枚举的子目录写完、flush、关闭和核验，再逐文件发布。
            if (!io::publish_new_atomically(data_path, [&](const io::StreamWriter &write, diagnostics::Failure &issue) {
                const Bytes padding(4096);
                for (const auto &item : objects) {
                    if (!write(std::as_bytes(item->wire), issue)) {
                        return false;
                    }
                    const auto tail = (4096 - item->wire.size() % 4096) % 4096;
                    if (tail && !write(std::as_bytes(std::span(padding).first(tail)), issue)) {
                        return false;
                    }
                }
                return true;
            }, failure, stop)) {
                cache_context(failure, "stage/flush/publish native cache data", data_path);
                return false;
            }
            publication.files.push_back(data_path);
            if (!io::publish_new_atomically(meta_path, [&](const io::StreamWriter &write, diagnostics::Failure &issue) {
                return write(std::as_bytes(std::span(text)), issue);
            }, failure, stop)) {
                cache_context(failure, "stage/flush/publish native cache receipts", meta_path);
                return false;
            }
            publication.files.push_back(meta_path);
            // 使用同一原生索引和回执解析器核验封包；校验句柄在正式索引提交前释放。
            if (!write_index(staged_index, native, objects.size(), failure, stop)) {
                cache_context(failure, "stage/flush native cache index", staged_index);
                return false;
            }
            publication.files.push_back(staged_index);
            const bool verified = [&](diagnostics::Failure &issue) {
                io::ReadOnlyFile index_input, data_input, meta_input;
                if (!io::ReadOnlyFile::open(staged_index, index_input, issue)) {
                    return false;
                }
                auto index_file = std::make_shared<io::ReadOnlyFile>(std::move(index_input));
                std::shared_ptr<const Index> parsed_index;
                if (!index(index_file, parsed_index, issue, stop)) {
                    return false;
                }
                if (!io::ReadOnlyFile::open(data_path, data_input, issue) ||
                    !io::ReadOnlyFile::open(meta_path, meta_input, issue)) {
                    return false;
                }
                auto meta_file = std::make_shared<io::ReadOnlyFile>(std::move(meta_input));
                std::shared_ptr<const Metadata> parsed;
                if (!metadata(meta_file, parsed, issue, stop)) {
                    return false;
                }
                if (data_input.opened_observation().size != extent || parsed->objects.size() != objects.size()) {
                    issue = invalid("Staged native cache extent or receipt count differs");
                    return false;
                }
                for (std::size_t n = 0; n < objects.size(); ++n) {
                    Bytes actual;
                    if (!bytes(data_input, document.objects[n].offset, objects[n]->wire.size(), actual, issue, stop)) {
                        return false;
                    }
                    if (!std::ranges::equal(actual, objects[n]->wire)) {
                        issue = invalid("Staged native cache bytes differ from verified download");
                        return false;
                    }
                }
                return index_file->verify(issue) && data_input.verify(issue) && meta_file->verify(issue);
            }(failure);
            if (!verified) {
                cache_context(failure, "verify complete staged native package", staged_index);
                return false;
            }
            for (const auto *extension : {L".xpakdata", L".meta", L".xpak"}) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto from = sibling(staged_index, extension);
                const auto to = sibling(path, extension);
                // 不使用 REPLACE_EXISTING；索引最后可见是提交点，不是三文件原子事务。
                if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
                    failure = io_failure(std::error_code(static_cast<int>(GetLastError()), std::system_category()));
                    cache_context(failure, "publish native cache destination", to);
                    cache_context(failure, "move verified native cache staging file", from);
                    return false;
                }
                publication.files.push_back(to);
            }
            publication.committed = true;
            for (const auto &item : objects) {
                item->success = true;
            }
            for (const auto &[duplicate, owner] : duplicates) {
                duplicate->success = owner->success;
            }
            return true;
        }
        struct OpenedIndex {
            std::shared_ptr<const io::ReadOnlyFile> file;
            std::shared_ptr<const Index> table;
        };
        bool open_index(const std::filesystem::path &path,
            OpenedIndex &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            io::ReadOnlyFile input;
            if (!io::ReadOnlyFile::open(path, input, failure)) {
                cache_context(failure, "open native cache index", path);
                return false;
            }
            auto file = std::make_shared<io::ReadOnlyFile>(std::move(input));
            std::shared_ptr<const Index> table;
            if (!index(file, table, failure, stop)) {
                return false;
            }
            output = {std::move(file), std::move(table)};
            return true;
        }
    } // namespace

    struct ReadSession::Directory {
        std::filesystem::path path;
        bool owned = false;
        std::vector<std::filesystem::path> paths;
        std::vector<OpenedIndex> indices;
    };

    bool ReadSession::prepare(
        const std::filesystem::path &path, bool owned, diagnostics::Failure &failure, std::stop_token stop) {
        auto input = std::make_shared<Directory>();
        input->path = path;
        input->owned = owned;
        if (!packages(path, owned, input->paths, failure, stop)) {
            return false;
        }
        input->indices.resize(input->paths.size());
        for (std::size_t i = 0; i < input->paths.size(); ++i) {
            // 暂时不可打开的包仍由逐项读取处理，保持游戏及应用缓存原有失败策略。
            diagnostics::Failure issue;
            if (!open_index(input->paths[i], input->indices[i], issue, stop) &&
                (stop.stop_requested() || issue.kind == diagnostics::FailureKind::cancelled)) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        directory = std::move(input);
        return true;
    }

    bool ReadSession::verify(diagnostics::Failure &failure, std::stop_token stop) const {
        if (!directory) {
            return true;
        }
        std::vector<std::filesystem::path> paths;
        if (!packages(directory->path, directory->owned, paths, failure, stop)) {
            return false;
        }
        if (paths != directory->paths) {
            failure = {"source_changed", "Native image cache package membership changed while reading"};
            return false;
        }
        for (const auto &entry : directory->indices) {
            if (entry.file && !entry.file->verify(failure)) {
                return false;
            }
        }
        return true;
    }

    bool read(const std::filesystem::path &directory,
        const Streams &streams,
        const Descriptor &d,
        bool owned,
        std::optional<CdnData> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ReadSession *session) {
        std::optional<CdnData> found;
        std::optional<diagnostics::Failure> mismatch;
        const auto *snapshot = session ? session->directory.get() : nullptr;
        std::vector<std::filesystem::path> paths;
        if (!snapshot && !packages(directory, owned, paths, operation_failure, stop)) {
            return false;
        }
        const auto &candidates = snapshot ? snapshot->paths : paths;
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const auto &path = candidates[i];
            if (diagnostics::Failure loaded_failure; ![&]() -> bool {
                OpenedIndex opened;
                const auto *index_input = snapshot ? &snapshot->indices[i] : &opened;
                if (!index_input->file) {
                    if (!open_index(path, opened, loaded_failure, stop)) {
                        return false;
                    }
                    index_input = &opened;
                }
                const auto &[file, table] = *index_input;
                auto row = std::ranges::lower_bound(table->rows, d.key, {}, &Row::key);
                if (row == table->rows.end() || row->key != d.key) {
                    return true;
                }
                std::shared_ptr<io::ReadOnlyFile> meta_file;
                std::shared_ptr<const Metadata> meta;
                if (owned) {
                    io::ReadOnlyFile input;
                    if (!io::ReadOnlyFile::open(sibling(path, L".meta"), input, loaded_failure)) {
                        cache_context(loaded_failure, "open native cache receipts", sibling(path, L".meta"));
                        return false;
                    }
                    meta_file = std::make_shared<io::ReadOnlyFile>(std::move(input));
                    std::shared_ptr<const Metadata> receipt;
                    if (!metadata(meta_file, receipt, loaded_failure, stop)) {
                        return false;
                    }
                    meta = std::move(receipt);
                }
                io::ReadOnlyFile data_file;
                if (!io::ReadOnlyFile::open(sibling(path, L".xpakdata"), data_file, loaded_failure)) {
                    cache_context(loaded_failure, "open native cache data", sibling(path, L".xpakdata"));
                    return false;
                }
                auto data = std::make_shared<io::ReadOnlyFile>(std::move(data_file));
                std::uint64_t published;
                if (!u64(table->header, 0x798, published, loaded_failure)) {
                    return false;
                }
                if (published > data->opened_observation().size) {
                    loaded_failure =
                        invalid(localization::message("message.cdn-cache.kapi_published_data_exceeds_file"));
                    return false;
                }
                for (; row != table->rows.end() && row->key == d.key; ++row) {
                    if ((stop).stop_requested()) {
                        loaded_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (row->size() != d.wire_size || (row->packed & 1) != d.flags) {
                        continue;
                    }
                    if (row->decoded != d.decoded_size) {
                        loaded_failure = diagnostics::Failure{"invalid_stream",
                            localization::message("message.cdn-cache.kapi_decoded_size_differs_from_request")};
                        return false;
                    }
                    if (row->offset() > published || row->size() > published - row->offset()) {
                        loaded_failure =
                            invalid(localization::message("message.cdn-cache.kapi_object_exceeds_published_extent"));
                        return false;
                    }
                    const Receipt *receipt = nullptr;
                    if (owned) {
                        const auto item = meta->objects.find(row->offset());
                        if (item == meta->objects.end()) {
                            loaded_failure =
                                invalid(localization::message("message.cdn-cache.owned_kapi_receipt_missing"));
                            return false;
                        }
                        receipt = &item->second;
                        if (!receipt->entry.extra.empty() || !same_identity(receipt->entry, d.identity) ||
                            receipt->url != d.url) {
                            continue;
                        }
                    }
                    Bytes wire;
                    if (!bytes(*data, row->offset(), row->size(), wire, loaded_failure, stop)) {
                        return false;
                    }
                    if (receipt) {
                        std::string actual;
                        if (!digest(wire, actual, loaded_failure, stop)) {
                            return false;
                        }
                        if (receipt->wire_sha256 != actual) {
                            loaded_failure =
                                invalid(localization::message("message.cdn-cache.owned_kapi_wire_digest_differs"));
                            return false;
                        }
                    }
                    std::vector<std::uint8_t> decoded;
                    if (!streams.decode_download(wire, d.key, d.decoded_size, decoded, loaded_failure, stop)) {
                        return false;
                    }
                    if (receipt) {
                        std::string actual;
                        if (!digest(decoded, actual, loaded_failure, stop)) {
                            return false;
                        }
                        if (receipt->decoded_size != decoded.size() || receipt->decoded_sha256 != actual) {
                            loaded_failure =
                                invalid(localization::message("message.cdn-cache.owned_kapi_decoded_digest_differs"));
                            return false;
                        }
                    }
                    if (found && found->data.bytes != decoded) {
                        loaded_failure = diagnostics::Failure{"ambiguous_stream",
                            localization::message(
                                "message.cdn-cache.kapi_caches_disagree_for_the_same_complete_object")};
                        return false;
                    }
                    if (!file->verify(loaded_failure)) {
                        return false;
                    }

                    if (!data->verify(loaded_failure)) {
                        return false;
                    }

                    if (meta_file) {
                        if (!meta_file->verify(loaded_failure)) {
                            return false;
                        }
                    }
                    std::string name;
                    if (!io::encode_path(data->path(), name, loaded_failure)) {
                        return false;
                    }
                    CdnData current{{std::move(decoded), std::format("{}#{:016x}", name, d.key)}, {file, data}};
                    if (meta_file) {
                        current.leases.push_back(meta_file);
                    }
                    found = std::move(current);
                }
                return true;
            }()) {
                cache_context(loaded_failure, std::format("read native cache object {:016x}", d.key), path);
                const auto &error = loaded_failure;
                if (error.kind == diagnostics::FailureKind::cancelled || error.code == "ambiguous_stream" || owned) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                if (error.code == "invalid_stream" && !mismatch) {
                    mismatch = error;
                }
            }
        }
        if (!found && mismatch) {
            operation_failure = diagnostics::Failure(*mismatch);
            return false;
        }
        operation_output = std::move(found);
        return true;
    }

    bool publish(const std::filesystem::path &directory,
        const Descriptor &d,
        ByteSpan wire,
        ByteSpan decoded,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (wire.size() != d.wire_size || decoded.size() != d.decoded_size || wire.empty() ||
            wire.size() > 0x3fffffff || decoded.size() > UINT32_MAX || d.flags > 1) {
            operation_failure = invalid(localization::message("message.cdn-cache.owned_kapi_publication_sizes_differ"));
            return false;
        }
        std::shared_ptr<Publications> state;
        {
            const std::lock_guard lock(publications_mutex);
            std::erase_if(publications, [](const auto &entry) {
                return entry.second.expired();
            });
            state = publications[directory].lock();
            if (!state) {
                state = std::make_shared<Publications>();
                publications[directory] = state;
            }
        }
        auto item = std::make_shared<Pending>();
        item->descriptor = d;
        item->wire = wire;
        item->decoded = decoded;
        item->stop = stop;
        std::unique_lock lock(state->mutex);
        state->ready.push_back(item);
        while (!item->done) {
            if (state->writing) {
                state->changed.wait(lock, [&] {
                    return item->done || !state->writing;
                });
                continue;
            }
            state->writing = true;
            // 上限固定，不因后续到达延长；单线程调用也可自行完成首包。
            state->changed.wait_until(lock, std::chrono::steady_clock::now() + std::chrono::milliseconds(12), [] {
                return false;
            });
            std::vector<std::shared_ptr<Pending>> batch;
            std::uint64_t size = 0;
            while (!state->ready.empty() && batch.size() < max_rows) {
                const auto &next = state->ready.front();
                const auto padded = (next->wire.size() + 4095) & ~std::uint64_t{4095};
                if (!batch.empty() && size + padded > 64 * 1024 * 1024) {
                    break;
                }
                size += padded;
                batch.push_back(next);
                state->ready.pop_front();
            }
            lock.unlock();
            diagnostics::Failure failure;
            const bool published = publish_batch(directory, batch, failure);
            lock.lock();
            for (const auto &entry : batch) {
                if (!published && !entry->success && entry->failure.code.empty()) {
                    entry->failure = failure;
                }
                entry->done = true;
            }
            state->writing = false;
            state->changed.notify_all();
        }
        if (!item->success) {
            operation_failure = item->failure;
            operation_failure.message =
                localization::Text(std::format("CDN object {:016x} [{}]: ", d.key, d.url)) + operation_failure.message;
            return false;
        }
        return true;
    }
    void trim_idle() {
        std::vector<std::shared_ptr<const void>> retired;
        const std::lock_guard lock(cache_mutex);
        const auto trim = [&](auto &entries) {
            for (auto it = entries.begin(); it != entries.end();) {
                if (it->second.value.use_count() == 1) {
                    retired.push_back(std::move(it->second.value));
                    it = entries.erase(it);
                } else {
                    ++it;
                }
            }
        };
        trim(indices);
        trim(receipts);
    }
} // namespace qcodex::asset_readers::ff25::native::cdn_cache
