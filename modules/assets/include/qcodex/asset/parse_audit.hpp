#pragma once
#include <qcodex/asset/diagnostic.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset {
    /**
     * @brief 原生解析检查范围、资产上限与仅结构策略。
     */
    struct ParseAuditOptions {
        bool structure_only = false;
        std::optional<std::uint64_t> asset_limit;
        std::vector<std::string> types;
    };
    /**
     * @brief 逐条目的结构覆盖、读取字节和已核验值，不替未知语义作保证。
     * @note 状态只描述具名 checker 的实际范围，不代表 shader 转换或渲染成功。
     */
    struct ParseAuditRecord {
        std::uint64_t ordinal = 0, native_key = 0;
        std::string type_id, status = "uninspected", checker;
        bool structure_verified = false;
        std::uint64_t header_bytes = 0;
        std::map<std::string, std::uint64_t> values;
        std::vector<DataDiagnostic> diagnostics;
    };
    /**
     * @brief 整体原生遍历与消费覆盖，保留未解析绑定和状态缺口。
     */
    struct ParseAuditData {
        std::uint64_t declared = 0, walked = 0, consumed_bytes = 0, unresolved_bindings = 0;
        bool structure_complete = false, state_gap = false;
        std::vector<ParseAuditRecord> records;
    };
}
