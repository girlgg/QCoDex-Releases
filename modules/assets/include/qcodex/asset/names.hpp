#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/source_ref.hpp>
#include <qcodex/names/dictionary.hpp>
#include <qcodex/names/evidence.hpp>
#include <stdexcept>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::asset {
    /** @brief 组装与地图的唯一名称目标，完成数包括已复用和已判定失败的目标。 */
    struct DisplayNameCounts {
        std::uint64_t assembly = 0, assembly_total = 0, maps = 0, map_total = 0;
    };
    /**
     * @brief 规范化的名称域、原始键、位宽及词库可求解性。
     */
    struct NormalizedNameKey {
        std::string domain, key;
        std::uint16_t bit_width = 0;
        bool solvable = false;
        /// @note 可求解性和规范化规则由所属提供方提供。
        std::optional<names::Key> dictionary_key;
    };
    using NameKind = names::EvidenceKind;
    using NameEvidence = names::Evidence;
    inline std::string_view name_kind(NameKind value) {
        return names::evidence_kind(value);
    }
    /**
     * @brief 绑定原始 ordinal/type/native_key 的文件内名称证据。
     */
    struct OccurrenceName {
        std::uint64_t ordinal = 0;
        std::string type_id, native_key;
        NameEvidence evidence;
    };
    /**
     * @brief 名称索引目标的来源、对象、摘要与原生槽范围。
     */
    struct FileNameTarget {
        SourceRef source;
        std::optional<SourceObject> object;
        std::string input_sha256;
        std::uint64_t ordinal_base = 0, declared_slots = 0;
        std::vector<std::string> type_ids;
        bool operator==(const FileNameTarget &) const = default;
    };
    /**
     * @brief 某来源或来源对象的名称索引失败。
     */
    struct NameIndexFailure {
        std::string source_id;
        std::optional<std::string> object_key;
        std::string code;
        localization::Text message;
    };
    /**
     * @brief 已完成、已命名与失败计数及具体失败列表。
     */
    struct NameIndexStatus {
        std::uint64_t completed = 0, named = 0, failed = 0;
        std::vector<NameIndexFailure> failures;
    };
    /**
     * @brief 名称索引实际成果与取消 / checkpoint 结果；*_ms 为毫秒。
     */
    struct NameIndexReport : NameIndexStatus {
        std::optional<diagnostics::Failure> failure;
        std::uint64_t processed = 0, reused = 0, total = 0, changed = 0;
        bool cancelled = false, checkpoint_complete = false;
        /// @brief 名称任务实际墙钟；目录流水线聚合多个子批次时为子任务累计墙钟，可与目录重叠。
        double total_ms = 0;
        double targets_ms = 0, observe_ms = 0, read_ms = 0, publish_ms = 0, validate_ms = 0, evidence_ms = 0,
               resolve_ms = 0, verify_ms = 0, commit_ms = 0, checkpoint_ms = 0;
        double queue_wait_ms = 0, writer_wait_ms = 0;
        double transport_work_ms = 0, input_hash_work_ms = 0, patch_work_ms = 0, directory_work_ms = 0;
        std::uint64_t commits = 0, checkpoints = 0;
    };
}
