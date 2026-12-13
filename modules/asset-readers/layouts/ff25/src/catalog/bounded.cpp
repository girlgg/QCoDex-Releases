#include <format>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "bounded.hpp"
#include "../native/fastfile/localized_strings.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::asset_readers::ff25::catalog_detail {
    bool bounded_asset(const source::SourceContext &context,
        const asset::AssetRef &ref,
        const ff::SourceInputLoader &loader,
        BoundedAsset &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool include_body) {
        Occurrence target;
        if (!occurrence(ref, target, operation_failure)) {
            return false;
        }
        std::shared_ptr<const ff::RangedSource> ranged;
        if (!loader.range_source(
                context, ref.source_path, ref.source_revision, ranged, operation_failure, stop, {}, target.region)) {
            return false;
        }
        BoundedAsset result;
        const auto *directory = &ranged->input.directory;
        result.receipt = ranged->input.receipt;
        result.source_changelist = ranged->input.payload.source_changelist;
        if (!ranged->available) {
            if (!loader.read(context,
                    ref.source_path,
                    result.full,
                    operation_failure,
                    stop,
                    {},
                    target.region,
                    nullptr,
                    ranged)) {
                return false;
            }
            result.receipt = result.full->receipt;
            directory = &result.full->directory;
        }
        if (result.receipt.input_sha256 != ref.source_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.bounded.asset_ff_fp_content_changed_refresh_the_catalog")};
            return false;
        }
        if (target.ordinal >= directory->assets.size()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.bounded.asset_ordinal_is_absent_from_effective_metadata")};
            return false;
        }
        const auto row = directory->assets[static_cast<std::size_t>(target.ordinal)];
        if (row.type_hash != target.type || ref.native_key != std::format("0x{:016x}", row.key)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.bounded.asset_identity_or_serialized_extent_differs_from_the_catalog")};
            return false;
        }
        result.range = row;
        if (ranged->available) {
            if (!ranged->region.cpu->reserve(row.size, result.charge, operation_failure) ||
                !ranged->blocks->read(row.offset, row.size, result.selected, operation_failure, stop)) {
                return false;
            }
            result.charge.observe(result.selected.capacity());
            ranged->blocks->measure();
        }
        if (!result.receipt.lease->verify(operation_failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (include_body) {
            ff::WireInput wire;
            if (result.full) {
                wire = ff::WireInput(result.full->payload);
                wire.owner = result.full;
            } else {
                wire = ff::WireInput(ranged->input.payload);
                wire.extent = static_cast<std::size_t>(ranged->body_size);
                wire.owner = ranged;
                wire.source_blocks = ranged->blocks;
            }
            result.body = wire.body_view(row.offset);
        }
        operation_output = std::move(result);
        return true;
    }
    bool bounded_localize(ff::ByteSpan bytes,
        const ff::AssetRange &range,
        const iw_fastfile::RecordLayout &layout,
        std::uint64_t ordinal,
        asset::LocalizedEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        native::strings::Codec selected) {
        QCODEX_MEASURE_SCOPE(Ff25::Localization::BoundedDecode);
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        asset::LocalizedEntry out;
        out.ordinal = ordinal;
        out.registered_key = range.key;
        if (diagnostics::Failure decoded_failure; ![&]() -> bool {
            if (bytes.size() < layout.size) {
                decoded_failure = diagnostics::Failure{"record_size_mismatch",
                    qcodex::localization::message("message.bounded.localization_header_is_shorter_than_its_layout",
                        {std::to_string(layout.size)})};
                return false;
            }
            std::uint64_t read_1;
            if (!ff::u64(bytes, layout.at("registered_asset_key"), read_1, decoded_failure)) {
                return false;
            }
            out.key = read_1;
            std::uint64_t pointer;
            if (!ff::u64(bytes, layout.at("value"), pointer, decoded_failure)) {
                return false;
            }
            if (!pointer) {
                if (bytes.size() != layout.size) {
                    decoded_failure = diagnostics::Failure{"record_size_mismatch",
                        qcodex::localization::message(
                            "message.bounded.null_localization_pointer_has_trailing_serialized_bytes")};
                    return false;
                }
                return true;
            }
            if (!(pointer & (1ull << 60)) || (pointer & (1ull << 63))) {
                decoded_failure = diagnostics::Failure{"unsupported_reference_state",
                    qcodex::localization::message(
                        "message.bounded.localization_value_requires_a_shared_reference_pool")};
                return false;
            }
            const auto wire = bytes.subspan(layout.size);
            if (wire.empty() || wire.back() != 0) {
                decoded_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.bounded.inline_localization_string_lacks_its_terminating_byte")};
                return false;
            }
            const auto raw = wire.first(wire.size() - 1);
            if (std::ranges::find(raw, std::uint8_t{0}) != raw.end()) {
                decoded_failure = diagnostics::Failure{"record_size_mismatch",
                    qcodex::localization::message(
                        "message.bounded.inline_localization_extent_contains_bytes_after_its_terminator")};
                return false;
            }
            out.raw = ff::Bytes(raw.begin(), raw.end());
            std::string text;
            if (!native::strings::decode(raw, text, decoded_failure, stop, selected)) {
                return false;
            }
            out.text = std::move(text);
            return true;
        }()) {
            if (decoded_failure.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = decoded_failure;
                return false;
            }
            out.decode_error = asset::SourceDecodeError{decoded_failure.code, decoded_failure.message};
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
