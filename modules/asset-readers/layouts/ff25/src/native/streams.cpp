#include <qcodex/measurement/scope.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
// Local XSUB v23 extraction from the frozen catalog/assets/streams.rs.
#include "streams.hpp"
#include <qcodex/compression/lz4.hpp>
#include "fastfile/transport.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_stream", std::move(message)};
        }
        bool slice(ByteSpan b,
            std::size_t at,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            if (at > b.size() || size > b.size() - at) {
                operation_failure =
                    invalid(qcodex::localization::message("message.streams.xsub_object_range_exceeds_input"));
                return false;
            }
            operation_output = b.subspan(at, size);
            return true;
        }
        bool u16(ByteSpan b, std::size_t at, std::uint16_t &operation_output, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan value_input_value;
            if (!slice(b, at, 2, value_input_value, operation_failure)) {
                return false;
            }
            auto value = std::move(value_input_value);
            operation_output = std::uint16_t(value[0]) | (std::uint16_t(value[1]) << 8);
            return true;
        }
        bool add(std::size_t a, std::size_t b, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (b > SIZE_MAX - a) {
                operation_failure = invalid(qcodex::localization::message("message.streams.xsub_range_overflow"));
                return false;
            }
            operation_output = a + b;
            return true;
        }
        bool read_bytes(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            Bytes out(size);
            if (!file.read_into(at, std::as_writable_bytes(std::span(out)), operation_failure, cancel)) {
                return false;
            }

            operation_output = std::move(out);
            return true;
        }
        using Paths = std::vector<std::filesystem::path>;
        bool package_paths(const std::filesystem::path &root,
            Paths &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) {
            Paths paths;
            std::error_code error;
            std::filesystem::directory_iterator entries(root, error), end;
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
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

                const auto &item = *entries;
                const auto status = item.symlink_status(error);
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
                if (std::filesystem::is_regular_file(status) && !std::filesystem::is_symlink(status) &&
                    io::filename_equals(item.path().extension(), L".xsub")) {
                    paths.push_back(item.path());
                }
            }
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            std::ranges::sort(paths);
            operation_output = std::move(paths);
            return true;
        }
        bool stream_roots(const source::SourceContext &installation,
            Paths &operation_output,
            diagnostics::Failure &operation_failure) {
            std::filesystem::path asset_root;
            if (!io::resolve_path(installation.asset_root, asset_root, operation_failure)) {
                return false;
            }
            Paths roots{std::move(asset_root)};
            const auto ff = source_description();
            const auto container = container_description();
            for (const auto &ancestor : installation.ancestor_sources) {
                if (!((ancestor.identity == ff.identity && ancestor.adapter_revision == ff.adapter_revision) ||
                        (ancestor.identity == container.identity &&
                            ancestor.adapter_revision == container.adapter_revision))) {
                    continue;
                }
                std::filesystem::path root;
                if (!io::resolve_path(ancestor.asset_root, root, operation_failure)) {
                    return false;
                }
                const auto relative = roots.front().lexically_relative(root);
                if (relative.empty() || relative == L"." || *relative.begin() == L"..") {
                    operation_failure = diagnostics::Failure{"invalid_source_context",
                        qcodex::localization::message("message.streams.shared_source_is_not_an_ancestor")};
                    return false;
                }
                if (std::ranges::find(roots, root) == roots.end()) {
                    roots.push_back(root);
                }
            }
            operation_output = std::move(roots);
            return true;
        }
        class MembershipLease final : public asset::ISourceLease {
        public:
            std::vector<std::pair<std::filesystem::path, Paths>> directories;
            bool verify(diagnostics::Failure &operation_failure) const override {
                for (const auto &[root, paths] : directories) {
                    std::vector<std::filesystem::path> current_value;
                    diagnostics::Failure current_failure;
                    const bool current = package_paths(root, current_value, current_failure);
                    if (!current || current_value != paths) {
                        operation_failure = diagnostics::Failure{
                            "source_changed", localization::message("message.streams.xsub_membership_changed")};
                        return false;
                    }
                }
                return true;
            }
        };
        class BoundLease final : public asset::ISourceLease {
        public:
            BoundLease(std::shared_ptr<const asset::ISourceLease> membership,
                std::shared_ptr<const asset::ISourceLease> parent)
                : membership(std::move(membership)), parent(std::move(parent)) {}
            bool verify(diagnostics::Failure &operation_failure) const override {
                if (this->parent) {
                    if (!this->parent->verify(operation_failure)) {
                        return false;
                    }
                }
                return this->membership->verify(operation_failure);
            }

        private:
            std::shared_ptr<const asset::ISourceLease> membership, parent;
        };
        bool has_container(ByteSpan input) {
            return input.size() >= 2 && input[0] == 0x1d && input[1] == 0xf0;
        }
        bool validate_raw_size(std::size_t size, std::size_t expected, diagnostics::Failure &failure) {
            if (size != expected) {
                failure = invalid(qcodex::localization::message("message.streams.raw_stream_length_differs"));
                return false;
            }
            return true;
        }
        bool decode(ByteSpan input,
            std::uint64_t key,
            std::size_t expected,
            const Oodle &oodle,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            QCODEX_MEASURE_SCOPE(Ff25::DecodeStream);
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!has_container(input)) {
                if (!validate_raw_size(input.size(), expected, operation_failure)) {
                    return false;
                }
                operation_output = Bytes(input.begin(), input.end());
                return true;
            }
            Bytes out(expected);
            std::vector<std::pair<std::size_t, std::size_t>> ranges, payloads;
            std::size_t segment = 0;
            while (segment < input.size()) {
                ByteSpan h;
                if (!slice(input, segment, 23, h, operation_failure)) {
                    return false;
                }
                if (h[0] != 0x1d || h[1] != 0xf0) {
                    operation_failure =
                        invalid(localization::message("message.streams.xsub_container_full_key_differs"));
                    return false;
                }
                std::uint64_t full_key;
                if (!u64(h, 2, full_key, operation_failure)) {
                    return false;
                }
                if (full_key != key) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.streams.xsub_container_full_key_differs"));
                    return false;
                }
                const auto count = h[22];
                if (!count) {
                    break;
                }
                std::size_t read_1;
                if (!add(segment, 23, read_1, operation_failure)) {
                    return false;
                }
                std::size_t table_end;
                if (!add(read_1, static_cast<std::size_t>(count) * 21, table_end, operation_failure)) {
                    return false;
                }
                if (ByteSpan validated_bytes;
                    !slice(input, segment + 23, count * 21, validated_bytes, operation_failure)) {
                    return false;
                }
                auto end = table_end;
                for (std::size_t i = 0; i < count; ++i) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    ByteSpan d;
                    if (!slice(input, segment + 23 + i * 21, 21, d, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_2;
                    if (!u32(d, 1, read_2, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_3;
                    if (!u32(d, 5, read_3, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_4;
                    if (!u32(d, 9, read_4, operation_failure)) {
                        return false;
                    }
                    std::size_t read_5;
                    if (!add(segment, read_4, read_5, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_6;
                    if (!u32(d, 13, read_6, operation_failure)) {
                        return false;
                    }
                    const std::size_t packed = read_2, size = read_3, at = read_5, target = read_6;
                    if (at < table_end || at > input.size() || packed > input.size() - at || target > expected ||
                        size > expected - target || !size) {
                        operation_failure = invalid(
                            qcodex::localization::message("message.streams.invalid_xsub_block_input_or_output_range"));
                        return false;
                    }
                    const auto finish = target + size;
                    const auto payload_end = at + packed;
                    if (std::ranges::any_of(ranges,
                            [&](const auto &r) {
                        return target < r.second && r.first < finish;
                    }) ||
                        std::ranges::any_of(payloads, [&](const auto &r) {
                        return at < r.second && r.first < payload_end;
                    })) {
                        operation_failure =
                            invalid(qcodex::localization::message("message.streams.xsub_block_ranges_overlap"));
                        return false;
                    }
                    ranges.emplace_back(target, finish);
                    payloads.emplace_back(at, payload_end);
                    ByteSpan data;
                    if (!slice(input, at, packed, data, operation_failure)) {
                        return false;
                    }
                    const auto destination = std::span(out).subspan(target, size);
                    switch (d[0]) {
                    case 0: {
                        if (data.size() != destination.size()) {
                            operation_failure = invalid(
                                qcodex::localization::message("message.streams.xsub_decoded_block_length_differs"));
                            return false;
                        }
                        std::ranges::copy(data, destination.begin());
                        break;
                    }
                    case 3: {
                        if (!compression::decode_lz4(data, destination, operation_failure, cancel)) {
                            return false;
                        }
                        break;
                    }
                    case 6: {
                        if (!oodle.decompress(data, destination, operation_failure, cancel)) {
                            return false;
                        }
                        break;
                    }
                    default: {
                        operation_failure =
                            invalid(qcodex::localization::message("message.streams.unsupported_xsub_block_codec"));
                        return false;
                    }
                    }
                    end = (std::max)(end, payload_end);
                }
                std::size_t read_11;
                if (!add(end, 127, read_11, operation_failure)) {
                    return false;
                }
                segment = read_11 / 128 * 128;
            }
            std::ranges::sort(ranges);
            std::size_t covered = 0;
            for (const auto &[start, end] : ranges) {
                if (start != covered) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.streams.xsub_output_contains_a_gap"));
                    return false;
                }
                covered = end;
            }
            if (covered != expected) {
                operation_failure =
                    invalid(qcodex::localization::message("message.streams.xsub_output_length_differs"));
                return false;
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool Streams::open(const std::filesystem::path &root,
        Streams &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::filesystem::path path;
        if (!io::resolve_path(root, path, operation_failure)) {
            return false;
        }
        Streams result;
        if (!result.initialize(Paths{std::move(path)}, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Streams::open(const source::SourceContext &installation,
        Streams &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Paths roots;
        if (!stream_roots(installation, roots, operation_failure)) {
            return false;
        }
        Streams result;
        if (!result.initialize(std::move(roots), operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Streams::open_images(const source::SourceContext &installation,
        Streams &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        cache::ICache *indices) {
        Paths roots;
        if (!stream_roots(installation, roots, operation_failure)) {
            return false;
        }
        const auto ff = source_description();
        const auto container = container_description();
        std::filesystem::path scope_root;
        if (!installation.shared_sources.empty() &&
            !io::resolve_path(installation.dependency_root, scope_root, operation_failure)) {
            return false;
        }
        for (const auto &shared : installation.shared_sources) {
            if (!((shared.identity == ff.identity && shared.adapter_revision == ff.adapter_revision) ||
                    (shared.identity == container.identity && shared.adapter_revision == container.adapter_revision))) {
                continue;
            }
            std::filesystem::path root;
            if (!io::resolve_path(shared.asset_root, root, operation_failure)) {
                return false;
            }
            const auto relation = root.lexically_relative(scope_root);
            if (relation.empty() || *relation.begin() == L"..") {
                operation_failure = {
                    "invalid_source_context", "Shared image stream source is outside its installation"};
                return false;
            }
            if (std::ranges::find(roots, root) == roots.end()) {
                roots.push_back(std::move(root));
            }
        }
        Streams result;
        if (!result.initialize(std::move(roots), operation_failure, cancel, indices)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool Streams::initialize(
        Paths roots, diagnostics::Failure &operation_failure, std::stop_token cancel, cache::ICache *indices) {
        QCODEX_MEASURE_SCOPE(Ff25::OpenStreams);
        Paths paths;
        auto membership = std::make_shared<MembershipLease>();
        for (const auto &root : roots) {
            Paths local;
            if (!package_paths(root, local, operation_failure, cancel)) {
                return false;
            }
            membership->directories.emplace_back(root, local);
            paths.insert(paths.end(), local.begin(), local.end());
        }
        for (const auto &path : paths) {
            io::ReadOnlyFile read_1;
            if (!io::ReadOnlyFile::open(path, read_1, operation_failure)) {
                return false;
            }
            auto file = std::make_shared<io::ReadOnlyFile>(std::move(read_1));
            const auto size = file->opened_observation().size;
            const auto scope = io::path_scope(path.parent_path());
            const auto epoch = indices ? indices->generation(scope) : 0;
            std::string key;
            const auto revision = file->opened_observation().revision_key();
            if (indices && revision) {
                key = "ff25.xsub/1:" + io::path_scope(path) + "|" + *revision;
                if (auto hit = indices->get<std::vector<Entry>>(key, scope)) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!file->verify(operation_failure)) {
                        return false;
                    }
                    packages.push_back({std::move(file), std::move(hit)});
                    continue;
                }
            }
            if (size < 0x7e8) {
                operation_failure = invalid(qcodex::localization::message("message.streams.xsub_header_is_truncated"));
                return false;
            }
            std::vector<std::uint8_t> h;
            if (!read_bytes(*file, 0, 0x7e8, h, operation_failure, cancel)) {
                return false;
            }
            std::uint32_t magic;
            if (!u32(h, 0, magic, operation_failure)) {
                return false;
            }
            if (magic != 0x4950414b || h[6] != 23 || h[7] != 0) {
                operation_failure = invalid(localization::message("message.streams.unsupported_xsub_type_or_version"));
                return false;
            }
            std::uint64_t kind;
            if (!u64(h, 0x10, kind, operation_failure)) {
                return false;
            }
            if (kind != 3) {
                operation_failure =
                    invalid(qcodex::localization::message("message.streams.unsupported_xsub_type_or_version"));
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
            if (count > length / 20 || at > size || length > size - at || count > SIZE_MAX / 20) {
                operation_failure =
                    invalid(qcodex::localization::message("message.streams.xsub_hash_index_exceeds_file_range"));
                return false;
            }
            std::vector<std::uint8_t> raw;
            if (!read_bytes(*file, at, static_cast<std::size_t>(count) * 20, raw, operation_failure, cancel)) {
                return false;
            }
            auto entries = std::make_shared<std::vector<Entry>>();
            entries->reserve(static_cast<std::size_t>(count));
            for (std::size_t n = 0; n < count; ++n) {
                if ((n & 4095) == 0) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                std::uint64_t read_2;
                if (!u64(raw, n * 20, read_2, operation_failure)) {
                    return false;
                }
                std::uint64_t read_3;
                if (!u64(raw, n * 20 + 8, read_3, operation_failure)) {
                    return false;
                }
                entries->push_back({read_2, read_3});
            }
            std::ranges::sort(*entries, {}, &Entry::key);
            if (!file->verify(operation_failure)) {
                return false;
            }

            if (indices && revision) {
                const auto bytes = sizeof(*entries) + entries->capacity() * sizeof(Entry);
                if (!indices->manage(entries, bytes, operation_failure)) {
                    return false;
                }
                indices->retain(std::move(key), entries, bytes, epoch, scope);
            }
            packages.push_back({std::move(file), std::move(entries)});
        }
        if (!membership->verify(operation_failure)) {
            return false;
        }

        this->membership = std::move(membership);
        qcodex::compression::Oodle read_4;
        if (!Oodle::open(read_4, operation_failure, cancel)) {
            return false;
        }
        this->oodle = std::make_unique<Oodle>(std::move(read_4));

        return true;
    }
    bool Streams::read(std::uint64_t key,
        std::size_t expected,
        StreamData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        QCODEX_MEASURE_SCOPE(Ff25::ReadStream);
        if (!expected) {
            operation_failure = invalid(qcodex::localization::message("message.streams.stream_is_empty"));
            return false;
        }
        std::optional<StreamData> found;
        for (const auto &p : packages) {
            auto it = std::ranges::lower_bound(*p.entries, key, {}, &Entry::key);
            for (; it != p.entries->end() && it->key == key; ++it) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto at = (it->packed >> 32) * 128;
                const auto length = (it->packed >> 1) & 0x3fffffff;
                const auto size = p.file->opened_observation().size;
                if (at > size || length > size - at) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.streams.xsub_object_range_exceeds_file"));
                    return false;
                }
                std::vector<std::uint8_t> encoded;
                if (!read_bytes(*p.file, at, static_cast<std::size_t>(length), encoded, operation_failure, cancel)) {
                    return false;
                }
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::vector<std::uint8_t> bytes;
                if (has_container(encoded)) {
                    if (!decode(encoded, key, expected, *this->oodle, bytes, operation_failure, cancel)) {
                        return false;
                    }
                } else if (!validate_raw_size(encoded.size(), expected, operation_failure)) {
                    return false;
                } else {
                    bytes = std::move(encoded);
                }
                if (found && found->bytes != bytes) {
                    operation_failure = diagnostics::Failure{"ambiguous_stream",
                        qcodex::localization::message(
                            "message.streams.different_content_exists_for_the_same_full_stream_key")};
                    return false;
                }
                std::string read_1;
                if (!io::encode_path(p.file->path(), read_1, operation_failure)) {
                    return false;
                }
                found = StreamData{std::move(bytes), std::format("{}#{:016x}", std::move(read_1), key)};
                if (!p.file->verify(operation_failure)) {
                    return false;
                }
            }
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!found) {
            operation_failure = diagnostics::Failure{"missing_stream",
                qcodex::localization::message("message.streams.local_stream_is_absent", {std::format("{:016x}", key)})};
            return false;
        }
        operation_output = std::move(*found);
        return true;
    }
    std::vector<std::shared_ptr<const io::ReadOnlyFile>> Streams::leases() const {
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        for (const auto &p : packages) {
            files.push_back(p.file);
        }
        return files;
    }
    std::shared_ptr<const asset::ISourceLease> Streams::bind_lease(
        std::shared_ptr<const asset::ISourceLease> parent) const {
        return std::make_shared<BoundLease>(this->membership, std::move(parent));
    }
    bool Streams::read_audio_object(std::uint64_t key,
        std::size_t minimum,
        std::size_t maximum,
        bool allow_container,
        StreamData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if (!minimum || maximum < minimum) {
            operation_failure = invalid(qcodex::localization::message("message.streams.invalid_audio_object_bounds"));
            return false;
        }
        std::optional<StreamData> found;
        for (const auto &p : packages) {
            auto it = std::ranges::lower_bound(*p.entries, key, {}, &Entry::key);
            for (; it != p.entries->end() && it->key == key; ++it) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto at = (it->packed >> 32) * 128;
                const auto length = (it->packed >> 1) & 0x3fffffff;
                const auto size = p.file->opened_observation().size;
                if (length > 128 * 1024 * 1024) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message(
                            "message.streams.audio_xsub_storage_length_exceeds_the_original_128_mib_limit")};
                    return false;
                }
                if (at > size || length > size - at) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.streams.xsub_audio_object_range_exceeds_file"));
                    return false;
                }
                std::vector<std::uint8_t> bytes;
                if (!read_bytes(*p.file, at, static_cast<std::size_t>(length), bytes, operation_failure, cancel)) {
                    return false;
                }
                bool container = false;
                if (bytes.size() >= 2) {
                    std::uint16_t marker;
                    if (!u16(bytes, 0, marker, operation_failure)) {
                        return false;
                    }
                    container = marker == 0xf01d;
                }
                if (container) {
                    if (!allow_container) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.streams.standard_audio_object_cannot_use_an_f01d_container"));
                        return false;
                    }
                    std::size_t segment = 0, covered = 0;
                    while (segment < bytes.size()) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        ByteSpan h;
                        if (!slice(bytes, segment, 23, h, operation_failure)) {
                            return false;
                        }
                        std::uint16_t marker;
                        if (!u16(h, 0, marker, operation_failure)) {
                            return false;
                        }
                        if (marker != 0xf01d) {
                            operation_failure =
                                invalid(localization::message("message.streams.audio_container_full_key_differs"));
                            return false;
                        }
                        std::uint64_t full_key;
                        if (!u64(h, 2, full_key, operation_failure)) {
                            return false;
                        }
                        if (full_key != key) {
                            operation_failure = invalid(
                                qcodex::localization::message("message.streams.audio_container_full_key_differs"));
                            return false;
                        }
                        const auto count = h[22];
                        if (!count) {
                            break;
                        }
                        std::size_t header_end;
                        if (!add(segment, 23, header_end, operation_failure)) {
                            return false;
                        }
                        std::size_t table_end;
                        if (!add(header_end, std::size_t(count) * 21, table_end, operation_failure)) {
                            return false;
                        }
                        if (ByteSpan validated_bytes;
                            !slice(bytes, header_end, std::size_t(count) * 21, validated_bytes, operation_failure)) {
                            return false;
                        }
                        std::size_t end = table_end;
                        for (std::size_t n = 0; n < count; ++n) {
                            if ((cancel).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            ByteSpan d;
                            if (!slice(bytes, header_end + n * 21, 21, d, operation_failure)) {
                                return false;
                            }
                            std::uint32_t target;
                            if (!u32(d, 13, target, operation_failure)) {
                                return false;
                            }
                            std::uint32_t decoded;
                            if (!u32(d, 5, decoded, operation_failure)) {
                                return false;
                            }
                            if (decoded > UINT32_MAX - target) {
                                operation_failure = invalid(qcodex::localization::message(
                                    "message.streams.audio_container_output_range_overflows"));
                                return false;
                            }
                            covered = (std::max)(covered, std::size_t(target) + decoded);
                            std::uint32_t read_1;
                            if (!u32(d, 9, read_1, operation_failure)) {
                                return false;
                            }
                            std::size_t read_2;
                            if (!add(segment, read_1, read_2, operation_failure)) {
                                return false;
                            }
                            std::uint32_t read_3;
                            if (!u32(d, 1, read_3, operation_failure)) {
                                return false;
                            }
                            std::size_t read_4;
                            if (!add(read_2, read_3, read_4, operation_failure)) {
                                return false;
                            }
                            end = (std::max)(end, read_4);
                            if (end > bytes.size()) {
                                operation_failure = invalid(qcodex::localization::message(
                                    "message.streams.audio_container_input_range_exceeds_object"));
                                return false;
                            }
                        }
                        std::size_t read_5;
                        if (!add(end, 127, read_5, operation_failure)) {
                            return false;
                        }
                        segment = read_5 / 128 * 128;
                    }
                    if (covered < minimum || covered > maximum) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.streams.audio_container_logical_length_exceeds_declaration"));
                        return false;
                    }
                    std::vector<std::uint8_t> read_6;
                    if (!decode(bytes, key, covered, *this->oodle, read_6, operation_failure, cancel)) {
                        return false;
                    }
                    bytes = std::move(read_6);
                } else if (bytes.size() < minimum || bytes.size() > maximum) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.streams.bare_audio_length_exceeds_declaration"));
                    return false;
                }
                if (found && found->bytes != bytes) {
                    operation_failure = diagnostics::Failure{"ambiguous_stream",
                        qcodex::localization::message(
                            "message.streams.different_audio_exists_for_the_same_full_stream_key")};
                    return false;
                }
                std::string read_7;
                if (!io::encode_path(p.file->path(), read_7, operation_failure)) {
                    return false;
                }
                const auto source = std::format("{}#{:016x}", read_7, key);
                if (!found) {
                    found = StreamData{std::move(bytes), source};
                }
                found->audio_locations.push_back({source, at, length});
                if (!p.file->verify(operation_failure)) {
                    return false;
                }
            }
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!found) {
            operation_failure = diagnostics::Failure{"missing_stream",
                qcodex::localization::message(
                    "message.streams.local_audio_stream_is_absent", {std::format("{:016x}", key)})};
            return false;
        }
        operation_output = std::move(*found);
        return true;
    }
    bool Streams::decode_download(std::span<const std::uint8_t> wire,
        std::uint64_t key,
        std::size_t expected,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        std::vector<std::uint8_t> read_1;
        if (!decode(wire, key, expected, *this->oodle, read_1, operation_failure, cancel)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
