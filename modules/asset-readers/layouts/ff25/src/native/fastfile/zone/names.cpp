#include <qcodex/localization/message.hpp>
#include "zone.hpp"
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
    std::optional<std::size_t> asset_identity_offset(std::uint32_t kind) {
        if ((kind >= 15 && kind <= 25) || kind == UINT32_MAX) {
            return {};
        }
        return (kind == 81 || kind == 212 || kind == 337 || kind == 388) ? 0x20
            : (kind == 136 || kind == 145)                               ? 0x18
            : kind == 158                                                ? 0x40
                                                                         : 0;
    }
    bool asset_identity(
        std::uint32_t kind, ByteSpan header, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        if (kind >= 15 && kind <= 25) {
            operation_output = unnamed_identity;
            return true;
        }
        const auto at = asset_identity_offset(kind).value_or(0);
        if (at > header.size() || 8 > header.size() - at) {
            operation_failure = diagnostics::Failure{"invalid_input",
                qcodex::localization::message("message.names.asset_identity_field_exceeds_materialized_header")};
            return false;
        }
        operation_output = decode<std::uint64_t>(header.subspan(at, 8));
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
