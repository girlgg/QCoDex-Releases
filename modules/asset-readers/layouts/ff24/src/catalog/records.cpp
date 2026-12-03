#include <qcodex/cache/contracts.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "records.hpp"
#include "types.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <charconv>
#include <format>
#include <chrono>
#include <iostream>
#include <syncstream>
#include <limits>
#include <qcodex/serialization/json.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    /// @brief 原始记录读取的计时和字节观察；共享输入计数为本次读取窗口内同源累计工作。
    struct RecordLoadObservation {
        std::string schema = "qcodex.ff24-record-load-observation/1", source_id;
        bool partial = false;
        std::uint64_t zone_bytes = 0, records_bytes = 0, blocks = 0, read_calls = 0, read_bytes = 0;
        double setup_ms = 0, read_ms = 0, decompress_ms = 0, append_ms = 0, patch_ms = 0, native_other_ms = 0;
        double hash_ms = 0, verification_ms = 0, total_ms = 0;
    };
    bool occurrence(const asset::AssetRef &ref, Occurrence &operation_output, diagnostics::Failure &operation_failure) {
        const auto &p = ref.payload;
        if (ref.object_key || !ref.native_key || p.provider_id != "native" || p.format != "ff24.zone-occurrence" ||
            p.version != 2 || p.bytes.size() != 9 || p.bytes[0] > 1) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                localization::message("message.records.iw_ff24_occurrence_is_not_a_registered_native_record")};
            return false;
        }
        const auto ordinal = ref.ordinal;
        std::uint32_t kind = 0;
        const auto &type = ref.type_id;
        const auto parsed_type = type.size() == 18
            ? std::from_chars(type.data() + 10, type.data() + type.size(), kind, 16)
            : std::from_chars_result{};
        if (type.size() != 18 || !type.starts_with("native:24:") || parsed_type.ec != std::errc{} ||
            parsed_type.ptr != type.data() + type.size() || kind >= types.size() ||
            type != std::format("native:24:{:08x}", kind)) {
            operation_failure = {"invalid_record", "FastFile occurrence native type is malformed"};
            return false;
        }
        std::uint64_t key = 0;
        const auto &name = *ref.native_key;
        if (name.size() != 18 || !name.starts_with("0x")) {
            operation_failure = diagnostics::Failure{
                "invalid_record", localization::message("message.records.iw_ff24_native_key_is_not_canonical")};
            return false;
        }
        const auto parsed = std::from_chars(name.data() + 2, name.data() + name.size(), key, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size() ||
            name != std::format("0x{:016x}", key)) {
            operation_failure = diagnostics::Failure{
                "invalid_record", localization::message("message.records.iw_ff24_native_key_differs")};
            return false;
        }
        Occurrence result{kind, static_cast<std::size_t>(ordinal), key, {}};
        if (p.bytes[0]) {
            std::uint64_t origin;
            if (!native::u64(p.bytes, 1, origin, operation_failure)) {
                return false;
            }
            result.origin = static_cast<std::size_t>(origin);
        }
        operation_output = std::move(result);
        return true;
    }
    bool LoadedSource::header(
        const asset::AssetRef &ref, std::size_t &operation_output, diagnostics::Failure &operation_failure) const {
        Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (ref.identity != anchor.identity || ref.adapter_revision != anchor.adapter_revision ||
            ref.reader_revision != anchor.reader_revision || ref.catalog_id != anchor.catalog_id ||
            ref.source_id != anchor.source_id || ref.source_generation != anchor.source_generation ||
            ref.source_path != anchor.source_path || ref.source_revision != anchor.source_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.records.iw_ff24_source_occurrence_differs_from_its_loaded_records")};
            return false;
        }
        return record_header(records, selected, operation_output, operation_failure);
    }
    bool record_header(const native::serialization::Memory &records,
        const Occurrence &selected,
        std::size_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (selected.kind >= types.size() || records.table > std::numeric_limits<std::size_t>::max() - 8 ||
            selected.ordinal > (std::numeric_limits<std::size_t>::max() - records.table - 8) / 16) {
            operation_failure = {"invalid_record", "FF24 occurrence type or table offset is out of range"};
            return false;
        }
        std::optional<std::size_t> at;
        if (!records.resolve_asset(records.table + selected.ordinal * 16 + 8,
                selected.kind,
                types[selected.kind].size,
                at,
                operation_failure)) {
            return false;
        }
        if (!at) {
            operation_failure = diagnostics::Failure{"missing_dependency",
                qcodex::localization::message("message.records.iw_ff24_occurrence_has_a_null_record")};
            return false;
        }
        const auto &type = types[selected.kind];
        auto key = type.fixed_key;
        if (type.key_offset) {
            qcodex::asset_readers::ff24::native::ByteSpan bytes;
            if (!records.bytes(*at + *type.key_offset, 8, bytes, operation_failure)) {
                return false;
            }
            std::uint64_t identity;
            if (!native::u64(bytes, 0, identity, operation_failure)) {
                return false;
            }
            key = identity;
        }
        if (key != std::optional{selected.key}) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.records.iw_ff24_registered_native_key_changed")};
            return false;
        }
        if (selected.origin) {
            const auto found = records.header_origins.find(*at);
            if (found == records.header_origins.end() || found->second != *selected.origin) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message("message.records.iw_ff24_effective_body_header_origin_changed")};
                return false;
            }
        }
        operation_output = *at;
        return true;
    }
    bool load_records(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const compression::Oodle &decoder,
        std::shared_ptr<const LoadedSource> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::optional<std::size_t> last) {
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        // 角色定义读取也会直接进入本层；聚合安装的导航根不是 FF 的物理成员根。
        // 只使用已发现且与完整引用格式、目录均匹配的成员，不据路径扫描新来源。
        if (!installation.members.empty()) {
            const source::SourceContext *selected_context = nullptr;
            for (const auto &member : installation.members) {
                if (member.identity == ref.identity && member.adapter_revision == ref.adapter_revision &&
                    io::path_key(member.asset_root) == io::path_key(ref.source_path.parent_path())) {
                    if (selected_context) {
                        operation_failure = {"ambiguous_source", "FF24 record matches multiple installation members"};
                        return false;
                    }
                    selected_context = &member;
                }
            }
            if (!selected_context) {
                operation_failure = {"source_changed", "FF24 record has no matching discovered installation member"};
                return false;
            }
            return load_records(
                cpu_cache, *selected_context, ref, decoder, operation_output, operation_failure, cancel, last);
        }
        QCODEX_MEASURE_SCOPE(Ff24::ModelSource);
        using Clock = std::chrono::steady_clock;
        const auto started = Clock::now();
        const auto milliseconds = [](auto duration) {
            return std::chrono::duration<double, std::milli>(duration).count();
        };
        Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        const auto d = description();
        if (ref.identity != d.identity || ref.identity != installation.identity ||
            ref.adapter_revision != d.adapter_revision || ref.reader_revision != d.reader_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.records.iw_ff24_record_belongs_to_another_source_reader")};
            return false;
        }
        std::filesystem::path path;
        if (!checked_path(installation, ref.source_path, path, operation_failure)) {
            return false;
        }
        std::shared_ptr<const PreparedSource> prepared;
        if (!prepare_source(cpu_cache, installation, path, decoder, prepared, operation_failure, cancel)) {
            return false;
        }
        const auto &lease = prepared->lease;
        if (ref.source_observation) {
            std::optional<std::string> observed;
            if (!lease->observation_key(observed, operation_failure)) {
                return false;
            }
            if (ref.source_observation != observed) {
                operation_failure = diagnostics::Failure{"source_changed",
                    localization::message(
                        "message.records.iw_ff24_record_physical_observation_changed_refresh_its_catalog")};
                return false;
            }
        }
        const auto native_started = Clock::now();
        auto reader_owner = std::make_shared<native::Reader>(
            lease->file, lease->patch, decoder, cpu_cache->budget(), cancel, false, prepared->input);
        auto &reader = *reader_owner;
        if (!reader.initialize(operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff24::native::Directory directory;
        if (!reader.directory(directory, operation_failure)) {
            return false;
        }
        if (selected.ordinal >= directory.entries.size() || directory.entries[selected.ordinal].kind != selected.kind ||
            (last && (*last < selected.ordinal || *last >= directory.entries.size()))) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.records.iw_ff24_record_ordinal_type_changed")};
            return false;
        }
        auto result = std::make_shared<LoadedSource>();
        result->anchor = ref;
        const auto end = last.value_or(directory.entries.empty() ? 0 : directory.entries.size() - 1);
        qcodex::asset_readers::ff24::native::serialization::Memory read_2;
        const auto model_ordinal = last == selected.ordinal && selected.kind == 9 ? last : std::nullopt;
        const auto observed_ordinal =
            last == selected.ordinal && observed_record_type(selected.kind) ? last : std::nullopt;
        if (!native::serialization::read(reader_owner,
                directory,
                end,
                read_2,
                operation_failure,
                cancel,
                model_ordinal,
                observed_ordinal,
                selected.ordinal)) {
            return false;
        }
        result->records = std::move(read_2);
        result->complete = (end + 1 >= directory.entries.size()) && result->records.consumed == reader.zone_size();
        if (!last && !result->complete) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message(
                    "message.records.iw_ff24_dependency_did_not_consume_the_complete_effective_body")};
            return false;
        }
        const auto native_ready = Clock::now();
        std::string revision;
        if (!lease->verified_observation_key(revision, operation_failure, cancel)) {
            return false;
        }
        if (revision != ref.source_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.records.iw_ff24_records_differ_from_their_catalog_source_revision")};
            return false;
        }
        auto &receipt = result->receipt;
        receipt.identity = d.identity;
        receipt.adapter_revision = d.adapter_revision;
        receipt.reader_revision = d.reader_revision;
        receipt.path = path;
        receipt.format = "ff24-fastfile-iwffa100-v24";
        receipt.input_sha256 = std::move(revision);
        receipt.components = lease->components();
        receipt.patched = reader.patched();
        std::optional<std::string> read_3;
        if (!lease->observation_key(read_3, operation_failure)) {
            return false;
        }
        receipt.observation_key = read_3;
        receipt.lease = lease;
        result->original_storage_bytes = result->records.size() + reader.bytes().size();
        std::size_t operation_checked;
        if (!result->header(ref, operation_checked, operation_failure)) {
            return false;
        }

        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &s = reader.statistics();
        const auto native_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(native_ready - native_started).count();
        const RecordLoadObservation observation{"qcodex.ff24-record-load-observation/1",
            ref.source_id,
            last.has_value(),
            reader.zone_size(),
            result->records.size(),
            s.blocks,
            s.read_calls,
            s.read_bytes,
            milliseconds(native_started - started),
            double(s.read_ns) / 1e6,
            double(s.decompress_ns) / 1e6,
            double(s.append_ns) / 1e6,
            double(s.patch_ns) / 1e6,
            (double(native_ns) - double(s.read_ns) - double(s.decompress_ns) - double(s.append_ns) -
                double(s.patch_ns)) /
                1e6,
            0,
            milliseconds(Clock::now() - native_ready),
            milliseconds(Clock::now() - started)};
        std::string observation_text;
        if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(observation, observation_text)) {
            operation_failure = {"invalid_content", glz::format_error(error, observation_text)};
            return false;
        }
        std::osyncstream(std::clog) << observation_text << '\n';
        reader.finish_preparation();
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
