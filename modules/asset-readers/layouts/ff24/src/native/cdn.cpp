#include <qcodex/io/file_lock.hpp>
#include <qcodex/localization/message.hpp>
#include "cdn.hpp"
#include "../formats/ff24.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/serialization/json.hpp>
#include <algorithm>
#include <array>
#include <tuple>
#include <Windows.h>
#include <format>
namespace qcodex::asset_readers::ff24::native::storage {
    /// @brief 缓存目录摘要使用的固定来源身份；字段按旧规范化 JSON 的键顺序写出。
    struct Identity {
        std::string family, format_version, provider;
        bool has_extensions = false;
        void unknown(const glz::sv &, const glz::raw_json &) {
            has_extensions = true;
        }
        bool operator==(const Identity &) const = default;
    };
    /// @brief 线缆对象的原始描述；完整身份比较拒绝额外字段。
    struct Descriptor {
        std::string catalog, catalog_revision;
        std::uint8_t flags = 0;
        std::uint64_t key = 0;
        std::size_t size = 0;
        bool has_extensions = false;
        void unknown(const glz::sv &, const glz::raw_json &) {
            has_extensions = true;
        }
        bool operator==(const Descriptor &) const = default;
    };
    struct Receipt {
        std::string schema;
        Identity identity;
        Descriptor entry;
        std::string url;
        std::size_t decoded_size = 0;
        std::string wire_sha256, decoded_sha256;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff24::native::storage::Identity> {
    using T = qcodex::asset_readers::ff24::native::storage::Identity;
    static constexpr auto value =
        glz::object("family", &T::family, "format_version", &T::format_version, "provider", &T::provider);
    static constexpr auto unknown_read = &T::unknown;
};
template<> struct glz::meta<qcodex::asset_readers::ff24::native::storage::Descriptor> {
    using T = qcodex::asset_readers::ff24::native::storage::Descriptor;
    static constexpr auto value = glz::object("catalog",
        &T::catalog,
        "catalog_revision",
        &T::catalog_revision,
        "flags",
        qcodex::serialization::IntegerField<&T::flags>::value,
        "key",
        qcodex::serialization::IntegerField<&T::key>::value,
        "size",
        qcodex::serialization::IntegerField<&T::size>::value);
    static constexpr auto unknown_read = &T::unknown;
};
template<> struct glz::meta<qcodex::asset_readers::ff24::native::storage::Receipt> {
    using T = qcodex::asset_readers::ff24::native::storage::Receipt;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "identity",
        &T::identity,
        "entry",
        &T::entry,
        "url",
        &T::url,
        "decoded_size",
        qcodex::serialization::IntegerField<&T::decoded_size>::value,
        "wire_sha256",
        &T::wire_sha256,
        "decoded_sha256",
        &T::decoded_sha256);
};
namespace qcodex::asset_readers::ff24::native {
    namespace {
        using storage::Descriptor;
        using storage::Receipt;
        constexpr auto endpoint = "http://cod-assets.cdn.callofduty.com:80/pc/iw9_2";
        constexpr auto schema = "qcodex.ff24-cdn-wire/1";
        diagnostics::Failure bad(localization::Text text) {
            return {"invalid_cdn_cache", std::move(text)};
        }
        bool digest(ByteSpan bytes,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(bytes), hash_value, operation_failure, cancel)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        storage::Identity identity() {
            const auto id = formats::format_descriptor().identity;
            return {id.family_id, id.format_version, id.provider_id};
        }
        bool descriptor(const CdnEntry &e, Descriptor &operation_output, diagnostics::Failure &operation_failure) {
            std::string path;
            if (!io::encode_path(e.catalog, path, operation_failure)) {
                return false;
            }
            operation_output = {std::move(path), e.catalog_revision, e.flags, e.key, e.size};
            return true;
        }
        /// @brief 旧收据仍可证明同一 URL 的对象完整性；比较其余原生描述字段。
        bool same_entry(const Descriptor &stored, const Descriptor &current) {
            if (stored == current) {
                return true;
            }
            const bool legacy =
                stored.catalog_revision.size() == 64 && std::ranges::all_of(stored.catalog_revision, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            });
            return legacy && !stored.has_extensions && stored.catalog == current.catalog &&
                stored.flags == current.flags && stored.key == current.key && stored.size == current.size;
        }
        std::string url(const CdnEntry &e) {
            return std::format("{}/23/{:02x}/{:016x}_{:08x}_{}", endpoint, e.key & 255, e.key, e.size, e.flags);
        }
        template<class T>
        bool serialize(const T &value, std::string &operation_output, diagnostics::Failure &operation_failure) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
                operation_failure = bad(glz::format_error(error, text));
                return false;
            }
            operation_output = std::move(text);
            return true;
        }
        template<class T>
        bool json_hash(const T &value,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::string text;
            if (!serialize(value, text, operation_failure)) {
                return false;
            }
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(std::span(text)), hash_value, operation_failure, cancel)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        bool bytes(const io::ReadOnlyFile &f,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            Bytes result(size);
            if (!f.read_into(at, std::as_writable_bytes(std::span(result)), operation_failure, cancel)) {
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
        bool ordinary(const std::filesystem::path &path, bool directory, diagnostics::Failure &operation_failure) {
            const auto attributes = GetFileAttributesW(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                const auto error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                bool(attributes & FILE_ATTRIBUTE_DIRECTORY) != directory) {
                operation_failure =
                    bad(localization::message("message.cdn.iw_ff24_cache_path_contains_a_link_or_wrong_file_kind"));
                return false;
            }
            return true;
        }
        bool writable(const std::filesystem::path &path,
            const std::filesystem::path &installation,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) {
            std::error_code error;
            const auto parent = std::filesystem::absolute(path.parent_path(), error);
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            const auto check = [&](diagnostics::Failure &operation_failure) -> bool {
                for (auto p = parent; !p.empty();) {
                    std::filesystem::file_status type;
                    if (!io::query_link_status(p, type, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::exists(type)) {
                        if (!ordinary(p, true, operation_failure)) {
                            return false;
                        }

                        bool same;
                        if (!io::same_file(p, installation, same, operation_failure)) {
                            return false;
                        }
                        if (same) {
                            operation_failure = bad(localization::message(
                                "message.cdn.iw_ff24_tool_cache_cannot_be_written_inside_the_game_installation"));
                            return false;
                        }
                    }
                    const auto next = p.parent_path();
                    if (next == p) {
                        break;
                    }
                    p = next;
                }
                return true;
            };
            if (!check(operation_failure)) {
                return false;
            }

            std::filesystem::create_directories(parent, error);
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            if (!check(operation_failure)) {
                return false;
            }

            std::filesystem::path output;
            if (!io::resolve_path(parent, output, operation_failure)) {
                return false;
            }
            operation_output = std::move(output);
            return true;
        }
        bool cached(const std::filesystem::path &path,
            const CdnEntry &entry,
            StreamExtent extent,
            const compression::Oodle &decoder,
            std::optional<CdnData> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::filesystem::file_status type;
            if (!io::query_link_status(path, type, operation_failure)) {
                return false;
            }
            if (!std::filesystem::exists(type)) {
                operation_output = std::optional<CdnData>{};
                return true;
            }
            if (!ordinary(path, false, operation_failure)) {
                return false;
            }

            io::ReadOnlyFile opened;
            if (!io::ReadOnlyFile::open(path, opened, operation_failure)) {
                return false;
            }
            auto file = std::make_shared<io::ReadOnlyFile>(std::move(opened));
            if (file->opened_observation().size > entry.size + 32768 + 8 || file->opened_observation().size < 8) {
                operation_failure =
                    bad(localization::message("message.cdn.iw_ff24_cache_object_length_exceeds_its_descriptor"));
                return false;
            }
            Bytes h;
            if (!bytes(*file, 0, 8, h, operation_failure, cancel)) {
                return false;
            }
            if (!magic(h, "QC23")) {
                operation_failure = bad(localization::message("message.cdn.iw_ff24_cache_identity_differs"));
                return false;
            }
            std::uint32_t count;
            if (!u32(h, 4, count, operation_failure)) {
                return false;
            }
            if (!count || count > 32768 || file->opened_observation().size != 8ull + count + entry.size) {
                operation_failure =
                    bad(localization::message("message.cdn.iw_ff24_cache_receipt_or_wire_length_differs"));
                return false;
            }
            Bytes raw;
            if (!bytes(*file, 8, count, raw, operation_failure, cancel)) {
                return false;
            }
            Receipt receipt;
            const auto input = std::string_view(reinterpret_cast<const char *>(raw.data()), raw.size());
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(receipt, input)) {
                operation_failure = bad(glz::format_error(error, input));
                return false;
            }
            Descriptor current_entry;
            if (!descriptor(entry, current_entry, operation_failure)) {
                return false;
            }
            if (receipt.schema != schema || receipt.identity != identity() ||
                !same_entry(receipt.entry, current_entry) || receipt.url != url(entry) ||
                !extent.contains(receipt.decoded_size)) {
                operation_failure = bad(localization::message("message.cdn.iw_ff24_cache_receipt_identity_differs"));
                return false;
            }
            Bytes wire;
            if (!bytes(*file, 8 + count, entry.size, wire, operation_failure, cancel)) {
                return false;
            }
            std::string actual_wire;
            if (!digest(wire, actual_wire, operation_failure, cancel)) {
                return false;
            }
            if (actual_wire != receipt.wire_sha256) {
                operation_failure = bad(localization::message("message.cdn.iw_ff24_cache_wire_sha_differs"));
                return false;
            }
            qcodex::asset_readers::ff24::native::Bytes decoded;
            if (!decode_stream(wire, entry.key, receipt.decoded_size, decoder, decoded, operation_failure, cancel)) {
                return false;
            }
            std::string actual_decoded;
            if (!digest(decoded, actual_decoded, operation_failure, cancel)) {
                return false;
            }
            if (actual_decoded != receipt.decoded_sha256) {
                operation_failure = bad(localization::message("message.cdn.iw_ff24_cache_decoded_sha_differs"));
                return false;
            }
            if (!file->verify(operation_failure)) {
                return false;
            }

            std::string name;
            if (!io::encode_path(path, name, operation_failure)) {
                return false;
            }
            operation_output = std::optional<CdnData>{
                CdnData{{std::move(decoded), std::format("{}#{:016x}", name, entry.key)}, std::move(file)}};
            return true;
        }
    } // namespace
    bool CdnStore::read(const Streams &streams,
        const std::filesystem::path &installation,
        std::uint64_t key,
        std::size_t expected,
        const compression::Oodle &decoder,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::StreamProgressSink &progress) const {
        return read_impl(streams,
            installation,
            key,
            {expected, expected},
            decoder,
            Lookup::download,
            operation_output,
            operation_failure,
            cancel,
            progress);
    }
    bool CdnStore::read_sound(const Streams &streams,
        const std::filesystem::path &installation,
        std::uint64_t key,
        StreamExtent extent,
        const compression::Oodle &decoder,
        CdnData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        return read_impl(streams, installation, key, extent, decoder, Lookup::download, output, failure, stop, {});
    }

    bool CdnStore::read_available_image(const Streams &streams,
        const std::filesystem::path &installation,
        std::uint64_t key,
        std::size_t expected,
        const compression::Oodle &decoder,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::StreamProgressSink &progress) const {
        return read_impl(streams,
            installation,
            key,
            {expected, expected},
            decoder,
            Lookup::available_image,
            operation_output,
            operation_failure,
            cancel,
            progress);
    }
    bool CdnStore::read_impl(const Streams &streams,
        const std::filesystem::path &installation,
        std::uint64_t key,
        StreamExtent extent,
        const compression::Oodle &decoder,
        Lookup lookup,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::StreamProgressSink &progress) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!extent.minimum || extent.minimum > extent.maximum || extent.maximum > 512 * 1024 * 1024) {
            operation_failure = bad(localization::message("message.cdn.iw_ff24_cdn_output_exceeds_original_range"));
            return false;
        }
        qcodex::asset_readers::ff24::native::CdnEntry entry;
        if (!streams.cdn_entry(key, entry, operation_failure, cancel)) {
            return false;
        }
        const auto object_url = url(entry);
        Descriptor description;
        if (!descriptor(entry, description, operation_failure)) {
            return false;
        }
        std::string identity_hash;
        if (!json_hash(identity(), identity_hash, operation_failure, cancel)) {
            return false;
        }
        std::string object_hash;
        // 固定长度请求沿用已有缓存身份。可变长度对象用完整区间约束缓存复用。
        const auto calc_hash = [&](auto size) {
            return json_hash(std::tuple{std::string_view(schema), std::string_view(endpoint), description, size},
                object_hash,
                operation_failure,
                cancel);
        };
        if (!(extent.minimum == extent.maximum ? calc_hash(extent.minimum)
                                               : calc_hash(std::array{extent.minimum, extent.maximum}))) {
            return false;
        }
        std::filesystem::path directory;
        if (!io::decode_path(identity_hash, directory, operation_failure)) {
            return false;
        }
        std::filesystem::path filename;
        if (!io::decode_path(std::format("{:016x}-{}.object", key, object_hash), filename, operation_failure)) {
            return false;
        }
        const auto path = this->cache / directory / filename;
        localization::Text corruption;
        const auto probe_path = [&](const std::filesystem::path &candidate,
                                    std::optional<CdnData> &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
            std::optional<CdnData> result_value;
            diagnostics::Failure result_failure;
            const bool result = cached(candidate, entry, extent, decoder, result_value, result_failure, cancel);
            if (result) {
                operation_output = std::move(result_value);
                return true;
            }
            const auto &error = result_failure;
            if (error.kind == diagnostics::FailureKind::cancelled || error.code == "ambiguous_stream" ||
                error.code == "semantic_unknown") {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            corruption = error.message;
            operation_output = std::optional<CdnData>{};
            return true;
        };
        bool legacy_checked = false;
        const auto probe = [&](std::optional<CdnData> &result, diagnostics::Failure &failure) -> bool {
            if (!probe_path(path, result, failure)) {
                return false;
            }
            if (result || legacy_checked) {
                return true;
            }
            legacy_checked = true;
            const auto parent = path.parent_path();
            std::filesystem::file_status status;
            if (!io::query_link_status(parent, status, failure)) {
                return false;
            }
            if (!std::filesystem::exists(status)) {
                return true;
            }
            if (!ordinary(parent, true, failure)) {
                return false;
            }
            const auto prefix = filename.native().substr(0, 17);
            std::error_code error;
            for (std::filesystem::directory_iterator it(parent, error), end; !error && it != end; it.increment(error)) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto candidate = it->path();
                if (candidate != path && candidate.filename().native().starts_with(prefix) &&
                    candidate.extension() == L".object") {
                    if (!probe_path(candidate, result, failure)) {
                        return false;
                    }
                    if (result) {
                        return true;
                    }
                }
            }
            if (error) {
                failure = {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            return true;
        };
        const auto hit = [&](CdnData data, CdnData &operation_output, diagnostics::Failure &operation_failure) -> bool {
            if (!streams.verify(operation_failure)) {
                return false;
            }

            if (progress) {
                progress({asset::StreamPhase::cache, entry.size, entry.size, std::format("{:016x}", key)});
            }
            operation_output = std::move(data);
            return true;
        };
        std::optional<CdnData> first;
        if (!probe(first, operation_failure)) {
            return false;
        }
        if (first) {
            return hit(std::move(*first), operation_output, operation_failure);
        }

        if (lookup == Lookup::available_image) {
            operation_failure = {"missing_stream", "Image stream is absent from available local data and caches"};
            return false;
        }
        if (std::filesystem::path validated_path; !writable(path, installation, validated_path, operation_failure)) {
            return false;
        }
        // Offline reads never create directories, locks or repair cache contents.
        io::FileLock lock;
        if (!io::FileLock::acquire(path.wstring() + L".lock", lock, operation_failure, cancel)) {
            return false;
        }
        std::optional<CdnData> locked;
        if (!probe(locked, operation_failure)) {
            return false;
        }
        if (locked) {
            return hit(std::move(*locked), operation_output, operation_failure);
        }
        std::vector<std::uint8_t> wire;
        diagnostics::Failure wire_failure;
        auto request = http::HttpModule::Get().CreateRequest();
        request->SetURL(object_url);
        request->SetResponseSizeLimit(entry.size);
        request->OnRequestProgress().BindLambda([&](http::RequestPtr, std::uint64_t received, std::uint64_t total) {
            if (progress) {
                progress({asset::StreamPhase::download, received, total, std::format("{:016x}", key)});
            }
        });
        http::ResponsePtr response;
        if (!request->ProcessRequestSync(response, wire_failure, cancel)) {
            operation_failure = wire_failure;
            return false;
        }
        if (response->status_code != 200 || response->content.size() != entry.size ||
            (!response->GetHeader("Content-Encoding").empty() &&
                response->GetHeader("Content-Encoding") != "identity")) {
            operation_failure = {"invalid_cdn",
                std::format(
                    "CDN HTTP {} or object length/encoding differs from its declaration", response->status_code)};
            return false;
        }
        wire = response->content;
        qcodex::asset_readers::ff24::native::Bytes decoded;
        if (!decode_stream(wire, key, extent, decoder, decoded, operation_failure, cancel)) {
            return false;
        }
        if (!streams.verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::string wire_hash;
        if (!digest(wire, wire_hash, operation_failure, cancel)) {
            return false;
        }
        std::string decoded_hash;
        if (!digest(decoded, decoded_hash, operation_failure, cancel)) {
            return false;
        }
        const Receipt receipt{schema, identity(), description, object_url, decoded.size(), wire_hash, decoded_hash};
        std::string encoded;
        if (!serialize(receipt, encoded, operation_failure)) {
            return false;
        }
        if (encoded.empty() || encoded.size() > 32768) {
            operation_failure = bad(localization::message("message.cdn.iw_ff24_cache_receipt_exceeds_original_limit"));
            return false;
        }
        std::optional<CdnData> existing;
        if (!probe(existing, operation_failure)) {
            return false;
        }
        if (existing) {
            if (existing->data.bytes != decoded) {
                operation_failure = diagnostics::Failure{"ambiguous_stream",
                    localization::message("message.cdn.iw_ff24_published_cache_conflicts_with_download")};
                return false;
            }
            return hit(std::move(*existing), operation_output, operation_failure);
        }
        Bytes output;
        output.reserve(8 + encoded.size() + wire.size());
        output.insert(output.end(), {'Q', 'C', '2', '3'});
        for (unsigned n = 0; n < 4; ++n) {
            output.push_back(static_cast<std::uint8_t>(encoded.size() >> (8 * n)));
        }
        output.insert(output.end(), encoded.begin(), encoded.end());
        output.insert(output.end(), wire.begin(), wire.end());
        if (!io::publish_atomically(path,
                std::as_bytes(std::span(output)),
                operation_failure,
                cancel,
                [&](diagnostics::Failure &publication_issue) {
            if (!streams.verify(publication_issue)) {
                return false;
            }
            std::filesystem::file_status type;
            if (!io::query_link_status(path, type, publication_issue)) {
                return false;
            }
            if (std::filesystem::exists(type)) {
                if (!ordinary(path, false, publication_issue)) {
                    return false;
                }
            }
            return true;
        })) {
            return false;
        }

        std::optional<CdnData> found;
        if (!cached(path, entry, extent, decoder, found, operation_failure, cancel)) {
            return false;
        }
        if (!found) {
            operation_failure = bad(localization::message("message.cdn.iw_ff24_published_cache_is_missing"));
            return false;
        }
        found->data.source = object_url;
        operation_output = std::move(*found);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
