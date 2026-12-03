#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/source/context.hpp>
#include <optional>
#include <qcodex/diagnostics/failure.hpp>
#include <map>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <string>
#include <qcodex/names/evidence.hpp>
#include <functional>
#include <span>
#include <stop_token>

namespace qcodex::names {
    /**
     * @brief 待解名称导出范围、域及可选数量限制。
     */
    struct TargetExportRequest {
        std::string domain = "asset", query;
        std::optional<std::string> asset_type;
        std::optional<std::uint64_t> limit;
    };
    /**
     * @brief 一个待解原始键与其资产位置。
     */
    struct TargetRow {
        std::string key, asset_id, type_name;
    };
    /**
     * @brief 实际待解目标集合及未解析总数。
     */
    struct TargetSelection {
        std::vector<TargetRow> rows;
        std::uint64_t unresolved_total = 0;
    };
    /**
     * @brief 一个目标哈希及其出现次数。
     */
    struct TargetEntry {
        std::string hash;
        std::uint64_t occurrences = 0;
    };
    /**
     * @brief 生成的目标信封、修订与实际导出计数。
     */
    struct TargetExport {
        std::string json, envelope_sha256, revision;
        std::uint64_t unresolved_total = 0, exported = 0;
        std::map<std::string, std::uint64_t> by_domain;
    };
    /**
     * @brief 已绑定来源修订和原生位置的名称导入目标。
     */
    struct ResolvedTarget {
        std::string domain, key, asset_id, source_id, source_revision, input_sha256, fallback;
        std::uint64_t version = 0, ordinal = 0;
        std::optional<std::string> object_key;
        std::vector<Evidence> evidence;
    };
    /**
     * @brief 导入条目序号、核验目标与准备应用的证据。
     */
    struct ImportApplication {
        std::size_t entry_index = 0;
        ResolvedTarget target;
        Evidence evidence;
    };
    /**
     * @brief 一项名称证据是否插入、是否歧义及错误说明。
     */
    struct AppliedEntry {
        std::size_t entry_index = 0;
        bool inserted = false, ambiguous = false;
        std::optional<std::string> error;
    };
    /**
     * @brief 按真实核验结果分类的名称导入计数。
     */
    struct OutcomeCounts {
        std::uint64_t verified = 0, ambiguous = 0, conflict = 0, collision = 0, duplicate = 0, stale = 0,
                      already_applied = 0, unknown_target = 0, hash_mismatch = 0, invalid_entry = 0, invalid_hash = 0,
                      invalid_name = 0, unknown_field = 0;
        void tally(std::string_view value) {
            if (value == "verified") {
                ++verified;
            } else if (value == "ambiguous") {
                ++ambiguous;
            } else if (value == "conflict") {
                ++conflict;
            } else if (value == "collision") {
                ++collision;
            } else if (value == "duplicate") {
                ++duplicate;
            } else if (value == "stale") {
                ++stale;
            } else if (value == "already_applied") {
                ++already_applied;
            } else if (value == "unknown_target") {
                ++unknown_target;
            } else if (value == "hash_mismatch") {
                ++hash_mismatch;
            } else if (value == "invalid_hash") {
                ++invalid_hash;
            } else if (value == "invalid_name") {
                ++invalid_name;
            } else if (value == "unknown_field") {
                ++unknown_field;
            } else {
                ++invalid_entry;
            }
        }
        std::uint64_t accepted() const {
            return verified + ambiguous + conflict + collision + already_applied;
        }
    };
    /**
     * @brief 导入的原始 hash/name 及核验结果和细节。
     */
    struct ImportEntry {
        std::string hash, name, outcome;
        localization::Text detail;
    };
    /**
     * @brief 名称结果信封的核验与应用报告。
     */
    struct ResultsImportReport {
        std::string envelope_sha256, game, build, domain, rule_id, revision, json;
        std::uint64_t accepted = 0, rejected = 0;
        OutcomeCounts outcomes;
        std::vector<ImportEntry> entries;
    };
    using FinalizeImport =
        std::function<bool(std::span<const AppliedEntry>, ResultsImportReport &, diagnostics::Failure &)>;
    using ResolveNameTargets = std::function<bool(
        std::string_view, std::span<const std::string>, std::vector<ResolvedTarget> &, diagnostics::Failure &)>;
    using ApplyNameImport = std::function<bool(
        std::span<const ImportApplication>, const FinalizeImport &, ResultsImportReport &, diagnostics::Failure &)>;
    /**
     * @brief 某信封已接受 / 拒绝计数和失败条目。
     */
    struct ImportEnvelopeStatus {
        std::string envelope_sha256, game, build, domain;
        std::uint64_t accepted = 0, rejected = 0;
        OutcomeCounts outcomes;
        std::vector<ImportEntry> failures;
    };
    /**
     * @brief 某目录的全部名称信封状态。
     */
    struct ImportStatus {
        std::string catalog_id;
        std::vector<ImportEnvelopeStatus> envelopes;
    };
    using ImportStatusReader = std::function<bool(
        const source::SourceContext &, std::stop_token, std::optional<ImportStatus> &, diagnostics::Failure &)>;
    /**
     * @brief 已应用证据与来源身份，current 表示与当前输入对应。
     */
    struct AppliedImportRecord {
        std::string import_key, asset_id, domain, key, name, input_sha256;
        source::FormatIdentity identity;
        bool current = true;
    };
    /**
     * @brief 目录已应用的名称证据记录集合。
     */
    struct AppliedImportView {
        std::string catalog_id;
        std::vector<AppliedImportRecord> entries;
    };
    /**
     * @brief 名称导入复核的序列化报告。
     */
    struct VerifyImports {
        std::string json;
    };
    /**
     * @brief 实际清除的信封、证据和条目数量。
     */
    struct ClearImports {
        std::string catalog_id;
        std::uint64_t envelopes = 0, evidence_removed = 0, entries_removed = 0;
    };
    /**
     * @brief 发布信封的完整来源 / 规则修订与页面链核验计数。
     */
    struct PublicationEnvelope {
        std::string envelope, envelope_sha256, target_set_id, revision, source_revision;
        std::uint64_t rule_revision = 0, entry_count = 0, pages_verified = 0, target_hashes = 0, adopted_hashes = 0;
    };
    using ReadPublicationObject =
        std::function<bool(std::string_view, std::vector<std::byte> &, diagnostics::Failure &)>;
} // namespace qcodex::names
