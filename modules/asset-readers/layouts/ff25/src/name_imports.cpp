#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff25/names.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "name_exchange_rules.hpp"
#include "name_exchange_json.hpp"
#include "formats/ff25.hpp"
#include <qcodex/serialization/json.hpp>
#include <map>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::name_import_storage {
    /// @brief 信封字段的借用 token；按既有协议顺序验证，以保留逐字段诊断代码。
    struct Envelope {
        glz::raw_json_view schema_version, kind, family, format_version, domain, asset_type, rule_id, rule_revision,
            revision, supersedes, source_revision, entries;
        std::map<std::string, glz::raw_json_view, std::less<>> unknown;
    };
    /// @brief 单条候选的已知字段；每条错误仍作为导入结果，不提前丢弃整个信封。
    struct Entry {
        glz::raw_json_view hash, name, raw_name, status, source, asset_version;
        std::map<std::string, glz::raw_json_view, std::less<>> unknown;
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_missing_keys = false;
        }
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff25::name_import_storage::Envelope> {
    using T = qcodex::asset_readers::ff25::name_import_storage::Envelope;
    static constexpr auto value = glz::object("schema_version",
        &T::schema_version,
        "kind",
        &T::kind,
        "family",
        &T::family,
        "format_version",
        &T::format_version,
        "domain",
        &T::domain,
        "asset_type",
        &T::asset_type,
        "rule_id",
        &T::rule_id,
        "rule_revision",
        &T::rule_revision,
        "revision",
        &T::revision,
        "supersedes",
        &T::supersedes,
        "source_revision",
        &T::source_revision,
        "entries",
        &T::entries);
    static constexpr auto unknown_read = &T::unknown;
};
template<> struct glz::meta<qcodex::asset_readers::ff25::name_import_storage::Entry> {
    using T = qcodex::asset_readers::ff25::name_import_storage::Entry;
    static constexpr auto value = glz::object("hash",
        &T::hash,
        "name",
        &T::name,
        "raw_name",
        &T::raw_name,
        "status",
        &T::status,
        "source",
        &T::source,
        "asset_version",
        &T::asset_version);
    static constexpr auto unknown_read = &T::unknown;
};

