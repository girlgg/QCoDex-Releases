#include <qcodex/asset_readers/ff25/names.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "name_exchange_rules.hpp"
#include "formats/ff25.hpp"
#include "name_exchange_json.hpp"
#include <map>

namespace qcodex::asset_readers::ff25 {
    bool supports_name_exchange(const source::FormatIdentity &identity) {
        return identity == formats::format_descriptor().identity;
    }
    namespace {
        bool valid(const names::AppliedImportRecord &entry) {
            const auto *rule = name_exchange::rule_for_domain(entry.domain);
            if (!supports_name_exchange(entry.identity) || !entry.current || !rule || entry.input_sha256.empty()) {
                return false;
            }
            const auto key = name_exchange::parse_hash(entry.key, *rule);
            return key &&
                (name_exchange::hash_of(entry.name, *rule) & rule->compare_mask) == (*key & rule->compare_mask);
        }
    } // namespace
    bool verify_name_imports(const names::AppliedImportView &view,
        names::VerifyImports &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        names::OutcomeCounts counts;
        for (const auto &entry : view.entries) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            counts.tally(valid(entry) ? "verified" : "stale");
        }
        names::VerifyImports result;
        if (!name_exchange::write_record(
                name_exchange::VerificationRecord{view.entries.size(), counts, view.catalog_id},
                result.json,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    names::ImportStatus read_name_import_status(const names::AppliedImportView &view) {
        names::ImportStatus result;
        result.catalog_id = view.catalog_id;
        std::map<std::string, names::ImportEnvelopeStatus> groups;
        for (const auto &entry : view.entries) {
            auto &group = groups[entry.import_key];
            group.envelope_sha256 = entry.import_key;
            group.game = entry.identity.family_id;
            group.build = entry.identity.format_version;
            group.domain = entry.domain;
            if (valid(entry)) {
                ++group.accepted;
                group.outcomes.tally("verified");
            } else {
                ++group.rejected;
                group.outcomes.tally("stale");
                if (group.failures.size() < 100) {
                    group.failures.push_back({entry.key,
                        entry.name,
                        "stale",
                        "The current source or provider hash no longer verifies this name"});
                }
            }
        }
        for (auto &[key, group] : groups) {
            result.envelopes.push_back(std::move(group));
        }
        return result;
    }
    bool name_import_status(const names::ImportStatus &status, std::string &output, diagnostics::Failure &failure) {
        name_exchange::StatusRecord record{{}, status.catalog_id};
        for (const auto &group : status.envelopes) {
            name_exchange::EnvelopeStatusRecord envelope{group.accepted,
                group.domain,
                group.envelope_sha256,
                {},
                group.game,
                group.build,
                group.outcomes,
                group.rejected};
            for (const auto &entry : group.failures) {
                envelope.failures.push_back(name_exchange::entry_record(entry));
            }
            record.envelopes.push_back(std::move(envelope));
        }
        return name_exchange::write_record(record, output, failure);
    }
} // namespace qcodex::asset_readers::ff25
