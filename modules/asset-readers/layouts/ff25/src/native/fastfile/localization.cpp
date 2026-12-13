#include <qcodex/localization/message.hpp>
#include "localization.hpp"
#include "localized_strings.hpp"
#include "../model_record.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile {
    bool localization_record(const zone::Session &session,
        const ModelLayouts &layouts,
        std::size_t ordinal,
        asset::LocalizedEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        strings::Codec selected) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const qcodex::asset_readers::ff25::native::fastfile::zone::Record *read_1;
        if (!session.record(ordinal, read_1, operation_failure)) {
            return false;
        }
        const auto &record = (*read_1);
        if (record.kind != 55 && record.kind != 239) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.source.this_occurrence_has_no_text_reader")};
            return false;
        }
        if (record.diagnostic) {
            operation_failure = diagnostics::Failure{record.diagnostic->code, record.diagnostic->message};
            return false;
        }
        if (!record.header) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message("message.localization.localization_record_body_was_not_materialized")};
            return false;
        }
        const auto header = *record.header;
        const auto *configured = layouts.features.root_for_extent(record.kind, header.size);
        if (!configured) {
            operation_failure = {"unsupported_layout", "FF25 localized string has no matching record declaration"};
            return false;
        }
        const auto &layout = configured->wire;
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
        if (!session.subview(header, 0, layout.size, read_2, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!session.bytes(read_2, bytes, operation_failure, cancel)) {
            return false;
        }
        asset::LocalizedEntry entry;
        entry.ordinal = record.ordinal;
        entry.key =
            zone::decode<std::uint64_t>(bytes.subspan(layout.at("registered_asset_key"), sizeof(std::uint64_t)));
        entry.registered_key = record.name_key;
        if (diagnostics::Failure decoded_failure; ![&]() -> bool {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
            if (!session.resolve(header, layout.at("value"), read_1, decoded_failure, cancel)) {
                return false;
            }
            if (const auto text = read_1) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan wire;
                if (!session.bytes(*text, wire, decoded_failure, cancel)) {
                    return false;
                }
                if (wire.empty() || wire.back() != 0) {
                    decoded_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.localization.localization_string_is_not_terminated")};
                    return false;
                }
                const auto raw = wire.first(wire.size() - 1);
                entry.raw = Bytes(raw.begin(), raw.end());
                std::string decoded_text;
                if (!strings::decode(raw, decoded_text, decoded_failure, cancel, selected)) {
                    return false;
                }
                entry.text = std::move(decoded_text);
            }

            return true;
        }()) {
            const auto &error = decoded_failure;
            if (error.kind == diagnostics::FailureKind::cancelled ||
                (!asset::isolatable_content_error(error.code) && !strings::isolatable_decode_error(error.code) &&
                    error.code != "unsupported_reference_state")) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            entry.decode_error = asset::SourceDecodeError{error.code, error.message};
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(entry);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile
