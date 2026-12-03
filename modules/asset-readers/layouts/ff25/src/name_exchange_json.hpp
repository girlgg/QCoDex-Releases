#pragma once
#include <qcodex/names/exchange.hpp>
#include <qcodex/serialization/json.hpp>

template<> struct glz::meta<qcodex::names::OutcomeCounts> {
    using T = qcodex::names::OutcomeCounts;
    static constexpr auto value = glz::object("already_applied",
        &T::already_applied,
        "ambiguous",
        &T::ambiguous,
        "collision",
        &T::collision,
        "conflict",
        &T::conflict,
        "duplicate",
        &T::duplicate,
        "hash_mismatch",
        &T::hash_mismatch,
        "invalid_entry",
        &T::invalid_entry,
        "invalid_hash",
        &T::invalid_hash,
        "invalid_name",
        &T::invalid_name,
        "stale",
        &T::stale,
        "unknown_field",
        &T::unknown_field,
        "unknown_target",
        &T::unknown_target,
        "verified",
        &T::verified);
};

namespace qcodex::asset_readers::ff25::name_exchange {
    /// @brief 名称导入条目的英文诊断呈现，不改变其规范名称或结果类别。
    struct EntryRecord {
        std::string detail, hash, name, outcome;
    };
    struct ReportRecord {
        std::uint64_t accepted = 0;
        std::string domain;
        std::vector<EntryRecord> entries;
        std::string envelope_sha256, family, format_version;
        names::OutcomeCounts outcomes;
        std::uint64_t rejected = 0;
        std::string revision, rule_id;
        std::uint32_t schema_version = 1;
    };
    struct EnvelopeStatusRecord {
        std::uint64_t accepted = 0;
        std::string domain, envelope_sha256;
        std::vector<EntryRecord> failures;
        std::string family, format_version;
        names::OutcomeCounts outcomes;
        std::uint64_t rejected = 0;
    };
    struct StatusRecord {
        std::vector<EnvelopeStatusRecord> envelopes;
        std::string resource_id;
    };
    struct VerificationRecord {
        std::uint64_t checked = 0;
        names::OutcomeCounts outcomes;
        std::string resource_id;
    };
    inline EntryRecord entry_record(const names::ImportEntry &entry) {
        return {localization::render(entry.detail, "en"), entry.hash, entry.name, entry.outcome};
    }
    /// @brief 生成完整 UTF-8 报告；失败不发布部分文本，已提交的业务结果由调用方保留。
    template<class T> bool write_record(const T &record, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(record, text)) {
            failure = {"invalid_output", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text)) {
            failure = {"invalid_output", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }
    inline bool report_json(names::ResultsImportReport &report, diagnostics::Failure &failure) {
        ReportRecord record{report.accepted,
            report.domain,
            {},
            report.envelope_sha256,
            report.game,
            report.build,
            report.outcomes,
            report.rejected,
            report.revision,
            report.rule_id,
            1};
        record.entries.reserve(report.entries.size());
        for (const auto &entry : report.entries) {
            record.entries.push_back(entry_record(entry));
        }
        return write_record(record, report.json, failure);
    }
}
