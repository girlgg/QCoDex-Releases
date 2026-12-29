#pragma once
#include "storage.hpp"
#include <unordered_set>

namespace qcodex::database::storage {
    /// @brief 只读事务固定的哈希索引。手选、派生及冲突键由同事务的候选投影裁决。
    class NameIndex {
    public:
        /// @brief 只读段拥有映射，所有借用的名称视图随段释放失效。
        struct Segment;
        bool open(Connection &, std::string_view, diagnostics::Failure &);
        /// @brief 空视图表示无匹配，nullopt 表示转交候选投影。视图只在本索引寿命内有效。
        std::optional<std::string_view> unique(names::Key) const;

        /// @brief 按哈希归并只读段，最多读取一页加一条，供调用方判断续页。
        bool browse(Connection &,
            std::string_view,
            const names::Query &,
            std::uint64_t,
            std::vector<names::Row> &,
            diagnostics::Failure &) const;

    private:
        bool fallback = false;

        std::vector<std::shared_ptr<const Segment>> parts;
        std::unordered_set<names::Key> exceptions;
    };
    /// @brief 注册只读映射段游标，SQL 仅持有清单和行定位信息。
    bool register_name_segments(Connection &, diagnostics::Failure &);
    /// @brief 在写事务内将旧表移交给二进制段，提交前逐条核对。
    bool publish_name_views(Connection &, diagnostics::Failure &);
    /// @brief 核验清单文件及长度。仅在写事务内允许 cleanup 清理遗留段或从旧表重新发布。
    bool inspect_name_segments(Connection &, bool cleanup, bool &current, diagnostics::Failure &, std::stop_token);
    /// @brief 初次迁移旧库，后续打开只核对段清单。
    bool prepare_name_index(
        Connection &, std::span<const names::DictionaryFile>, diagnostics::Failure &, std::stop_token);
    /// @brief 流式发布排序段，清单随外层事务提交。
    bool append_name_index(Connection &, bool full, diagnostics::Failure &, std::stop_token);
    bool update_name_totals(Connection &, diagnostics::Failure &);
}