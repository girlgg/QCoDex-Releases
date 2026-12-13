#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
#include "names.hpp"
#include "../native/text_layout.hpp"
#include "source_input.hpp"
#include "../native/fastfile.hpp"
#include "../native/serialization/content.hpp"
#include "../native/scriptstrings.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool localize(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const std::filesystem::path &path,
        asset::SourceLocalization &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const asset::SourceProgressSink &progress,
        const asset::LocalizationReadOptions &options) {
        // 与load_records相同：聚合导航根只提供已发现成员，不能直接作为FF物理根。
        if (!installation.members.empty()) {
            const auto declared = description();
            const source::SourceContext *selected_context = nullptr;
            for (const auto &member : installation.members) {
                if (member.identity == declared.identity && member.adapter_revision == declared.adapter_revision &&
                    io::path_key(member.asset_root) == io::path_key(path.parent_path())) {
                    if (selected_context) {
                        failure = {"ambiguous_source",
                            "FF24 localization source matches multiple discovered installation members"};
                        return false;
                    }
                    selected_context = &member;
                }
            }
            if (!selected_context) {
                failure = {"source_changed", "FF24 localization source has no matching discovered installation member"};
                return false;
            }
            return localize(cpu_cache, *selected_context, path, output, failure, cancel, progress, options);
        }
        const auto &encoding = options.encoding.empty() ? installation.text_encoding : options.encoding;
        if (!encoding.empty() && encoding != "ff24") {
            failure = {"unsupported_string_encoding", "FF24 localization requires its fixed ff24 encoding"};
            return false;
        }
        std::filesystem::path checked;
        if (!checked_path(installation, path, checked, failure)) {
            return false;
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, cancel)) {
            return false;
        }
        std::shared_ptr<const PreparedSource> prepared;
        if (!prepare_source(cpu_cache, installation, checked, decoder, prepared, failure, cancel)) {
            return false;
        }
        const auto &lease = prepared->lease;
        auto reader = std::make_shared<native::Reader>(
            lease->file, lease->patch, decoder, cpu_cache->budget(), cancel, false, prepared->input);
        native::Directory directory;
        if (!reader->initialize(failure) || !reader->directory(directory, failure)) {
            return false;
        }
        std::optional<std::size_t> last;
        for (std::size_t n = 0; n < directory.entries.size(); ++n) {
            if (directory.entries[n].kind == 59) {
                last = n;
            }
        }
        native::serialization::Memory records;
        if (last && !native::serialization::read(reader, directory, *last, records, failure, cancel)) {
            return false;
        }
        const auto &layout = reader->text_layouts().localize;
        const auto descriptor = description();
        asset::SourceLocalization result;
        result.identity = descriptor.identity;
        result.adapter_revision = descriptor.adapter_revision;
        result.reader_revision = descriptor.reader_revision;
        result.path = checked;
        result.format = "ff24-fastfile-iwffa100-v24";
        result.encoding = "ff24";
        result.lease = lease;
        result.components = lease->components();
        result.patched = reader->patched();
        result.declared_asset_slots = directory.entries.size();
        result.parsed_asset_slots = last ? *last + 1 : 0;
        result.consumed_bytes = last ? records.consumed : directory.body_offset;
        if (!lease->verified_observation_key(result.input_sha256, failure, cancel) ||
            !lease->observation_key(result.observation_key, failure)) {
            return false;
        }
        for (std::size_t n = 0; last && n <= *last; ++n) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (directory.entries[n].kind != 59) {
                continue;
            }
            asset::LocalizedEntry entry;
            entry.ordinal = n;
            std::optional<std::size_t> root;
            if (!records.resolve_asset(records.table + n * 16 + 8, 59, layout.size, root, failure)) {
                return false;
            }
            if (!root) {
                failure = {"invalid_content", "FF24 localization directory contains a null record"};
                return false;
            }
            native::ByteSpan header;
            std::uint64_t key;
            if (!records.bytes(*root, layout.size, header, failure) ||
                !native::u64(header, layout.at("registered_asset_key"), key, failure)) {
                return false;
            }
            entry.key = key & 0x7fffffffffffffffull;
            entry.registered_key = key;
            std::optional<std::size_t> text;
            if (!records.resolve(*root + layout.at("value"), 1, text, failure)) {
                return false;
            }
            if (key >> 63) {
                entry.decode_error = {"unsupported_reference_state", "FF24 localization has no real local body"};
            } else if (text) {
                std::string raw;
                bool terminated;
                if (!records.text(*text, records.size() - *text, raw, terminated, failure)) {
                    return false;
                }
                if (!terminated) {
                    failure = {"invalid_content", "FF24 localization has no physical terminator"};
                    return false;
                }
                entry.raw = std::vector<std::uint8_t>(raw.begin(), raw.end());
                std::string decoded;
                diagnostics::Failure decode_failure;
                if (native::decode_scriptstring(*entry.raw, decoded, decode_failure)) {
                    entry.text = std::move(decoded);
                } else {
                    entry.decode_error = {decode_failure.code, decode_failure.message};
                }
            }
            result.entries.push_back(std::move(entry));
            if (progress) {
                progress({asset::SourcePhase::content, n + 1, result.parsed_asset_slots});
            }
        }
        if (!lease->verify(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool file_names_needed(const asset::FileNameTarget &target) {
        return !target.object && target.source.format == "ff24-fastfile-iwffa100-v24";
    }
    bool file_names(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::FileNameTarget &target,
        asset::SourceNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto d = description();
        if (!file_names_needed(target) || target.ordinal_base || target.input_sha256.empty() ||
            target.input_sha256 != target.source.revision || target.source.identity != installation.identity ||
            target.source.adapter_revision != d.adapter_revision ||
            target.source.reader_revision != d.reader_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.names.iw_ff24_name_target_differs_from_its_indexed_ff_input")};
            return false;
        }
        std::shared_ptr<const PreparedIndex> prepared;
        if (!prepare_index(cpu_cache, installation, target.source.path, prepared, operation_failure, cancel)) {
            return false;
        }
        const auto &facts = prepared->facts;
        if (facts.input_sha256 != target.input_sha256 || facts.declared_asset_slots != target.declared_slots ||
            (target.source.observation_key && facts.observation_key != target.source.observation_key)) {
            operation_failure = {"source_changed", "Name input differs from the indexed source facts"};
            return false;
        }
        asset::SourceNames result;
        if (!index_names(*prepared, result, operation_failure, cancel)) {
            return false;
        }
        result.target = target;
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
