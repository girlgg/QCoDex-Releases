#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "../../model_record.hpp"
#include "../../../name_exchange_rules.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool literal(ByteSpan data,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::size_t n = 0;
            while (n < data.size() &&
                (data[n] == ' ' || data[n] == '\t' || data[n] == '\n' || data[n] == '\r' || data[n] == 11 ||
                    data[n] == 12)) {
                ++n;
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            if (n < data.size() && data[n] >= 128) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.names.literal_asset_key_requires_unverified_game_locale_whitespace_classification")};
                return false;
            }
            const bool negative = n < data.size() && data[n] == '-';
            if (n < data.size() && (data[n] == '+' || data[n] == '-')) {
                ++n;
            }
            if (n + 1 < data.size() && data[n] == '0' && (data[n + 1] == 'x' || data[n + 1] == 'X')) {
                n += 2;
            }
            std::uint64_t value = 0;
            bool overflow = false;
            for (; n < data.size(); ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto c = data[n];
                std::uint64_t digit = 0;
                if (c >= '0' && c <= '9') {
                    digit = c - '0';
                } else if (c >= 'a' && c <= 'f') {
                    digit = c - 'a' + 10;
                } else if (c >= 'A' && c <= 'F') {
                    digit = c - 'A' + 10;
                } else {
                    break;
                }
                if (!overflow) {
                    if (value > (UINT64_MAX - digit) / 16) {
                        overflow = true;
                    } else {
                        value = value * 16 + digit;
                    }
                }
            }
            operation_output = overflow ? UINT64_MAX : negative ? 0 - value : value;
            return true;
        }
    } // namespace
    bool name_identity(ByteSpan wire,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (wire.empty() || wire.back() != 0) {
            operation_failure = diagnostics::Failure{"invalid_input",
                qcodex::localization::message("message.names.asset_reference_name_lacks_a_terminator")};
            return false;
        }
        const auto data = wire.first(wire.size() - 1);
        if (std::ranges::find(data, 0) != data.end()) {
            operation_failure = diagnostics::Failure{"invalid_input",
                qcodex::localization::message("message.names.asset_reference_name_has_an_interior_terminator")};
            return false;
        }
        if (data.empty()) {
            operation_output = 0;
            return true;
        }
        if (data.size() >= 2 && data[0] == '#' && data[1] == 'x') {
            if (data.size() < 3 || data[2] != '4') {
                operation_output = std::uint64_t{0};
                return true;
            }
            std::uint64_t value;
            if (!literal(data.subspan(3), value, operation_failure, cancel)) {
                return false;
            }
            operation_output = value & name_mask;
            return true;
        }
        name_exchange::OrdinaryAssetNameHash hash;
        for (const auto byte : data) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            hash.append(byte);
        }
        operation_output = hash.key();
        return true;
    }
    std::optional<std::size_t> asset_identity_offset(std::uint32_t kind, std::size_t size, const ModelLayouts *layout) {
        if ((kind >= 15 && kind <= 25) || kind == UINT32_MAX) {
            return {};
        }
        if (layout && layout->feature_failure.code.empty()) {
            if (const auto *record = layout->features.root_for_extent(kind, size)) {
                return record->wire.at("registered_asset_key");
            }
            if (const auto found = layout->features.roots.find(kind); found != layout->features.roots.end()) {
                const auto &root = found->second;
                const auto offset = root.fallback->wire.at("registered_asset_key");
                const auto same_key = [offset](const FeatureRecord &record) {
                    return record.wire.at("registered_asset_key") == offset;
                };
                if (std::ranges::all_of(root.alternatives,
                        [&](const auto &branch) {
                    return same_key(*branch.record);
                }) &&
                    (!root.pool_choice || same_key(*root.pool_choice->candidate)) &&
                    (!root.slot_choice || same_key(*root.slot_choice->candidate))) {
                    return offset;
                }
                return {};
            }
        }
        if (layout) {
            const iw_fastfile::RecordLayout *record = nullptr;
            switch (kind) {
            case 0:
            case 1: {
                record = &layout->physics_events.root;
                break;
            }
            case 2: {
                record = &layout->physics_asset.root;
                break;
            }
            case 3: {
                record = &layout->physics_fx.pipeline;
                break;
            }
            case 4: {
                record = &layout->physics_fx.shape;
                break;
            }
            case 5: {
                record = &layout->physics_debug.root;
                break;
            }
            case 6: {
                record = &layout->animation.root;
                break;
            }
            case 7: {
                record = &layout->surface_set;
                break;
            }
            case 8: {
                record = &layout->model;
                break;
            }
            case 10: {
                record = layout->material.for_size(size);
                break;
            }
            case 11: {
                record = &layout->techset.compute;
                break;
            }
            case 12: {
                record = &layout->techset.library;
                break;
            }
            case 13: {
                record = layout->techset.root_for_size(size);
                break;
            }
            case 14: {
                record = &layout->image.root;
                break;
            }
            case 63: {
                record = &layout->rawfile;
                break;
            }
            case 66: {
                record = &layout->string_table;
                break;
            }
            case 134: {
                const auto &ragdoll = layout->physics_asset.ragdoll;
                record = size == ragdoll.cod25.size ? &ragdoll.cod25
                    : size == ragdoll.extended.size ? &ragdoll.extended
                                                    : &ragdoll.root;
                break;
            }
            case 186: {
                record = &layout->sound.root;
                break;
            }
            default: {
                break;
            }
            }
            if (record) {
                if (const auto field = record->fields.find("registered_asset_key");
                    field != record->fields.end() && field->second.width == sizeof(std::uint64_t)) {
                    return field->second.offset;
                }
            }
        }
        return 0;
    }
    bool asset_identity(std::uint32_t kind,
        ByteSpan header,
        const ModelLayouts *layout,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (kind >= 15 && kind <= 25) {
            operation_output = unnamed_identity;
            return true;
        }
        const auto at =
            kind == UINT32_MAX ? std::optional<std::size_t>{0} : asset_identity_offset(kind, header.size(), layout);
        if (!at || *at > header.size() || 8 > header.size() - *at) {
            operation_failure = diagnostics::Failure{"invalid_input",
                qcodex::localization::message("message.names.asset_identity_field_exceeds_materialized_header")};
            return false;
        }
        operation_output = decode<std::uint64_t>(header.subspan(*at, 8));
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
