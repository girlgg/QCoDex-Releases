#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::names {
    using Key = std::uint64_t;
    /// @brief 业务发现的原文与命中的真实目录定位，哈希值由名称库独立复算。
    struct Candidate {
        std::string domain;
        Key key = 0;
        std::string name, asset_id, revision, type, native_key;
        bool inferred = false;
    };
    /// @brief 本批提交事实。重复提交不增加新增数，失败不报告暂存成果。
    struct Addition {
        std::uint64_t added = 0, rejected = 0, existing = 0;
        bool committed = false;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 目标键对应的一项原词库候选键及明确后缀；由提供方生成，名称仍需完整哈希核验。
     */
    struct DictionaryVariantKey {
        Key parent_key = 0;
        std::string suffix;
    };
    /** @brief 词库文件规则及可选的按目标键反查能力。 */
    struct DictionaryFile {
        std::string path, revision;
        Key (*hash_name)(std::string_view) = nullptr;
        std::string domain = "asset";
        /// @brief 可选的同域名称派生；仅处理指定后缀，回调输出须经本声明的 hash_name 复算。
        std::string variant_suffix, variant_revision;
        /// @brief 适用的精确资产类型；亦用于撤销旧版误写为文件 verified_hash 的该类派生证据。
        std::string retired_variant_type;
        void (*variant_keys)(Key, std::vector<DictionaryVariantKey> &) = nullptr;
    };
    /**
     * @brief 词库仓库与分支身份。
     */
    struct Source {
        std::string repository, branch;
        bool operator==(const Source &) const = default;
    };
    /**
     * @brief 已登记词库来源的稳定 ID 和来源身份。
     */
    struct SourceEntry {
        std::string id;
        Source source;
    };
    /**
     * @brief 可用词库来源及当前选中 ID。
     */
    struct Sources {
        std::string active;
        std::vector<SourceEntry> items;
    };
    /**
     * @brief 词库稳定来源与自身发布代次的组合身份；无关业务表写入不改变此代次。
     */
    struct Identity {
        Source source;
        std::uint64_t generation = 0;
        /// @brief 数据库来源稳定身份；与词库自身 generation 一起用于事务内核验。
        std::uint64_t source_id = 0;
        bool operator==(const Identity &) const = default;
    };
    /**
     * @brief 词库快照局部错误，不替代外部调用状态。
     */
    struct Failure {
        std::string code;
        localization::Text message;
    };
    /**
     * @brief 词库身份、就绪状态与可用错误说明。
     */
    struct SnapshotState {
        Identity identity;
        bool ready = false;
        std::optional<Failure> error;
    };
    /**
     * @brief 选定与默认名称、候选数和人工选择标记。
     */
    struct Name {
        std::string name, default_name;
        std::uint64_t candidates = 0;
        bool manual = false;
    };
    /**
     * @brief 按请求键次序对齐的可选名称结果及词库状态。
     */
    struct Snapshot : SnapshotState {
        std::vector<std::optional<Name>> names;
    };
    /**
     * @brief 词库当前修订与键、映射、冲突和人工选择计数。
     */
    struct Status {
        Identity identity;
        std::string commit, release_tag;
        std::uint64_t keys = 0, mappings = 0, conflicts = 0, manual = 0, skipped_rows = 0;
        std::vector<std::string> unconfigured_files;
    };
    /**
     * @brief 词库分页筛选条件，domain 明确限定名称域。
     */
    struct Query {
        std::string text, filter;
        std::optional<std::string> cursor;
        std::uint32_t limit = 100;
        std::string domain = "asset";
        /// @brief 可选的同域名称派生；仅处理指定后缀，回调输出须经本声明的 hash_name 复算。
        std::string variant_suffix, variant_revision;
        /// @brief 适用的精确资产类型；亦用于撤销旧版误写为文件 verified_hash 的该类派生证据。
        std::string retired_variant_type;
        void (*variant_keys)(Key, std::vector<DictionaryVariantKey> &) = nullptr;
    };
    /**
     * @brief 一个原始键及其已选择名称。
     */
    struct Row {
        Key key = 0;
        Name selected;
    };
    /**
     * @brief 绑定词库身份的一页条目和下一游标。
     */
    struct Page {
        Identity identity;
        std::vector<Row> rows;
        std::optional<std::string> next_cursor;
    };
    /**
     * @brief 词库处理的当前阶段与数量进度。
     */
    struct Progress {
        std::string stage, current;
        std::uint64_t completed = 0, total = 0;
    };
    using ProgressSink = std::function<void(const Progress &)>;
    enum class SyncMode {
        branch_csv,
        release_cdb
    };

    /// @brief 绑定一次同步的当前词库代次、目标提交及可选的 GitHub 发布附件。
    struct SyncTarget {
        Identity current;
        std::string commit, tag, digest;
        std::uint64_t asset_id = 0;
        bool operator==(const SyncTarget &) const = default;
    };

    /// @brief 暂存内容已核对，发布会删除指定数量的现有手选名称。
    struct SyncReview {
        SyncTarget target;
        std::uint64_t discarded_choices = 0;
    };

    /// @brief 交互式同步可以要求复核手选损失。批准仅对给定版本和当前词库代次有效。
    struct SyncOptions {
        SyncMode mode = SyncMode::branch_csv;
        bool review_choices = false;
        std::optional<SyncReview> approval;
    };
    /**
     * @brief 导入实际变更与持久提交状态，后续失败不抹掉 committed。
     */
    struct ImportReport {
        Status status;
        /// @brief changed_files 按物理输入的新增、移除、原始 blob 或域/规则修订变化计数。
        /// @note added_keys / added_mappings 是新集合相对旧集合的差集数量，非总数净增；skipped_rows 每次物理解析计数。
        std::uint64_t changed_files = 0, added_keys = 0, added_mappings = 0, removed_mappings = 0,
                      discarded_choices = 0;
        /// @brief 正式候选集合已变化；仅更新提交号等来源元数据时为 false。
        bool content_changed = false;
        bool committed = false;
        std::optional<SyncReview> review;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 以原始键或明确域查询名称的只读能力合同。
     */
    class IDictionary {
    public:
        virtual ~IDictionary() = default;
        /// @note 按调用方次序返回同一不可变查找快照；未取得的数据不当作缓存未命中。
        virtual bool snapshot(std::span<const Key>,
            Snapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const = 0;
        struct LookupKey {
            std::string domain;
            Key key = 0;
        };
        virtual bool lookup(std::span<const LookupKey>,
            Snapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const = 0;
    };
} // namespace qcodex::names
