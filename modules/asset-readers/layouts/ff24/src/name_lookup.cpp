#include <qcodex/localization/message.hpp>
// Lookup results provide candidate name evidence.
#include <qcodex/asset_readers/ff24/names.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "formats/ff24.hpp"
#include "name_rules.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff24 {
    names::Key dictionary_asset_key(std::string_view name) {
        return name_rules::hash(name);
    }
    bool lookup_name(const source::FormatIdentity &identity,
        std::string_view domain,
        std::uint64_t key,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::string> candidates,
        std::stop_token stop) {
        if (identity != formats::format_descriptor().identity) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message("message.name-lookup.name_rules_do_not_support_this_iw_ff24_identity")};
            return false;
        }
        if (domain != "asset" && domain != "native:24:asset") {
            operation_failure = diagnostics::Failure{"invalid_name_domain",
                qcodex::localization::message("message.name-lookup.iw_ff24_supports_the_asset_name_domain")};
            return false;
        }
        if (candidates.size() > 100000) {
            operation_failure = diagnostics::Failure{"invalid_name_candidates",
                qcodex::localization::message("message.name-lookup.candidate_name_count_exceeds_100000")};
            return false;
        }
        std::set<std::string_view> unique;
        for (const auto &name : candidates) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (name.empty() || name.size() > 4096) {
                operation_failure = diagnostics::Failure{"invalid_name_candidates",
                    qcodex::localization::message("message.name-lookup.candidate_name_is_empty_or_exceeds_4096_bytes")};
                return false;
            }
            std::wstring wide;
            if (!io::decode_utf8(name, wide, operation_failure)) {
                return false;
            }
            if (std::ranges::any_of(wide, [](wchar_t c) {
                return c < 32 || (c >= 127 && c <= 159);
            })) {
                operation_failure = diagnostics::Failure{"invalid_name_candidates",
                    qcodex::localization::message("message.name-lookup.candidate_name_contains_control_characters")};
                return false;
            }
            unique.insert(name);
        }
        crypto::Sha256 read_1;
        if (!crypto::Sha256::open(read_1, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_1);
        constexpr std::array<std::byte, 1> delimiter = {std::byte{0}};
        for (const auto name : unique) {
            if (!digest.append(std::as_bytes(std::span(name)), operation_failure, stop)) {
                return false;
            }

            if (!digest.append(delimiter, operation_failure, stop)) {
                return false;
            }
        }
        std::string input;
        if (!digest.finish(input, operation_failure, stop)) {
            return false;
        }
        names::ResolvedName result;
        for (const auto name : unique) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (name_rules::hash(name) == (key & name_rules::mask)) {
                result.evidence.push_back({std::string(name),
                    names::EvidenceKind::verified_hash_match,
                    "native:24:asset",
                    std::format("{:016x}", key & name_rules::mask),
                    name_rules::rule,
                    input});
            }
        }
        result.ambiguous = result.evidence.size() > 1;
        if (result.evidence.size() == 1) {
            result.display_name = result.evidence.front().name;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24
