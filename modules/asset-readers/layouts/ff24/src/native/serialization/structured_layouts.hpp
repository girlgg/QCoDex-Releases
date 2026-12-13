#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    struct ScriptLayouts;

    /// @brief 有序 FF24 子体的原生读取方式。
    enum class StructuredAction : std::uint8_t {
        asset,
        cstring,
        script_string,
        array,
        inline_array,
        indexed_array,
        linked_records,
        embedded,
        payload,
        selected_payload,
        data_reference,
        streamed_payload,
        variant,
        notifications,
        script_object
    };

    struct StructuredRecord;

    /// @brief 原生引用槽，数组在当前逻辑流内按声明方式解析计数、对齐和元素。
    struct StructuredField {
        struct PayloadBranch {
            const StructuredRecord *element = nullptr;
            std::size_t alignment = 1;
            bool presence = false;
        };

        /// @brief 计数公式引用当前记录或直接父记录中的标量。
        struct CountTerm {
            std::size_t offset = 0, width = 0;
            std::size_t ancestors = 0;
            std::optional<std::uint64_t> literal;
            /// @brief 二元计数先读取左操作数，再读取右操作数。
            std::optional<std::size_t> left_operand;
            bool difference = false;
        };

        /// @brief 计数来自本记录中先前绑定的固定数组行。成员坐标在装入布局时核验。
        struct BoundCount {
            std::string array_name, field_name;
            std::size_t row = 0, slot = 0, offset = 0, width = 0;
        };

        /// @brief 消费子体之前检查的本记录字段与允许值。
        struct Condition {
            std::size_t offset, width;
            std::uint64_t mask;
            std::vector<std::uint64_t> values;
            bool exclude = false;
        };

        StructuredAction action = StructuredAction::asset;
        std::string name;
        std::size_t offset = 0;
        std::uint32_t kind = 0;
        std::size_t count_offset = 0, count_width = 0, stride = 0, alignment = 1;
        std::size_t flags_offset = 0;
        std::uint32_t inline_mask = 0, payload_mask = 0;
        std::size_t inline_alignment = 1, inline_stream = 0;
        std::optional<std::size_t> fixed_count;
        /// @brief 单个载荷的逻辑流。退出该子体后恢复父记录所在流。
        std::optional<std::size_t> stream;
        std::optional<Condition> when;
        bool presence = false, signed_count = false;
        bool eager_count = false, read_empty_slot = false, recursive = false;
        std::vector<std::size_t> count_factors;
        std::uint32_t extra_count = 0;
        std::optional<std::size_t> count_if_nonzero;
        std::optional<std::size_t> count_unless_equal;
        std::optional<std::size_t> count_add;
        std::vector<CountTerm> count_terms;
        std::optional<BoundCount> bound_count;
        std::uint64_t count_mask = UINT64_MAX, count_divisor = 1, count_bias = 0, count_post_bias = 0;
        bool count_bias_if_nonzero = false;
        std::uint64_t count_round_up = 1;
        std::string count_expression;
        const StructuredRecord *element = nullptr;
        std::size_t selector_offset = 0, selector_width = 0;
        std::uint64_t selector_mask = UINT64_MAX;
        bool nonzero_selector = false;
        /// @brief 动态 typed 槽的类型字段位于当前行的直接父记录。
        const iw_fastfile::RecordLayout::Field *kind_from_parent = nullptr;
        /// @brief 索引子数组用父记录的已绑定计数行获得实际数量。
        std::string indexed_count_name;
        const StructuredField *indexed_counts = nullptr;
        /// @brief 迭代链在每个子记录结束后读取的同型续接槽。
        std::size_t next_offset = 0;
        std::map<std::uint64_t, const StructuredRecord *> alternatives;
        std::map<std::uint64_t, PayloadBranch> payloads;
        /// @brief 借用与原始选择值匹配的内嵌布局；未知值没有子体读取。
        const StructuredRecord *alternative(std::uint64_t selector) const;
        /// @brief 借用当前选择下实际使用的数组元素记录。
        const StructuredRecord *array_element(std::uint64_t selector) const;
        /// @brief 借用根选择值指定的引用载荷，未声明的选择没有子体。
        const PayloadBranch *payload_for(std::uint64_t selector) const;
    };

    /// @brief 同时供 FF24 原生遍历和原始页使用的记录。
    struct StructuredRecord {
        /// @brief 深度优先读取的子行表，先完成当前行的普通字段再访问子行。
        struct TreeChildren {
            std::size_t slot, count_offset, count_width, alignment;
        };
        std::string name;
        iw_fastfile::RecordLayout layout;
        std::vector<StructuredField> fields;
        /// @brief 供领域引用查询使用的有序直接资产成员，借用本记录的字段。
        std::vector<const StructuredField *> direct_references;
        std::map<std::string, std::uint64_t, std::less<>> constants;
        /// @brief 可选的根字段。进入子体前读取一次，并在同一根的全部子体中使用。
        const iw_fastfile::RecordLayout::Field *root_selector = nullptr;
        /// @brief 仅当计数公式引用直接父记录时指定其声明。
        const StructuredRecord *count_parent = nullptr;
        /// @brief 仅在原生引用声明可递归时生效。计数单位为已进入的递归子记录。
        std::optional<std::size_t> recursion_limit;
        std::optional<std::size_t> body_stream;
        /// @brief 原生 DataReference 上下文，覆盖载荷对齐和逻辑流，保留第三槽。
        std::optional<std::array<std::uint32_t, 3>> data_context;
        std::optional<TreeChildren> tree_children;
        bool root = false;
        /// @brief 借用已声明的子体；布局中没有该子体时返回空指针。
        const StructuredField *child(std::string_view name) const;
    };

    /// @brief 保存跨记录引用使用的稳定地址。
    using StructuredLayouts = std::map<std::string, StructuredRecord, std::less<>>;

    /// @brief 原生 Character 属性作用所使用的八个命名 ScriptString 槽。
    inline constexpr std::string_view character_script_string_fields[] = {"scriptstring_field_0c",
        "scriptstring_field_10",
        "scriptstring_field_14",
        "scriptstring_field_18",
        "scriptstring_field_1c",
        "scriptstring_field_20",
        "scriptstring_field_24",
        "scriptstring_field_50"};

    /// @brief 混合空间中按源索引顺序提供给动画查询的四个 ScriptString 槽。
    inline constexpr std::string_view blend_space_script_string_fields[] = {
        "scriptstring_field_08", "scriptstring_field_0c", "scriptstring_field_3c", "scriptstring_field_50"};

    /// @brief 混合空间的两个坐标区间按源次序保存其四个端点。
    inline constexpr std::string_view blend_space_range_fields[] = {"range_0", "range_1", "range_2", "range_3"};

    /// @brief 动画集根头中原生重映射的名称槽，顺序用于引用报告。
    inline constexpr std::string_view animset_script_string_fields[] = {"scriptstring_field_08",
        "scriptstring_field_18",
        "scriptstring_field_34",
        "scriptstring_field_38",
        "scriptstring_field_3c",
        "scriptstring_field_40",
        "scriptstring_field_44",
        "scriptstring_field_48",
        "scriptstring_field_4c",
        "scriptstring_field_50",
        "scriptstring_field_54",
        "scriptstring_field_58"};

    /// @brief 装入已知布局及有序子体，保留原文本以固定来源修订。
    bool load_structured_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        const ScriptLayouts &script,
        std::string &text,
        StructuredLayouts &output,
        diagnostics::Failure &failure);

    /// @brief 使用既有 FF24 内联、alias 和 typed 绑定路径读取有序子体。
    bool read_structured_record(
        SourceState &source, std::uint64_t header, const StructuredRecord &record, diagnostics::Failure &failure);
}
