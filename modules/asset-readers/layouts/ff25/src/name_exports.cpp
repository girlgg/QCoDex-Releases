#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff25/names.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "formats/ff25.hpp"
#include "name_exchange_rules.hpp"
#include <qcodex/serialization/json.hpp>
#include <charconv>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25 {
    /// @brief 目标集合修订的规范字段顺序；不包含显示信封中的 revision。
    struct CanonicalTargetSet {
        std::optional<std::string> asset_type;
        std::string domain;
        std::span<const names::TargetEntry> entries;
        std::string family, format_version;
        std::string kind = "target_set";
        std::string rule_id;
        std::uint32_t schema_version = 1;
    };
    /// @brief 面向外部名称工具的目标信封，沿用既有字段顺序和末尾换行。
    struct TargetSetEnvelope {
        std::uint32_t schema_version = 1;
        std::string kind = "target_set";
        std::string family, format_version, domain;
        std::optional<std::string> asset_type;
        std::string rule_id, revision;
        std::span<const names::TargetEntry> entries;
    };
    struct TargetSetWriteOptions : serialization::JsonWriteOptions {
        constexpr TargetSetWriteOptions() {
            skip_null_members = true;
        }
    };
    bool export_name_targets(const source::FormatIdentity &identity,
        const names::TargetExportRequest &request,
        const std::function<bool(names::TargetSelection &, diagnostics::Failure &)> &select,
        names::TargetExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (identity != formats::format_descriptor().identity) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message("message.name-exports.name_exchange_does_not_support_this_build")};
            return false;
        }
        if (request.query.size() > 4096) {
            operation_failure = diagnostics::Failure{
                "invalid_arguments", qcodex::localization::message("message.name-exports.query_text_too_long")};
            return false;
        }
        const auto selected = name_exchange::rule_for_domain(request.domain);
        if (!selected) {
            operation_failure = diagnostics::Failure{"unsupported_domain",
                qcodex::localization::message(
                    "message.name-exports.supported_name_domains_are_asset_fastfile_bone_and_asset_type")};
            return false;
        }
        const std::string rule(selected->id);
        const auto width = selected->width;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        names::TargetSelection selection;
        if (!select(selection, operation_failure)) {
            return false;
        }
        struct Group {
            std::uint64_t count = 0;
            std::set<std::string> types;
        };
        std::map<std::string, Group> groups;
        for (const auto &row : selection.rows) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint64_t key = 0;
            const auto parsed = std::from_chars(row.key.data(), row.key.data() + row.key.size(), key, 16);
            if (row.key.empty() || parsed.ec != std::errc{} || parsed.ptr != row.key.data() + row.key.size()) {
                operation_failure = diagnostics::Failure{"invalid_catalog",
                    qcodex::localization::message("message.name-exports.catalog_logical_key_is_not_valid_hexadecimal")};
                return false;
            }
            auto &group = groups[std::format("0x{:0{}x}", key, width)];
            ++group.count;
            group.types.insert(row.type_name);
        }
        names::TargetExport result;
        result.unresolved_total = groups.size();
        std::vector<names::TargetEntry> entries;
        std::set<std::string> types;
        for (const auto &[hash, group] : groups) {
            if (request.limit && entries.size() >= *request.limit) {
                break;
            }
            entries.push_back({hash, group.count});
            if (group.types.size() == 1) {
                types.insert(*group.types.begin());
            }
        }
        auto type = request.asset_type;
        if (!type && types.size() == 1) {
            type = *types.begin();
        }
        const CanonicalTargetSet canonical{
            type, request.domain, entries, identity.family_id, identity.format_version, "target_set", rule, 1};
        std::string bytes;
        if (const auto error = glz::write<TargetSetWriteOptions{}>(canonical, bytes)) {
            operation_failure = diagnostics::Failure{"invalid_output", glz::format_error(error, bytes)};
            return false;
        }
        if (const auto error = glz::validate_json(bytes)) {
            operation_failure = diagnostics::Failure{"invalid_output", glz::format_error(error, bytes)};
            return false;
        }
        std::string read_1;
        if (!crypto::sha256(std::as_bytes(std::span(bytes)), read_1, operation_failure, cancel)) {
            return false;
        }
        result.revision = std::move(read_1);
        const TargetSetEnvelope envelope{1,
            "target_set",
            identity.family_id,
            identity.format_version,
            request.domain,
            type,
            rule,
            result.revision,
            entries};
        if (const auto error = glz::write<TargetSetWriteOptions{}>(envelope, result.json)) {
            operation_failure = diagnostics::Failure{"invalid_output", glz::format_error(error, result.json)};
            return false;
        }
        result.json += '\n';
        std::string read_2;
        if (!crypto::sha256(std::as_bytes(std::span(result.json)), read_2, operation_failure, cancel)) {
            return false;
        }
        result.envelope_sha256 = std::move(read_2);
        result.exported = entries.size();
        result.by_domain[request.domain] = result.exported;
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25
