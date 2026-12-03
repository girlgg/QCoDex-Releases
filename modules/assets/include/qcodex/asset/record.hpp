#pragma once
#include <qcodex/asset/diagnostic.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset {
    /**
     * @brief 原始记录字段的字节偏移、宽度及已知角色 / 值。
     */
    struct RecordField {
        std::uint32_t offset = 0, width = 0;
        std::string role, value;
    };
    /**
     * @brief 原始指针槽位置及提供方确认的目标类型和引用种类。
     */
    struct RecordDependency {
        std::uint32_t slot_offset = 0;
        std::string target_type, reference, edge_kind;
    };
    /**
     * @brief 有界原始记录字节、已知字段和依赖，不把检查视图当作宿主结构地址。
     * @note 仅检查 materialized 记录的有界字节，不代表完整原生资产。
     */
    struct RecordData {
        std::string logical_key, type_name;
        std::optional<std::uint32_t> pool_enum, record_size;
        std::optional<std::string> domain, native_key;
        std::vector<std::uint8_t> bytes;
        std::vector<RecordField> fields;
        std::vector<RecordDependency> dependencies;
        std::vector<DataDiagnostic> diagnostics;
        bool truncated = false, native_rejected = false;
    };
}
