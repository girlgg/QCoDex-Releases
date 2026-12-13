#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /// @brief 脚本对象已证实的有序数组、标签分支和源字节范围。
    struct ScriptLayouts {
        enum class Row : std::uint8_t {
            bytes,
            value,
            list_value,
            list
        };
        enum class Target : std::uint8_t {
            text,
            object,
            lists,
            text_reference
        };
        struct Array {
            std::string name;
            std::size_t offset = 0, count_offset = 0, count_width = 0, alignment = 1, stride = 0;
            Row row = Row::bytes;
            bool presence = false;
        };
        struct Table {
            iw_fastfile::RecordLayout wire;
            std::vector<Array> arrays;
            /// @brief 借用当前表中的已声明数组。
            const Array *array(std::string_view name) const;
        };
        struct Reference {
            std::size_t offset = 0, alignment = 1;
            bool presence = false;
        };
        struct Branch {
            Target target;
            const iw_fastfile::RecordLayout *wire;
            Reference reference;
            std::size_t alignment;
            bool presence;
        };
        iw_fastfile::RecordLayout root, value, list_value, word, string, string_reference, long_string_reference;
        Table object, lists, list;
        std::map<std::uint8_t, Branch> branches;
        /// @brief 内容、配置引用和角色组装使用的已核验字段与标签。
        struct Projection {
            const Array *property_keys = nullptr, *property_values = nullptr, *list_values = nullptr,
                        *list_rows = nullptr, *list_row_values = nullptr;
            std::uint8_t text_tag = 0, object_entry_tag = 0, list_tag = 0, animation_text_tag = 0, reference_tag = 0,
                         index_tag = 0;
        } projection;
        /// @brief 借用原生标签路由，保留未知或直接在父行中的标签。
        const Branch *branch(std::uint8_t tag) const;
    };

    /// @brief 装入脚本对象和标签分支，同一快照保留各有效记录的稳定地址。
    bool load_script_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        ScriptLayouts &output,
        diagnostics::Failure &failure);
    /// @brief 读取父记录中已有的32B脚本对象及其子值，复用bundle与AI类型的相同原生字段规则。
    bool read_script_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind115的48B头内对象及其原生tag分支；不解释脚本业务值。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态。
     * @param[in] header 已读取的48B头逻辑坐标。
     * @param[out] failure 读取失败的实际范围、引用或取消诊断。
     */
    bool read_script_bundle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
