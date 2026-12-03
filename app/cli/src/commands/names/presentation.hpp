#pragma once
#include <qcodex/cli/commands.hpp>
#include "output.hpp"
#include <format>
namespace qcodex::cli {
    /// @brief 名称域及原始规范化键，与显示名称分别保存。
    struct NormalizedNamePresentation {
        std::string domain, key;
        std::uint16_t bit_width = 0;
        bool solvable = false;
        std::optional<std::string> dictionary_key;
    };
    struct SharedNamePresentation {
        std::string name, default_name;
        std::uint64_t candidates = 0;
        bool manual = false;
    };
    struct NameEvidencePresentation {
        std::string name;
        std::string_view kind;
        std::string domain, logical_key, rule, input_sha256;
    };
    struct NameTextPresentation {
        std::string text, key, source, input_sha256;
        std::uint64_t ordinal = 0;
    };
    /// @brief 双语显示值及各自的来源与失败，不替换原生键。
    struct DisplayNamesPresentation {
        std::string internal_name;
        std::optional<NameTextPresentation> chinese, english;
        std::optional<DiagnosticPresentation> chinese_error, english_error;
        std::vector<NameTextPresentation> unbound;
    };
    inline std::optional<NormalizedNamePresentation> normalized_name_record(
        const std::optional<asset::NormalizedNameKey> &value) {
        if (!value) {
            return {};
        }
        NormalizedNamePresentation result{value->domain, value->key, value->bit_width, value->solvable, {}};
        if (value->dictionary_key) {
            result.dictionary_key = std::format("{:016x}", *value->dictionary_key);
        }
        return result;
    }
    inline SharedNamePresentation shared_name_record(const names::Name &value) {
        return {localization::render(value.name, "en"), value.default_name, value.candidates, value.manual};
    }
    inline std::optional<SharedNamePresentation> shared_name_record(const std::optional<names::Name> &value) {
        return value ? std::optional{shared_name_record(*value)} : std::nullopt;
    }
    inline NameEvidencePresentation name_evidence_record(const names::Evidence &value) {
        return {value.name,
            names::evidence_kind(value.kind),
            value.domain,
            value.logical_key,
            value.rule,
            value.input_sha256};
    }
    inline bool display_names_record(
        const asset::DisplayNames &value, DisplayNamesPresentation &output, diagnostics::Failure &failure) {
        const auto text = [&](const std::optional<asset::DisplayNameText> &item,
                              std::optional<NameTextPresentation> &result) -> bool {
            if (!item) {
                result.reset();
                return true;
            }
            NameTextPresentation record{item->text, item->key, {}, item->input_sha256, item->ordinal};
            if (!io::encode_path(item->source, record.source, failure)) {
                return false;
            }
            result = std::move(record);
            return true;
        };
        DisplayNamesPresentation result;
        result.internal_name = value.internal_name;
        if (!text(value.chinese, result.chinese) || !text(value.english, result.english)) {
            return false;
        }
        for (const auto &item : value.unbound) {
            std::optional<NameTextPresentation> record;
            if (!text(item, record)) {
                return false;
            }
            result.unbound.push_back(std::move(*record));
        }
        if (value.chinese_error) {
            result.chinese_error = diagnostic_record(*value.chinese_error);
        }
        if (value.english_error) {
            result.english_error = diagnostic_record(*value.english_error);
        }
        output = std::move(result);
        return true;
    }
    struct NameIndexFailurePresentation {
        std::string error_code, message;
        std::optional<std::string> object_key;
        std::string source_id;
    };
    struct NameStatusPresentation {
        std::uint64_t completed = 0, failed = 0;
        std::vector<NameIndexFailurePresentation> failures;
        std::uint64_t named = 0;
    };
    struct NameIndexTiming {
        double checkpoint = 0;
        double commit = 0;
        double directory_work = 0;
        double evidence = 0;
        double input_hash_work = 0;
        double observe_work = 0;
        double patch_work = 0;
        double publish = 0;
        double queue_wait_work = 0;
        double read_work = 0;
        double resolve = 0;
        double targets = 0;
        double transport_work = 0;
        double validate = 0;
        double verify = 0;
        double writer_wait = 0;
    };
    /// @brief 名称索引结果的完整呈现，目录刷新直接嵌入该结构，不经 JSON 文本中转。
    struct NameIndexPresentation {
        std::uint64_t changed = 0;
        bool checkpoint_complete = false;
        std::uint64_t checkpoints = 0, commits = 0;
        NameStatusPresentation index;
        std::uint64_t processed = 0, reused = 0;
        std::string schema = "qcodex.name-index/1", status;
        NameIndexTiming timing_ms;
        std::uint64_t total = 0;
        double total_ms = 0;
    };
    struct NameStatusReport {
        NameStatusPresentation index;
        std::string schema = "qcodex.name-index-status/1", status = "ok";
    };
    inline NameStatusPresentation name_status_record(const asset::NameIndexStatus &value) {
        NameStatusPresentation record{value.completed, value.failed, {}, value.named};
        for (const auto &failure : value.failures) {
            record.failures.push_back(
                {failure.code, localization::render(failure.message, "en"), failure.object_key, failure.source_id});
        }
        return record;
    }
    inline NameIndexPresentation name_index_record(const asset::NameIndexReport &value) {
        NameIndexPresentation record;
        record.changed = value.changed;
        record.checkpoint_complete = value.checkpoint_complete;
        record.checkpoints = value.checkpoints;
        record.commits = value.commits;
        record.processed = value.processed;
        record.reused = value.reused;
        record.total = value.total;
        record.total_ms = value.total_ms;
        record.index = name_status_record(value);
        record.status = value.cancelled ? "cancelled" : value.failed ? "partial" : "ok";
        record.timing_ms.checkpoint = value.checkpoint_ms;
        record.timing_ms.commit = value.commit_ms;
        record.timing_ms.directory_work = value.directory_work_ms;
        record.timing_ms.evidence = value.evidence_ms;
        record.timing_ms.input_hash_work = value.input_hash_work_ms;
        record.timing_ms.observe_work = value.observe_ms;
        record.timing_ms.patch_work = value.patch_work_ms;
        record.timing_ms.publish = value.publish_ms;
        record.timing_ms.queue_wait_work = value.queue_wait_ms;
        record.timing_ms.read_work = value.read_ms;
        record.timing_ms.resolve = value.resolve_ms;
        record.timing_ms.targets = value.targets_ms;
        record.timing_ms.transport_work = value.transport_work_ms;
        record.timing_ms.validate = value.validate_ms;
        record.timing_ms.verify = value.verify_ms;
        record.timing_ms.writer_wait = value.writer_wait_ms;
        return record;
    }
} // namespace qcodex::cli
