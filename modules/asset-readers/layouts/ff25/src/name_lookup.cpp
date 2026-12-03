#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff25/names.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "formats/ff25.hpp"
#include "name_exchange_rules.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25 {
    bool lookup_name(const source::FormatIdentity &identity,
        const names::IDictionary &dictionary,
        std::string_view domain,
        std::uint64_t key,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::string> candidates,
        std::stop_token cancel) {
        if (identity != formats::format_descriptor().identity) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message(
                    "message.name-lookup.name_lookup_does_not_support_this_complete_version_identity")};
            return false;
        }
        if (domain != "asset" && domain != "fastfile" && domain != "bone") {
            operation_failure = diagnostics::Failure{"invalid_name_domain",
                qcodex::localization::message("message.name-lookup.name_lookup_supports_asset_fastfile_and_bone")};
            return false;
        }
        constexpr std::uint64_t mask = 0x7fffffffffffffff;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        names::ResolvedName result;
        if (candidates.empty()) {
            const std::array<names::IDictionary::LookupKey, 1> keys = {
                names::IDictionary::LookupKey{std::string(domain), key & mask}};
            qcodex::names::Snapshot snapshot;
            if (!dictionary.lookup(keys, snapshot, operation_failure, cancel)) {
                return false;
            }
            if (snapshot.error) {
                operation_failure = diagnostics::Failure{snapshot.error->code, snapshot.error->message};
                return false;
            }
            if (snapshot.names.size() != 1) {
                operation_failure = diagnostics::Failure{"name_dictionary_failed",
                    qcodex::localization::message(
                        "message.name-lookup.dictionary_result_count_does_not_match_the_request")};
                return false;
            }
            if (snapshot.ready && snapshot.names.front()) {
                const auto &name = *snapshot.names.front();
                if (!name.name.empty()) {
                    result.display_name = name.name;
                }
                result.ambiguous = name.candidates > 1;
            }
            operation_output = std::move(result);
            return true;
        }
        // Lookup (including bone) compares low 63 bits. Exchange bone uses full64.
        if (candidates.size() > 100000) {
            operation_failure = diagnostics::Failure{"invalid_name_candidates",
                qcodex::localization::message("message.name-lookup.candidate_name_count_exceeds_100000")};
            return false;
        }
        std::set<std::string_view> unique;
        for (const auto &name : candidates) {
            if ((cancel).stop_requested()) {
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
            if (!digest.append(std::as_bytes(std::span(name)), operation_failure, cancel)) {
                return false;
            }

            if (!digest.append(delimiter, operation_failure, cancel)) {
                return false;
            }
        }
        std::string input_sha;
        if (!digest.finish(input_sha, operation_failure, cancel)) {
            return false;
        }
        const auto rule = domain == "asset" ? std::string("fnv-layout25-iw-assets-v2")
                                            : std::format("fnv-layout25:{}:utf8:lower:slash:mask{:016x}:v1",
                                                  domain == "bone" ? "standard-fnv1a" : "iw-fnv1a",
                                                  mask);
        for (const auto name : unique) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto hashed = domain == "bone" ? name_exchange::bone_hash(name)
                : domain == "fastfile"           ? name_exchange::fastfile_hash(name)
                                                 : name_exchange::asset_hash(name);
            if ((hashed & mask) == (key & mask)) {
                result.evidence.push_back({std::string(name),
                    names::EvidenceKind::verified_hash_match,
                    "native:25:" + std::string(domain),
                    std::format("{:016x}", key),
                    rule,
                    input_sha});
            }
        }
        result.ambiguous = result.evidence.size() > 1;
        if (result.evidence.size() == 1) {
            result.display_name = result.evidence.front().name;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25
