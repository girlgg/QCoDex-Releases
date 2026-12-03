#include <qcodex/localization/message.hpp>
// KAPI23 source discovery and bounded object probes from catalog/assets/{xsub,xpak}.rs.
#include "containers.hpp"
#include <qcodex/measurement/scope.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        bool region(std::uint64_t at,
            std::uint64_t size,
            std::uint64_t total,
            const char *code,
            diagnostics::Failure &operation_failure) {
            if (at > total || size > total - at) {
                operation_failure = diagnostics::Failure{code,
                    qcodex::localization::message("message.containers.kapi_source_region_exceeds_its_physical_file")};
                return false;
            }
            return true;
        }
        bool magic(ByteSpan b) {
            return b.size() >= 8 &&
                (std::equal(b.begin(), b.begin() + 8, "IWffa100") || std::equal(b.begin(), b.begin() + 8, "IWffd100"));
        }
        bool read(const io::ReadOnlyFile &f,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Bytes b(size);
            if (!f.read_into(at, std::as_writable_bytes(std::span(b)), operation_failure, stop)) {
                return false;
            }

            operation_output = std::move(b);
            return true;
        }
    } // namespace
    bool container_source(const std::filesystem::path &path) {
        if (io::filename_equals(path.extension(), L".xsub")) {
            return true;
        }
        auto name = path.filename().native();
        for (auto &c : name) {
            if (c >= L'A' && c <= L'Z') {
                c += 32;
            }
        }
        return name.ends_with(L"_cdn.xpak");
    }
    bool ContainerDirectory::open(const std::filesystem::path &path,
        ContainerDirectory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        io::ReadOnlyFile file;
        if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
            return false;
        }
        QCODEX_MEASURE_COUNT(Ff25::ContainerInputsOpened, 1);
        return open(std::make_shared<io::ReadOnlyFile>(std::move(file)), operation_output, operation_failure, stop);
    }
    bool ContainerDirectory::open(std::shared_ptr<const io::ReadOnlyFile> file,
        ContainerDirectory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &path = file->path();
        ContainerDirectory result;
        result.container_file = std::move(file);
        result.is_remote = !io::filename_equals(path.extension(), L".xsub");
        const auto size = result.container_file->opened_observation().size;
        const auto code = result.is_remote ? "invalid_cdn" : "invalid_xsub";
        if (!container_source(path) || size < 0x7e8 || (result.is_remote && size > 64 * 1024 * 1024)) {
            operation_failure = diagnostics::Failure{
                code, localization::message("message.containers.unsupported_or_truncated_kapi_source")};
            return false;
        }
        result.container_header.resize(0x7e8);
        if (!result.container_file->read_into(
                0, std::as_writable_bytes(std::span(result.container_header)), operation_failure, stop)) {
            return false;
        }

        const auto &h = result.container_header;
        std::uint32_t magic_word;
        if (!u32(h, 0, magic_word, operation_failure)) {
            return false;
        }
        std::uint64_t source_kind;
        if (!u64(h, 16, source_kind, operation_failure)) {
            return false;
        }
        if (magic_word != 0x4950414b || h[6] != 23 || h[7] || source_kind != (result.is_remote ? 4 : 3)) {
            operation_failure = diagnostics::Failure{result.is_remote ? "invalid_cdn" : "unsupported_xsub",
                localization::message("message.containers.unsupported_kapi_source_type_or_version")};
            return false;
        }
        std::uint64_t declared;
        if (!u64(h, 24, declared, operation_failure)) {
            return false;
        }
        if ((result.is_remote || declared) && declared != size) {
            operation_failure = diagnostics::Failure{
                code, localization::message("message.containers.kapi_declared_size_differs_from_file_length")};
            return false;
        }
        const auto checked_region =
            [&](std::uint64_t at, std::uint64_t length, diagnostics::Failure &operation_failure) -> bool {
            if (at > size || length > size - at) {
                operation_failure = diagnostics::Failure{
                    code, localization::message("message.containers.kapi_source_region_exceeds_its_physical_file")};
                return false;
            }
            return true;
        };
        std::uint64_t entry_count;
        if (!u64(h, 0x7a0, entry_count, operation_failure)) {
            return false;
        }
        result.entry_count = entry_count;
        std::uint64_t table_at;
        if (!u64(h, 0x7a8, table_at, operation_failure)) {
            return false;
        }
        result.at = table_at;
        std::uint64_t length;
        if (!u64(h, 0x7b0, length, operation_failure)) {
            return false;
        }
        if (!checked_region(result.at, length, operation_failure)) {
            return false;
        }

        if (result.entry_count > length / 20 ||
            (result.is_remote && (result.entry_count * 20 != length || result.at < 0x7e8))) {
            operation_failure = diagnostics::Failure{
                code, localization::message("message.containers.kapi_row_count_differs_from_hash_region")};
            return false;
        }
        if (!result.is_remote) {
            std::uint64_t data_at;
            if (!u64(h, 0x790, data_at, operation_failure)) {
                return false;
            }
            std::uint64_t data_length;
            if (!u64(h, 0x798, data_length, operation_failure)) {
                return false;
            }
            if (!checked_region(data_at, data_length, operation_failure)) {
                return false;
            }

            std::uint64_t extra_count;
            if (!u64(h, 0x7d0, extra_count, operation_failure)) {
                return false;
            }
            std::uint64_t extra_length;
            if (!u64(h, 0x7e0, extra_length, operation_failure)) {
                return false;
            }
            if (extra_count || extra_length) {
                std::uint64_t extra_at;
                if (!u64(h, 0x7d8, extra_at, operation_failure)) {
                    return false;
                }
                if (!checked_region(extra_at, extra_length, operation_failure)) {
                    return false;
                }
            }
        }
        if (!result.container_file->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

    bool ContainerDirectory::rows(std::uint64_t first,
        std::size_t count,
        fastfile::Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (first > entry_count || count > entry_count - first || count > 262144) {
            operation_failure = diagnostics::Failure{
                "invalid_xsub", qcodex::localization::message("message.containers.kapi_row_window_exceeds_its_table")};
            return false;
        }
        return read(*container_file, this->at + first * 20, count * 20, operation_output, operation_failure, stop);
    }
    bool ContainerDirectory::object(fastfile::ByteSpan row,
        std::uint64_t ordinal,
        asset::SourceObject &operation_output,
        diagnostics::Failure &operation_failure) const {
        using namespace fastfile;
        std::uint64_t key;
        if (!u64(row, 0, key, operation_failure)) {
            return false;
        }
        std::uint64_t packed;
        if (!u64(row, 8, packed, operation_failure)) {
            return false;
        }
        const auto at = (packed >> 32) * 128, size = (packed >> 1) & 0x3fffffff;
        if (is_remote) {
            if (at) {
                operation_failure = diagnostics::Failure{"invalid_cdn",
                    qcodex::localization::message("message.containers.cdn_source_has_a_nonzero_local_object_offset")};
                return false;
            }
        } else if (!region(at, size, container_file->opened_observation().size, "invalid_xsub", operation_failure)) {
            return false;
        }
        operation_output = asset::SourceObject{std::format("{:016x}:{}", key, ordinal),
            is_remote ? "ff25-kapi23-cdn-catalog" : "xsub-object",
            ordinal,
            at,
            size,
            is_remote};
        return true;
    }
    bool ContainerDirectory::embedded_input(
        fastfile::ByteSpan row, std::uint64_t ordinal, EmbeddedInput &output, diagnostics::Failure &failure) const {
        if (is_remote || ordinal >= entry_count) {
            failure = {"source_changed",
                localization::message("message.containers.embedded_fastfile_table_ordinal_is_absent")};
            return false;
        }
        asset::SourceObject found;
        std::uint64_t key;
        if (!object(row, ordinal, found, failure) || !fastfile::u64(row, 0, key, failure)) {
            return false;
        }
        EmbeddedInput result;
        result.source = container_file;
        result.locator = {ordinal, key, found.offset, found.size};
        output = std::move(result);
        return true;
    }
    bool ContainerDirectory::fastfile_magic(const asset::SourceObject &object,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (is_remote || object.size < 16) {
            operation_output = bool(false);
            return true;
        }
        fastfile::Bytes b;
        if (!read(*container_file,
                object.offset,
                static_cast<std::size_t>((std::min)(object.size, std::uint64_t{80})),
                b,
                operation_failure,
                stop)) {
            return false;
        }
        std::uint32_t version;
        if (!fastfile::u32(b, 8, version, operation_failure)) {
            return false;
        }
        std::uint32_t revision;
        if (!fastfile::u32(b, 12, revision, operation_failure)) {
            return false;
        }
        if (std::equal(b.begin(), b.begin() + 8, "IWffa100")) {
            operation_output = version == 25 && revision == 1;
            return true;
        }
        if (b.size() < 72 || !std::equal(b.begin(), b.begin() + 8, "IWffd100") || version != 18 || revision != 4 ||
            !std::equal(b.begin() + 56, b.begin() + 64, "IWffa100")) {
            operation_output = bool(false);
            return true;
        }
        std::uint32_t base_version;
        if (!fastfile::u32(b, 64, base_version, operation_failure)) {
            return false;
        }
        std::uint32_t base_revision;
        if (!fastfile::u32(b, 68, base_revision, operation_failure)) {
            return false;
        }
        operation_output = base_version == 25 && base_revision == 1;
        return true;
    }
    bool ContainerDirectory::fastfile_flags(fastfile::ByteSpan raw,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        using namespace fastfile;
        const auto count = raw.size() / 20;
        std::vector<std::uint8_t> flags(count, 0);
        std::vector<std::pair<std::uint64_t, std::size_t>> probes;
        probes.reserve(count);
        if (is_remote) {
            operation_output = std::move(flags);
            return true;
        }
        for (std::size_t n = 0; n < count; ++n) {
            std::uint64_t packed;
            if (!u64(raw, n * 20 + 8, packed, operation_failure)) {
                return false;
            }
            const auto at = (packed >> 32) * 128, size = (packed >> 1) & 0x3fffffff;
            if (size >= 8 && at <= container_file->opened_observation().size &&
                size <= container_file->opened_observation().size - at) {
                probes.emplace_back(at, n);
            }
        }
        std::ranges::sort(probes);
        Bytes buffer(1024 * 1024);
        for (std::size_t first = 0; first < probes.size();) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto begin = probes[first].first;
            auto last = first + 1;
            while (last < probes.size() && probes[last].first - probes[last - 1].first <= 4096 &&
                probes[last].first - begin <= buffer.size() - 8) {
                ++last;
            }
            const auto length = static_cast<std::size_t>(probes[last - 1].first - begin) + 8;
            diagnostics::Failure loaded_failure;
            const bool loaded = container_file->read_into(
                begin, std::as_writable_bytes(std::span(buffer).first(length)), loaded_failure, stop);
            if (loaded) {
                for (auto n = first; n < last; ++n) {
                    flags[probes[n].second] =
                        magic(ByteSpan(buffer).subspan(static_cast<std::size_t>(probes[n].first - begin), 8)) ? 1 : 0;
                }
            } else if (loaded_failure.system_error) {
                for (auto n = first; n < last; ++n) {
                    flags[probes[n].second] = 2;
                }
            } else {
                operation_failure = loaded_failure;
                return false;
            }
            first = last;
        }
        operation_output = std::move(flags);
        return true;
    }
    bool ContainerDirectory::verify_region(
        const EmbeddedRegion &target, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        if (is_remote || target.ordinal >= entry_count) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.containers.embedded_fastfile_table_ordinal_is_absent")};
            return false;
        }
        fastfile::Bytes row;
        if (!rows(target.ordinal, 1, row, operation_failure, stop)) {
            return false;
        }
        asset::SourceObject found;
        if (!object(row, target.ordinal, found, operation_failure)) {
            return false;
        }
        std::uint64_t key;
        if (!fastfile::u64(row, 0, key, operation_failure)) {
            return false;
        }
        bool is_fastfile;
        if (!fastfile_magic(found, is_fastfile, operation_failure, stop)) {
            return false;
        }
        if (key != target.key || found.offset != target.offset || found.size != target.size || !is_fastfile) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.containers.embedded_fastfile_identity_or_byte_range_changed")};
            return false;
        }
        return container_file->verify(operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native
