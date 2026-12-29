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
#include <qcodex/io/writable_file.hpp>
#include <array>
#include <algorithm>
#include <functional>
#include <charconv>
#include <chrono>
#include <condition_variable>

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
                              max_rows = 8192;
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
                if (!out->objects.emplace(offset, std::move(receipt)).second) {
                    operation_failure = invalid("Duplicate legacy receipt offset");
                    return false;
                }
            }
            if (!file->verify(operation_failure)) {
                return false;
            }

            operation_output = std::move(out);
            return true;
        }
        bool packages(const std::filesystem::path &directory,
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
                {
                    std::string name;
                    if (!io::encode_path(f.path().filename(), name, operation_failure)) {
                        return false;
                    }
                    if (!name.starts_with("cache_") || !name.ends_with("_2.xpak") || name.size() <= 13) {
                        continue;
                    }
                    const auto digits = std::string_view(name).substr(6, name.size() - 13);
                    unsigned number = 0;
                    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), number);
                    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size() ||
                        (digits.size() != 8 && (number >= 32 || digits != std::to_string(number)))) {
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
            ByteSpan wire;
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

        // HQ 41136 RVA B24C400 / B253C70 / B26D1B3 / B26DFE0。第 16 个活动包留出 200 MiB。
        constexpr unsigned slots = 32, active_slots = 16;
        constexpr std::uint64_t capacity = 2048ULL << 20;
        std::filesystem::path slot_path(const std::filesystem::path &dir, unsigned n) {
            return dir / std::format(L"cache_{}_2.xpak", n);
        }
        bool regular(const std::filesystem::path &path, bool &present, diagnostics::Failure &failure) {
            std::filesystem::file_status status;
            if (!io::query_link_status(path, status, failure)) {
                return false;
            }
            present = std::filesystem::exists(status);
            if (present && !std::filesystem::is_regular_file(status)) {
                failure = invalid("Unexpected link or non-file in writable XPAK cache");
                return false;
            }
            if (present) {
                std::error_code ec;
                if (std::filesystem::hard_link_count(path, ec) != 1 || ec) {
                    failure = invalid("Cannot write a shared XPAK cache file");
                    return false;
                }
            }
            return true;
        }
        /// @brief 41136 RVA B24BD70 仅写 100 字节设置并扩展到 32 KiB。旧文件的访问历史原样保留。
        bool settings(const std::filesystem::path &dir, diagnostics::Failure &failure, std::stop_token stop) {
            const auto path = dir / L"xpak_settings.bin";
            bool present;
            if (!regular(path, present, failure)) {
                return false;
            }
            Bytes doc(0x8000);
            if (present) {
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(path, file, failure)) {
                    return false;
                }
                if (file.opened_observation().size < doc.size()) {
                    failure = invalid("Truncated XPAK settings");
                    return false;
                }
                if (!bytes(file, 0, 100, doc, failure, stop)) {
                    return false;
                }
            } else {
                put(doc, 0, 0xbadecab5, 4);
                put(doc, 4, 10, 4);
                put(doc, 12, 2, 4);
                put(doc, 16, slots, 4);
                put(doc, 24, active_slots, 4);
                put(doc, 28, 2, 4);
                put(doc, 36, active_slots, 4);
                // RVA B24B989 / B0C3F10 以 1970-01-01 为基准，按秒保存。
                const auto now = std::chrono::system_clock::now().time_since_epoch();
                put(doc, 40, std::chrono::duration_cast<std::chrono::seconds>(now).count(), 4);
            }
            std::uint32_t sum = 0;
            for (std::size_t i = 12; i < 100; ++i) {
                sum = sum * 16777619u ^ doc[i];
            }
            if (present) {
                std::uint32_t magic, version, checksum, series, count, enabled;
                if (!u32(doc, 0, magic, failure) || !u32(doc, 4, version, failure) || !u32(doc, 8, checksum, failure) ||
                    !u32(doc, 12, series, failure) || !u32(doc, 16, count, failure) ||
                    !u32(doc, 36, enabled, failure)) {
                    return false;
                }
                if (magic != 0xbadecab5 || version != 10 || checksum != sum || series != 2 || count != slots ||
                    enabled != active_slots) {
                    failure = invalid("Unsupported XPAK settings or checksum");
                    return false;
                }
                return true;
            }
            put(doc, 8, sum, 4);
            return io::publish_atomically(path, std::as_bytes(std::span(doc)), failure, stop);
        }
        struct Package {
            std::filesystem::path path;
            std::shared_ptr<const Index> table;
            std::uint64_t extent = 0;
        };
        using Packages = std::array<Package, active_slots>;
        /// @brief RVA B26E540 / B26DD50。先刷数据和备用索引区，再原子替换含新头部的索引，避免头部撕裂。
        bool commit_index(const Package &pack,
            std::vector<Row> &rows,
            std::uint64_t extent,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            Bytes image(index_size);
            std::uint64_t bank = bank_a;
            std::uint32_t generation = 0;
            if (pack.table) {
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(pack.path, file, failure) ||
                    !bytes(file, 0, index_size, image, failure, stop) || !u64(image, 0x7a8, bank, failure) ||
                    !u32(image, 8, generation, failure)) {
                    return false;
                }
                bank = bank == bank_a ? bank_b : bank_a;
            }
            std::ranges::sort(rows, {}, &Row::key);
            const auto size = rows.size() * 20;
            const auto padded = (size + 4095) & ~std::size_t{4095};
            std::fill_n(image.begin() + bank, padded, 0);
            for (std::size_t i = 0; i < rows.size(); ++i) {
                put(image, bank + i * 20, rows[i].key);
                put(image, bank + i * 20 + 8, rows[i].packed);
                put(image, bank + i * 20 + 16, rows[i].decoded, 4);
            }
            Bytes hash;
            if (!index_digest(ByteSpan(image).subspan(bank, size), hash, failure, stop)) {
                return false;
            }
            if (pack.table) {
                io::WritableFile index_file;
                if (!io::WritableFile::open(pack.path, io::FileCreation::open_existing, index_file, failure) ||
                    !index_file.write_at(bank, std::as_bytes(ByteSpan(image).subspan(bank, padded)), failure, stop) ||
                    !index_file.flush(failure) || !index_file.close(failure)) {
                    return false;
                }
            }
            std::fill_n(image.begin(), bank_a, 0);
            put(image, 0, 0x1700034950414bULL);
            put(image, 8, generation + 1, 4);
            put(image, 16, 1);
            put(image, 24, index_size);
            std::ranges::copy(hash, image.begin() + 0x130);
            put(image, 0x788, rows.size());
            put(image, 0x798, extent);
            put(image, 0x7a0, rows.size());
            put(image, 0x7a8, bank);
            put(image, 0x7b0, size);
            put(image, 0x7c0, bank_a);
            put(image, 0x7d8, bank_a);
            return io::publish_atomically(pack.path, std::as_bytes(std::span(image)), failure, stop);
        }
        bool load_package(Package &pack, diagnostics::Failure &failure, std::stop_token stop) {
            OpenedIndex opened;
            if (!open_index(pack.path, opened, failure, stop) ||
                !u64(opened.table->header, 0x798, pack.extent, failure)) {
                return false;
            }
            pack.table = opened.table;
            if (pack.extent % 4096 || pack.extent > capacity ||
                std::ranges::any_of(pack.table->rows, [&](const Row &r) {
                return r.offset() > pack.extent || r.size() > pack.extent - r.offset();
            })) {
                failure = invalid("Invalid XPAK published extent");
                return false;
            }
            const auto data = sibling(pack.path, L".xpakdata");
            bool present;
            if (!regular(data, present, failure)) {
                return false;
            }
            std::error_code error;
            if (pack.extent && (!present || std::filesystem::file_size(data, error) < pack.extent || error)) {
                failure = invalid("Missing or truncated XPAK data");
                return false;
            }
            return true;
        }
        bool initialize(
            const std::filesystem::path &dir, Packages &packs, diagnostics::Failure &failure, std::stop_token stop) {
            if (!settings(dir, failure, stop)) {
                return false;
            }
            for (unsigned i = 0; i < slots; ++i) {
                Package pack;
                pack.path = slot_path(dir, i);
                bool present;
                if (!regular(pack.path, present, failure)) {
                    return false;
                }
                if (!present) {
                    std::vector<Row> empty;
                    if (!commit_index(pack, empty, 0, failure, stop)) {
                        return false;
                    }
                }
                if (i < active_slots) {
                    if (!load_package(pack, failure, stop)) {
                        return false;
                    }
                    packs[i] = std::move(pack);
                }
            }
            return true;
        }
        struct Object {
            Row row;
            ByteSpan wire;
            /// @brief 仅下载发布时借用，旧包迁移不携带请求。
            Pending *request = nullptr;
        };
        bool compare_object(const Package &pack,
            const Row &row,
            const Object &item,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (row.size() != item.wire.size() || row.decoded != item.row.decoded ||
                ((row.packed ^ item.row.packed) & 1)) {
                failure = invalid("Conflicting XPAK descriptor");
                return false;
            }
            io::ReadOnlyFile input;
            Bytes data;
            if (!io::ReadOnlyFile::open(sibling(pack.path, L".xpakdata"), input, failure) ||
                !bytes(input, row.offset(), row.size(), data, failure, stop)) {
                return false;
            }
            if (!std::ranges::equal(data, item.wire)) {
                failure = invalid("Conflicting XPAK bytes");
                return false;
            }
            return true;
        }
        /// @brief 在锁内先按键核对已发布对象，再向有余量的槽位追加。只覆盖未发布尾部，绝不回收旧对象。
        bool append(
            Packages &packs, const std::vector<Object> &objects, diagnostics::Failure &failure, std::stop_token stop) {
            std::array<std::vector<Object>, active_slots> delta;
            std::array<std::uint64_t, active_slots> sizes{};
            std::map<std::uint64_t, Object> seen;
            for (const auto &obj : objects) {
                const auto [it, added] = seen.emplace(obj.row.key, obj);
                if (!added) {
                    if (!std::ranges::equal(it->second.wire, obj.wire) || it->second.row.decoded != obj.row.decoded ||
                        ((it->second.row.packed ^ obj.row.packed) & 1)) {
                        failure = invalid("Conflicting XPAK object in batch");
                        return false;
                    }
                    continue;
                }
                bool found = false;
                for (const auto &pack : packs) {
                    const auto &rows = pack.table->rows;
                    auto match = std::ranges::lower_bound(rows, obj.row.key, {}, &Row::key);
                    if (match != rows.end() && match->key == obj.row.key) {
                        if (!compare_object(pack, *match, obj, failure, stop)) {
                            return false;
                        }
                        if (obj.request) {
                            obj.request->success = true;
                        }
                        found = true;
                        break;
                    }
                }
                if (found) {
                    continue;
                }
                const auto padded = (obj.wire.size() + 4095) & ~std::uint64_t{4095};
                for (unsigned i = 0; i < active_slots; ++i) {
                    const auto limit = capacity - (i + 1 == active_slots ? (200ULL << 20) : 0);
                    if (packs[i].extent + sizes[i] + padded <= limit &&
                        packs[i].table->rows.size() + delta[i].size() < max_rows) {
                        sizes[i] += padded;
                        delta[i].push_back(obj);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    failure = {"cache_full", "No writable XPAK slot has space. Existing objects were retained."};
                    return false;
                }
            }
            for (unsigned i = 0; i < active_slots; ++i) {
                if (delta[i].empty()) {
                    continue;
                }
                auto &pack = packs[i];
                auto rows = pack.table->rows;
                auto extent = pack.extent;
                auto path = sibling(pack.path, L".xpakdata");
                bool present;
                io::WritableFile data;
                if (!regular(path, present, failure) ||
                    !io::WritableFile::open(path,
                        present ? io::FileCreation::open_existing : io::FileCreation::create_new,
                        data,
                        failure)) {
                    return false;
                }
                constexpr std::array<std::byte, 4096> zero{};
                for (const auto &obj : delta[i]) {
                    rows.push_back({obj.row.key,
                        ((extent / 128) << 32) | (obj.wire.size() << 1) | (obj.row.packed & 1),
                        obj.row.decoded});
                    if (!data.write_at(extent, std::as_bytes(obj.wire), failure, stop)) {
                        return false;
                    }
                    extent += obj.wire.size();
                    const auto pad = (4096 - extent % 4096) % 4096;
                    if (pad && !data.write_at(extent, std::span(zero).first(pad), failure, stop)) {
                        return false;
                    }
                    extent += pad;
                }
                if (!data.flush(failure) || !data.close(failure) || !commit_index(pack, rows, extent, failure, stop)) {
                    return false;
                }
                // 头已发布。即使调用方刚取消，也需结清该槽位的逐对象回读。
                if (!load_package(pack, failure, {})) {
                    return false;
                }
                for (const auto &obj : delta[i]) {
                    const auto &published = pack.table->rows;
                    auto match = std::ranges::lower_bound(published, obj.row.key, {}, &Row::key);
                    if (match == published.end() || match->key != obj.row.key) {
                        failure = invalid("New XPAK entry missing");
                        return false;
                    }
                    if (!compare_object(pack, *match, obj, failure, {})) {
                        return false;
                    }
                    if (obj.request) {
                        obj.request->success = true;
                    }
                }
            }
            return true;
        }

        std::filesystem::path lock_path(const std::filesystem::path &dir) {
            return dir.parent_path() / L"xpak_cache.lock";
        }
        /// @brief 旧回执只用于迁移。逐项检查线数据、原生解码、摘要，发布并回读一致后才退役对应的三件套。
        bool import_legacy(const std::filesystem::path &dir,
            const Streams &streams,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            io::FileLock writer;
            if (!io::FileLock::acquire(lock_path(dir), writer, failure, stop)) {
                return false;
            }
            std::vector<std::filesystem::path> paths;
            if (!packages(dir, paths, failure, stop)) {
                return false;
            }
            std::erase_if(paths, [](const auto &path) {
                auto name = path.filename().native();
                return name.size() != 21 || name.find_first_not_of(L"0123456789", 6) != 14;
            });
            if (paths.empty()) {
                return true;
            }
            bool legacy_present;
            if (!regular(dir / L"writer.lock", legacy_present, failure)) {
                return false;
            }
            io::FileLock legacy_lock;
            Packages packs;
            if (!io::FileLock::acquire(dir / L"writer.lock", legacy_lock, failure, stop) ||
                !initialize(dir, packs, failure, stop)) {
                return false;
            }
            std::vector<Bytes> buffers;
            std::vector<Object> objects;
            std::size_t total = 0;
            for (const auto &path : paths) {
                for (const auto *extension : {L".xpak", L".xpakdata", L".meta"}) {
                    bool present;
                    if (!regular(sibling(path, extension), present, failure)) {
                        return false;
                    }
                    if (!present) {
                        failure = invalid("Incomplete legacy XPAK package");
                        return false;
                    }
                }
                OpenedIndex opened;
                io::ReadOnlyFile data;
                auto input = std::make_shared<io::ReadOnlyFile>();
                std::shared_ptr<const Metadata> meta;
                if (!open_index(path, opened, failure, stop) ||
                    !io::ReadOnlyFile::open(sibling(path, L".meta"), *input, failure) ||
                    !metadata(input, meta, failure, stop) ||
                    !io::ReadOnlyFile::open(sibling(path, L".xpakdata"), data, failure)) {
                    return false;
                }
                std::uint64_t published;
                if (!u64(opened.table->header, 0x798, published, failure)) {
                    return false;
                }
                if (published != data.opened_observation().size || opened.table->rows.empty()) {
                    failure = invalid("Legacy XPAK data length mismatch");
                    return false;
                }
                if (meta->objects.size() != opened.table->rows.size()) {
                    failure = invalid("Legacy KAPI receipt count mismatch");
                    return false;
                }
                for (const auto &row : opened.table->rows) {
                    auto entry = meta->objects.find(row.offset());
                    if (entry == meta->objects.end()) {
                        failure = invalid("Missing legacy KAPI receipt");
                        return false;
                    }
                    auto &wire = buffers.emplace_back();
                    Bytes decoded;
                    std::string raw_hash, decoded_hash;
                    const auto &r = entry->second;
                    if (!bytes(data, row.offset(), row.size(), wire, failure, stop) ||
                        !digest(wire, raw_hash, failure, stop) ||
                        !streams.decode_download(wire, row.key, row.decoded, decoded, failure, stop) ||
                        !digest(decoded, decoded_hash, failure, stop)) {
                        return false;
                    }
                    if (r.entry.key != std::format("{:016x}", row.key) || r.entry.flags != (row.packed & 1) ||
                        r.entry.size != wire.size() || r.decoded_size != decoded.size() || r.wire_sha256 != raw_hash ||
                        r.decoded_sha256 != decoded_hash) {
                        failure = invalid("Legacy KAPI receipt validation failed");
                        return false;
                    }
                    objects.push_back({row, wire});
                    total += wire.size();
                }
                if (total >= 64 * 1024 * 1024 || path == paths.back()) {
                    if (!append(packs, objects, failure, stop)) {
                        return false;
                    }
                    buffers.clear();
                    objects.clear();
                    total = 0;
                }
            }
            std::error_code error;
            for (const auto &path : paths) {
                for (const auto *ext : {L".xpak", L".meta", L".xpakdata"}) {
                    std::filesystem::remove(sibling(path, ext), error);
                    if (error) {
                        failure = io_failure(error);
                        return false;
                    }
                }
                const std::lock_guard guard(cache_mutex);
                indices.erase(path);
            }
            // 旧目录不再由旧写入器使用，成功退役后仅清理空的旧版锁文件。
            legacy_lock = io::FileLock{};
            if (std::filesystem::file_size(dir / L"writer.lock", error) == 0 && !error) {
                std::filesystem::remove(dir / L"writer.lock", error);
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

            io::FileLock writer;
            Packages packs;
            if (!io::FileLock::acquire(lock_path(directory), writer, failure, stop) ||
                !initialize(directory, packs, failure, stop)) {
                return false;
            }
            std::vector<Object> objects;
            for (const auto &item : batch) {
                if (item->stop.stop_requested()) {
                    item->failure = diagnostics::cancellation_failure();
                    continue;
                }
                const auto &d = item->descriptor;
                objects.push_back(
                    {{d.key, d.flags, static_cast<std::uint32_t>(d.decoded_size)}, item->wire, item.get()});
            }
            if (!append(packs, objects, failure, stop)) {
                return false;
            }
            for (const auto &item : batch) {
                if (item->failure.code.empty()) {
                    item->success = true;
                }
            }
            return true;
        }
    } // namespace
    bool migrate(
        const std::filesystem::path &dir, const Streams &streams, diagnostics::Failure &failure, std::stop_token stop) {
        return import_legacy(dir, streams, failure, stop);
    }
    struct ReadSession::Directory {
        std::filesystem::path path;
        bool owned = false;
        std::vector<std::filesystem::path> paths;
        std::vector<OpenedIndex> indices;
        std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_key;
        std::vector<std::size_t> unavailable;
    };

    bool ReadSession::prepare(
        const std::filesystem::path &path, bool owned, diagnostics::Failure &failure, std::stop_token stop) {
        auto input = std::make_shared<Directory>();
        input->path = path;
        input->owned = owned;
        if (!packages(path, input->paths, failure, stop)) {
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
        for (std::size_t i = 0; i < input->indices.size(); ++i) {
            auto &entry = input->indices[i];
            if (!entry.table) {
                input->unavailable.push_back(i);
                continue;
            }
            for (const auto &row : entry.table->rows) {
                input->by_key[row.key].push_back(i);
            }
            // 自有包只追加，快照持有已发布的偏移；不把阻止后续写入的文件句柄带到预览文档中。
            if (owned) {
                entry.file.reset();
            }
        }
        directory = std::move(input);
        return true;
    }

    bool ReadSession::verify(diagnostics::Failure &failure, std::stop_token stop) const {
        if (!directory || directory->owned) {
            return true;
        }
        std::vector<std::filesystem::path> paths;
        if (!packages(directory->path, paths, failure, stop)) {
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
        if (!snapshot && !packages(directory, paths, operation_failure, stop)) {
            return false;
        }
        const auto &candidates = snapshot ? snapshot->paths : paths;
        std::vector<std::size_t> selected;
        if (snapshot) {
            if (auto it = snapshot->by_key.find(d.key); it != snapshot->by_key.end()) {
                selected = it->second;
            }
            selected.insert(selected.end(), snapshot->unavailable.begin(), snapshot->unavailable.end());
        } else {
            for (std::size_t i = 0; i < candidates.size(); ++i) {
                selected.push_back(i);
            }
        }
        for (const auto i : selected) {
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
                    Bytes wire;
                    if (!bytes(*data, row->offset(), row->size(), wire, loaded_failure, stop)) {
                        return false;
                    }
                    std::vector<std::uint8_t> decoded;
                    if (!streams.decode_download(wire, d.key, d.decoded_size, decoded, loaded_failure, stop)) {
                        return false;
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

                    std::string name;
                    if (!io::encode_path(data->path(), name, loaded_failure)) {
                        return false;
                    }
                    CdnData current{{std::move(decoded), std::format("{}#{:016x}", name, d.key)}, {file, data}};
                    if (owned) {
                        // 已按键和目录描述解码成独立快照；继续保留 CDN 目录租约，释放可追加包的共享读句柄。
                        current.leases.clear();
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
        if (wire.size() != d.wire_size || decoded.size() != d.decoded_size || wire.empty() || wire.size() > 0x4000000 ||
            decoded.size() > 0x3fffffff || d.flags > 1) {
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
            // 只合并已就绪对象，批次预算不影响原生槽位选择。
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
    }
} // namespace qcodex::asset_readers::ff25::native::cdn_cache