namespace qcodex::asset_readers::ff25 {
    namespace {
        using Rule = name_exchange::Rule;
        struct Parsed {
            std::vector<glz::raw_json_view> entries;
            const Rule *rule = nullptr;
            std::string game, build, domain, revision;
            std::optional<std::uint64_t> rule_revision;
            std::optional<std::string> source_revision;
        };
        bool string_value(glz::raw_json_view token, std::string &output) {
            return !token.str.empty() && !glz::read<serialization::JsonReadOptions{}>(output, token.str);
        }
        bool string_field(
            glz::raw_json_view token, std::string_view name, std::string &output, diagnostics::Failure &failure) {
            if (!string_value(token, output)) {
                failure = diagnostics::Failure{"invalid_json",
                    localization::message(
                        "message.name-imports.envelope_is_missing_string_field", {std::string(name)})};
                return false;
            }
            return true;
        }
        bool integer(glz::raw_json_view token, std::uint64_t &output) {
            glz::context context;
            return serialization::read_integer(token, output, context);
        }
        bool empty_or_null(glz::raw_json_view token) {
            const auto first = token.str.find_first_not_of(" \t\r\n");
            return first == std::string_view::npos ||
                token.str.substr(first, token.str.find_last_not_of(" \t\r\n") - first + 1) == "null";
        }
        // 这里只计算容器深度；字符串和完整 JSON 语法仍由 Glaze 验证。
        bool exceeds_depth(std::string_view text) {
            bool quoted = false, escaped = false;
            std::size_t depth = 0;
            for (const auto c : text) {
                if (quoted) {
                    if (escaped) {
                        escaped = false;
                    } else if (c == '\\') {
                        escaped = true;
                    } else if (c == '"') {
                        quoted = false;
                    }
                } else if (c == '"') {
                    quoted = true;
                } else if (c == '{' || c == '[') {
                    if (++depth >= 128) {
                        return true;
                    }
                } else if ((c == '}' || c == ']') && depth) {
                    --depth;
                }
            }
            return false;
        }
        bool parse(std::string_view text, Parsed &output, diagnostics::Failure &failure) {
            if (text.starts_with("\xef\xbb\xbf")) {
                failure = diagnostics::Failure{"invalid_json",
                    localization::message("message.name-imports.invalid_envelope_json_utf_8_bom_is_not_accepted")};
                return false;
            }
            if (exceeds_depth(text)) {
                failure = diagnostics::Failure{"invalid_json",
                    localization::message("message.name-imports.json_nesting_exceeds_the_original_parser_limit")};
                return false;
            }
            name_import_storage::Envelope value;
            if (glz::read<name_import_storage::ReadOptions{}>(value, text)) {
                failure = diagnostics::Failure{"invalid_json", "Invalid JSON document"};
                return false;
            }
            std::uint64_t schema_version = 0;
            if (!integer(value.schema_version, schema_version) || schema_version != 1) {
                failure = diagnostics::Failure{"unsupported_schema_version",
                    localization::message(
                        "message.name-imports.only_schema_version_1_exchange_envelopes_are_supported")};
                return false;
            }
            std::string kind;
            if (!string_value(value.kind, kind)) {
                failure = diagnostics::Failure{
                    "invalid_json", localization::message("message.name-imports.envelope_is_missing_the_kind_field")};
                return false;
            }
            if (kind != "name_results") {
                failure = diagnostics::Failure{"unexpected_kind",
                    localization::message("message.name-imports.only_name_results_result_envelopes_are_accepted")};
                return false;
            }
            Parsed result;
            if (!string_field(value.family, "family", result.game, failure) ||
                !string_field(value.format_version, "format_version", result.build, failure)) {
                return false;
            }
            const auto identity = formats::format_descriptor().identity;
            if (result.game != identity.family_id || result.build != identity.format_version) {
                failure = diagnostics::Failure{"build_mismatch",
                    localization::message(
                        "message.name-imports.envelope_game_or_build_does_not_match_a_currently_supported_build")};
                return false;
            }
            if (!string_field(value.domain, "domain", result.domain, failure)) {
                return false;
            }
            const auto domain = name_exchange::rule_for_domain(result.domain);
            if (!domain) {
                failure = diagnostics::Failure{"unsupported_domain",
                    localization::message("message.name-imports.unsupported_name_domain", {result.domain})};
                return false;
            }
            std::string rule;
            if (!string_field(value.rule_id, "rule_id", rule, failure)) {
                return false;
            }
            result.rule = name_exchange::rule_by_id(rule);
            if (!result.rule) {
                failure = diagnostics::Failure{
                    "unknown_rule", localization::message("message.name-imports.unknown_rule_id", {rule})};
                return false;
            }
            if (result.rule->domain != domain->domain) {
                failure = diagnostics::Failure{"rule_mismatch",
                    localization::message("message.name-imports.rule_binding_domain_does_not_match_envelope_domain")};
                return false;
            }
            if (!string_field(value.revision, "revision", result.revision, failure)) {
                return false;
            }
            if (result.revision.empty()) {
                failure = diagnostics::Failure{
                    "invalid_json", localization::message("message.name-imports.revision_cannot_be_empty")};
                return false;
            }
            if (!empty_or_null(value.rule_revision)) {
                std::uint64_t revision = 0;
                if (!integer(value.rule_revision, revision) || !revision) {
                    failure = diagnostics::Failure{"invalid_json",
                        localization::message(
                            "message.name-imports.rule_revision_must_be_an_integer_greater_than_or_equal_to_1")};
                    return false;
                }
                result.rule_revision = revision;
            }
            for (const auto &[key, token] : {std::pair{"supersedes", value.supersedes},
                     std::pair{"source_revision", value.source_revision},
                     std::pair{"asset_type", value.asset_type}}) {
                std::string string;
                if (!empty_or_null(token) && !string_value(token, string)) {
                    failure = diagnostics::Failure{"invalid_json",
                        localization::message("message.name-imports.must_be_a_string_or_null", {std::string(key)})};
                    return false;
                }
            }
            std::string revision;
            if (string_value(value.source_revision, revision) && !revision.empty()) {
                result.source_revision = std::move(revision);
            }
            if (value.entries.str.empty() ||
                glz::read<serialization::JsonReadOptions{}>(result.entries, value.entries.str)) {
                failure = diagnostics::Failure{
                    "invalid_json", localization::message("message.name-imports.entries_must_be_an_array")};
                return false;
            }
            if (!value.unknown.empty()) {
                failure = diagnostics::Failure{"unknown_field",
                    localization::message(
                        "message.name-imports.unknown_top_level_field", {value.unknown.begin()->first})};
                return false;
            }
            output = std::move(result);
            return true;
        }
        struct Check {
            std::string outcome, name, canonical, key;
            localization::Text detail;
            std::uint64_t hash = 0;
        };
        Check check(glz::raw_json_view token, const Rule &rule) {
            Check value;
            const auto reject = [&](std::string outcome, localization::Text detail) {
                value.outcome = std::move(outcome);
                value.detail = std::move(detail);
                return value;
            };
            name_import_storage::Entry entry;
            if (glz::read<name_import_storage::ReadOptions{}>(entry, token.str)) {
                return reject(
                    "invalid_entry", localization::message("message.name-imports.entry_must_be_a_json_object"));
            }
            const bool has_name = string_value(entry.name, value.name);
            if (!entry.unknown.empty()) {
                return reject("unknown_field",
                    localization::message(
                        "message.name-imports.entry_contains_an_unknown_field", {entry.unknown.begin()->first}));
            }
            std::string hash_text;
            if (!string_value(entry.hash, hash_text)) {
                return reject("invalid_hash", localization::message("message.name-imports.entry_has_no_valid_hash"));
            }
            const auto hash = name_exchange::parse_hash(hash_text, rule);
            if (!hash) {
                return reject("invalid_hash",
                    localization::message("message.name-imports.entry_hash_format_or_width_does_not_match_the_rule"));
            }
            if (!has_name) {
                return reject("invalid_name", localization::message("message.name-imports.entry_has_no_valid_name"));
            }
            std::wstring wide;
            if (diagnostics::Failure decoded_failure; !io::decode_utf8(value.name, wide, decoded_failure)) {
                return reject("invalid_name", decoded_failure.message);
            }
            if (value.name.empty() || value.name.size() > 4096 || std::ranges::any_of(wide, [](wchar_t c) {
                return c < 32 || (c >= 127 && c <= 159);
            })) {
                return reject("invalid_name",
                    localization::message(
                        "message.name-imports.name_is_empty_too_long_or_contains_control_characters"));
            }
            for (const auto &[key, field] : {std::pair{"raw_name", entry.raw_name},
                     std::pair{"status", entry.status},
                     std::pair{"source", entry.source},
                     std::pair{"asset_version", entry.asset_version}}) {
                std::string string;
                if (!empty_or_null(field) && !string_value(field, string)) {
                    return reject("invalid_entry",
                        localization::message("message.name-imports.must_be_a_string_or_null", {std::string(key)}));
                }
            }
            std::string source;
            if (string_value(entry.source, source) && source.size() > 256) {
                return reject(
                    "invalid_entry", localization::message("message.name-imports.entry_source_exceeds_256_bytes"));
            }
            value.hash = *hash;
            value.canonical = name_exchange::format_hash(*hash, rule);
            value.key = std::format("{:0{}x}", *hash, rule.width);
            return value;
        }
        struct Plan {
            std::size_t index = 0;
            std::string hash, name, outcome;
            localization::Text detail;
            std::uint64_t value = 0, version = 0, ordinal = 0;
            std::string asset_id, target;
            bool conflict = false, collision = false, hash_ok = false;
            std::vector<names::ImportApplication> applications;
        };
        bool snapshot(const std::vector<Plan> &plans,
            std::span<const names::AppliedEntry> applied,
            const Parsed &parsed,
            std::string_view sha,
            bool dry,
            names::ResultsImportReport &output,
            diagnostics::Failure &failure) {
            names::ResultsImportReport report;
            report.envelope_sha256 = sha;
            report.game = parsed.game;
            report.build = parsed.build;
            report.domain = parsed.domain;
            report.rule_id = parsed.rule->id;
            report.revision = parsed.revision;
            std::map<std::size_t, std::vector<const names::AppliedEntry *>> results;
            for (const auto &result : applied) {
                results[result.entry_index].push_back(&result);
            }
            for (const auto &plan : plans) {
                std::string outcome = plan.outcome;
                localization::Text message = plan.detail;
                if (outcome.empty()) {
                    const auto found = results.find(plan.index);
                    const bool have = found != results.end() && !found->second.empty();
                    const auto failed = have ? std::ranges::find_if(found->second,
                                                   [](const auto *e) {
                        return e->error.has_value();
                    })
                                             : std::vector<const names::AppliedEntry *>::const_iterator{};
                    const bool failure = have && failed != found->second.end(),
                               already = have && std::ranges::all_of(found->second, [](const auto *e) {
                        return !e->inserted;
                    });
                    const bool ambiguous_existing = std::ranges::any_of(plan.applications, [&](const auto &app) {
                        return std::ranges::any_of(app.target.evidence, [&](const auto &e) {
                            return name_exchange::normalize(e.name, *parsed.rule) != plan.name;
                        });
                    });
                    const bool ambiguous_applied = have && std::ranges::any_of(found->second, [](const auto *e) {
                        return e->ambiguous;
                    });
                    if (failure) {
                        outcome = "stale";
                        message = qcodex::localization::message(
                            "message.name-imports.target_or_its_input_expired_during_application", {*(*failed)->error});
                    } else if (plan.conflict) {
                        outcome = "conflict";
                        message = qcodex::localization::message(
                            "message.name-imports.target_already_has_different_direct_verified_name_evidence_append_external_mapping_and_preserve");
                    } else if (already) {
                        outcome = "already_applied";
                        message = qcodex::localization::message(
                            "message.name-imports.identical_evidence_already_exists_idempotent_import");
                    } else if (plan.collision) {
                        outcome = "collision";
                        message = qcodex::localization::message(
                            "message.name-imports.the_envelope_contains_different_candidate_names_for_one_key_all_candidates_are_retained");
                    } else if (ambiguous_applied || (dry && ambiguous_existing)) {
                        outcome = "ambiguous";
                        message = qcodex::localization::message(
                            "message.name-imports.target_already_has_other_name_evidence_the_display_name_remains_ambiguous");
                    } else {
                        outcome = "verified";
                        message = dry
                            ? qcodex::localization::message(
                                  "message.name-imports.local_verification_passed_read_only_preflight_no_changes_written")
                            : qcodex::localization::message(
                                  "message.name-imports.local_verification_passed_and_was_applied");
                    }
                }
                report.outcomes.tally(outcome);
                report.entries.push_back({plan.hash, plan.name, outcome, message});
            }
            report.accepted = report.outcomes.accepted();
            report.rejected = plans.size() - report.accepted;
            if (!name_exchange::report_json(report, failure)) {
                return false;
            }
            output = std::move(report);
            return true;
        }
    } // namespace
    bool import_name_results(const source::FormatIdentity &identity,
        std::string_view text,
        bool dry_run,
        const names::ResolveNameTargets &resolve,
        const names::ApplyNameImport &apply,
        names::ResultsImportReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (identity != formats::format_descriptor().identity) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message("message.name-exports.name_exchange_does_not_support_this_build")};
            return false;
        }
        Parsed parsed_input_value;
        if (!parse(text, parsed_input_value, operation_failure)) {
            return false;
        }
        auto parsed = std::move(parsed_input_value);
        std::string sha;
        if (!crypto::sha256(std::as_bytes(std::span(text)), sha, operation_failure, cancel)) {
            return false;
        }
        std::vector<Check> checks;
        std::vector<std::string> lookup;
        std::set<std::string> unique;
        for (const auto &input : parsed.entries) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            auto value = check(input, *parsed.rule);
            if (value.outcome.empty() && unique.insert(value.key).second) {
                lookup.push_back(value.key);
            }
            checks.push_back(std::move(value));
        }
        std::map<std::string, std::vector<names::ResolvedTarget>> targets;
        std::vector<names::ResolvedTarget> resolved_targets;
        if (!resolve(parsed.domain, lookup, resolved_targets, operation_failure)) {
            return false;
        }
        for (auto &&target : resolved_targets) {
            targets[target.key].push_back(std::move(target));
        }
        std::map<std::uint64_t, std::set<std::string>> groups;
        std::vector<Plan> plans;
        for (std::size_t i = 0; i < checks.size(); ++i) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &input = checks[i];
            Plan plan;
            plan.index = i;
            plan.name = input.name;
            plan.hash = input.canonical;
            plan.outcome = input.outcome;
            plan.detail = input.detail;
            plan.value = input.hash;
            if (plan.outcome.empty()) {
                const auto found = targets.find(input.key);
                if (found == targets.end()) {
                    plan.outcome = "unknown_target";
                    plan.detail = qcodex::localization::message(
                        "message.name-imports.hash_is_not_bound_to_a_key_in_the_current_catalog_domain");
                } else {
                    const auto normalized = name_exchange::normalize(input.name, *parsed.rule);
                    const auto &matches = found->second;
                    plan.version = matches.front().version;
                    plan.ordinal = matches.front().ordinal;
                    plan.asset_id = matches.front().asset_id;
                    plan.target = "asset:" + plan.asset_id;
                    plan.conflict = std::ranges::any_of(matches, [&](const auto &target) {
                        return std::ranges::any_of(target.evidence, [&](const auto &e) {
                            return (e.kind == names::EvidenceKind::direct ||
                                       e.kind == names::EvidenceKind::verified_hash_match) &&
                                name_exchange::normalize(e.name, *parsed.rule) != normalized;
                        });
                    });
                    const bool duplicate = !groups[input.hash].insert(normalized).second;
                    if (duplicate && !plan.conflict) {
                        plan.outcome = "duplicate";
                        plan.detail = qcodex::localization::message(
                            "message.name-imports.duplicate_of_an_earlier_envelope_entry_same_key_and_normalized_name_only_the");
                    } else {
                        plan.name = normalized;
                        plan.hash_ok = (name_exchange::hash_of(input.name, *parsed.rule) & parsed.rule->compare_mask) ==
                            (input.hash & parsed.rule->compare_mask);
                        for (const auto &target : matches) {
                            names::Evidence evidence{normalized,
                                names::EvidenceKind::external_mapping,
                                "native:25:" + parsed.domain,
                                input.key,
                                std::string(parsed.rule->id),
                                target.input_sha256};
                            plan.applications.push_back({i, target, evidence});
                        }
                    }
                }
            }
            plans.push_back(std::move(plan));
        }
        std::vector<names::ImportApplication> applications;
        for (auto &plan : plans) {
            if (plan.applications.empty()) {
                continue;
            }
            plan.collision = groups[plan.value].size() > 1;
            if (!plan.conflict && !plan.collision && !plan.hash_ok) {
                plan.outcome = "hash_mismatch";
                plan.detail = qcodex::localization::message(
                    "message.name-imports.normalized_name_hash_does_not_match_the_entry_hash");
                plan.applications.clear();
                continue;
            }
            for (const auto &app : plan.applications) {
                if (app.target.input_sha256.empty()) {
                    operation_failure = diagnostics::Failure{"no_input_observation",
                        qcodex::localization::message(
                            "message.name-imports.target_input_has_no_current_body_observation_refresh_native_names_before_importing")};
                    return false;
                }
                applications.push_back(app);
            }
        }
        const names::FinalizeImport finalize = [&](std::span<const names::AppliedEntry> results,
                                                   names::ResultsImportReport &output,
                                                   diagnostics::Failure &failure) -> bool {
            return snapshot(plans, results, parsed, sha, dry_run, output, failure);
        };
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (dry_run) {
            names::ResultsImportReport commit;
            if (!finalize({}, commit, operation_failure)) {
                return false;
            }
            operation_output = std::move(std::move(commit));
            return true;
        }
        return apply(applications, finalize, operation_output, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25
