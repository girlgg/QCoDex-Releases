#include "catalog_state.hpp"
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/error.hpp>
#include <array>
#include <glaze/csv.hpp>
#include <format>

namespace qcodex::catalog {
    bool Service::verify_name_target(const source::SourceContext &context,
        const asset::AssetRef &ref,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        return verify_indexed_source(context, ref, failure, stop);
    }
    bool Service::name_targets(const source::SourceContext &context,
        const names::TargetExportRequest &request,
        names::TargetSelection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::ReadSession view;
        if (!read_session(context, view, operation_failure, stop)) {
            return false;
        }
        catalog::CatalogQuery query;
        query.limit = 1000;
        query.text = request.query;
        if (request.asset_type) {
            query.type_ids.push_back(*request.asset_type);
        }
        names::TargetSelection result;
        do {
            catalog::CatalogPage page;
            if (!view.query(page, operation_failure, query)) {
                return false;
            }
            for (const auto &entry : page.entries) {
                if (!entry.normalized_name_key || entry.normalized_name_key->domain != request.domain ||
                    !entry.normalized_name_key->solvable || (!entry.name_ambiguous && !entry.name_evidence.empty())) {
                    continue;
                }
                asset::SourceCandidate observed_input_value;
                if (!source_service.observe(
                        context, entry.ref.source_path, observed_input_value, operation_failure, stop)) {
                    return false;
                }
                auto observed = std::move(observed_input_value);
                if (entry.ref.source_observation && entry.ref.source_observation != observed.observation_key) {
                    operation_failure =
                        diagnostics::Failure{"source_changed", "Name source changed; refresh the catalog"};
                    return false;
                }
                ++result.unresolved_total;
                if (!request.limit || result.rows.size() < *request.limit) {
                    result.rows.push_back({entry.normalized_name_key->key, entry.ref.asset_id, entry.type_name});
                }
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        operation_output = std::move(result);
        return true;
    }
    bool Service::export_missing_names(const source::SourceContext &context,
        const std::filesystem::path &output,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::ReadSession view;
        if (!read_session(context, view, operation_failure, stop)) {
            return false;
        }
        catalog::CatalogQuery query;
        query.limit = 1000;
        struct Group {
            std::uint64_t count = 0;
            std::string raw, path;
            source::FormatIdentity identity;
        };
        std::map<std::pair<std::string, names::Key>, Group> groups;
        do {
            catalog::CatalogPage page;
            if (!view.query(page, operation_failure, query)) {
                return false;
            }
            for (const auto &entry : page.entries) {
                if (!entry.normalized_name_key || !entry.normalized_name_key->dictionary_key ||
                    (!entry.name_ambiguous && !entry.name_evidence.empty()) ||
                    (entry.shared_name && !entry.shared_name->name.empty())) {
                    continue;
                }
                asset::SourceCandidate observed_input_value;
                if (!source_service.observe(
                        context, entry.ref.source_path, observed_input_value, operation_failure, stop)) {
                    return false;
                }
                auto observed = std::move(observed_input_value);
                if (entry.ref.source_observation && entry.ref.source_observation != observed.observation_key) {
                    operation_failure =
                        diagnostics::Failure{"source_changed", "Name source changed; refresh the catalog"};
                    return false;
                }
                auto &group = groups[{entry.ref.type_id, *entry.normalized_name_key->dictionary_key}];
                ++group.count;
                if (group.path.empty()) {
                    group.raw = entry.ref.native_key.value_or("");
                    std::string path;
                    if (!io::encode_path(entry.ref.source_path, path, operation_failure)) {
                        return false;
                    }
                    group.path = std::move(path);
                    group.identity = entry.ref.identity;
                }
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::absolute(output, error).parent_path(), error);
        if (error) {
            operation_failure = diagnostics::Failure{"output_failed", io::error_message(error)};
            return false;
        }
        if (!io::publish_new_atomically(
                output, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
            std::string buffer = "game,build,type,hash63,raw_hash,occurrence_count,source_sample\r\n";
            for (const auto &[key, group] : groups) {
                const std::array fields = {group.identity.family_id,
                    group.identity.format_version,
                    key.first,
                    std::format("{:016x}", key.second),
                    group.raw,
                    std::to_string(group.count),
                    group.path};
                std::string encoded;
                if (const auto error = glz::write<glz::opts_csv{.use_headers = false}>(std::array{fields}, encoded)) {
                    stream_failure = {"name_export_failed", glz::format_error(error, encoded)};
                    return false;
                }
                // Glaze 写 LF 记录终止符；对外缺失名称 CSV 继续使用 CRLF。
                if (!encoded.empty() && encoded.back() == '\n') {
                    encoded.pop_back();
                }
                buffer += encoded;
                buffer += "\r\n";
                if (buffer.size() > 65536) {
                    if (!write(std::as_bytes(std::span(buffer)), stream_failure)) {
                        return false;
                    }
                    buffer.clear();
                }
            }
            if (!buffer.empty()) {
                if (!write(std::as_bytes(std::span(buffer)), stream_failure)) {
                    return false;
                }
            }
            return true;
        }, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(groups.size());
        return true;
    }
} // namespace qcodex::catalog
