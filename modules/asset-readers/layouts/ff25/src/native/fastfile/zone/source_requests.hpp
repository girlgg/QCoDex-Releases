#pragma once
#include "zone.hpp"
#include "../../model_record.hpp"
#include "../../world_transients.hpp"
#include "../../../name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 使用物化视图的拥有来源校验其绑定布局。
    template<class Reader>
    const FeatureLayouts *source_feature_layouts(const Reader &graph,
        fastfile::zone::View view,
        diagnostics::Failure &failure,
        std::uint32_t *changelist = nullptr) {
        const auto *profile = graph.model_layouts(view, failure, changelist);
        if (!profile) {
            return nullptr;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return nullptr;
        }
        return &profile->features;
    }

    template<class Reader>
    const FeatureRecord *streaming_header_layout(
        const Reader &graph, fastfile::zone::View view, diagnostics::Failure &failure) {
        std::uint32_t changelist;
        const auto *layouts = source_feature_layouts(graph, view, failure, &changelist);
        if (!layouts) {
            return nullptr;
        }
        const auto *root = layouts->root_for_source(76, view.size, changelist);
        if (!root) {
            failure = {"invalid_streaminginfo", "StreamingInfo header differs from its source layout"};
        }
        return root;
    }

    template<class Reader>
    const FeatureRecord *streaming_metadata_layout(
        const Reader &graph, fastfile::zone::View view, diagnostics::Failure &failure) {
        std::uint32_t changelist;
        const auto *layouts = source_feature_layouts(graph, view, failure, &changelist);
        return layouts ? fastfile::zone::streaming_directory_layout(
                             *layouts->roots.at(76).for_build(changelist).child("directory"), view.size, failure)
                       : nullptr;
    }

    /** @brief streaminginfo 文件表的共有格式解码；名称与原 key 按同一输入核验。
     * @param[in] skip_absent_names 仅来源请求名称并集跳过原生 predicate 排除的 NULL 行；
     * World 按原索引读取保持默认严格合同，不压缩或重排其文件表。
     */
    template<class Reader>
    bool read_transient_file_fields(const Reader &graph,
        fastfile::zone::View header,
        std::vector<TransientFile> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool skip_absent_names = false) {
        const auto *root = streaming_header_layout(graph, header, operation_failure);
        if (!root) {
            return false;
        }
        const auto slot = root->child("directory")->offset;
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> metadata;
        if (!graph.resolve(header, slot, metadata, operation_failure)) {
            return false;
        }
        if (!metadata) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
            if (!graph.bytes(header, read_1, operation_failure)) {
                return false;
            }
            std::uint64_t read_2;
            if (!fastfile::u64(read_1, slot, read_2, operation_failure)) {
                return false;
            }
            if (read_2) {
                operation_failure =
                    diagnostics::Failure{"input_missing", "Streaming file metadata is not materialized"};
                return false;
            }
            operation_output = std::vector<TransientFile>{};
            return true;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph.bytes(*metadata, bytes, operation_failure)) {
            return false;
        }
        const auto *layout = streaming_metadata_layout(graph, *metadata, operation_failure);
        if (!layout) {
            return false;
        }
        const auto &files = *layout->child("file_rows");
        const auto text_slot = files.element->child("text")->offset;
        const auto key_offset = files.element->wire.at("key");
        std::uint32_t count;
        if (!fastfile::u32(bytes, files.count_offset, count, operation_failure)) {
            return false;
        }
        if (count > UINT16_MAX) {
            operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                qcodex::localization::message(
                    "message.record-streaming.streaminginfo_count_exceeds_the_configured_read_limit")};
            return false;
        }
        std::vector<TransientFile> result;
        if (!count) {
            operation_output = std::move(result);
            return true;
        }
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> rows;
        if (!graph.resolve(*metadata, files.offset, rows, operation_failure)) {
            return false;
        }
        if (!rows || rows->size != std::size_t(count) * files.stride) {
            operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                qcodex::localization::message(
                    "message.record-streaming.catalog_array_length_does_not_match_its_declaration")};
            return false;
        }
        result.reserve(count);
        for (std::size_t n = 0; n < count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!graph.subview(*rows, n * files.stride, files.stride, row, operation_failure)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> text;
            if (!graph.resolve(row, text_slot, text, operation_failure)) {
                return false;
            }
            if (!text) {
                // MP 139C310 在任何 type/group 判断前拒绝原 NULL；21E9AA0 跳过文件登记。
                // 这里只接受 resolve 成功得到的 NULL，不吞掉非 NULL 字段的绑定失败。
                if (skip_absent_names) {
                    continue;
                }
                operation_failure =
                    diagnostics::Failure{"input_missing", "Transient filename materialization is absent"};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan raw;
            if (!graph.bytes(*text, raw, operation_failure)) {
                return false;
            }
            if (raw.empty() || raw.back() != 0) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message("message.record-streaming.name_is_unterminated")};
                return false;
            }
            raw = raw.first(raw.size() - 1);
            if (raw.empty() || std::ranges::find(raw, 0) != raw.end()) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.name_is_empty_or_contains_an_embedded_terminator")};
                return false;
            }
            std::string name(reinterpret_cast<const char *>(raw.data()), raw.size());
            if (!io::valid_utf8(name)) {
                operation_failure = diagnostics::Failure{
                    "invalid_streaminginfo", localization::message("message.record-streaming.name_is_not_utf_8")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_3;
            if (!graph.bytes(row, read_3, operation_failure)) {
                return false;
            }
            std::uint64_t read_4;
            if (!fastfile::u64(read_3, key_offset, read_4, operation_failure)) {
                return false;
            }
            const auto key = read_4 & fastfile::zone::name_mask;
            if ((name_exchange::asset_hash(name) & fastfile::zone::name_mask) != key) {
                operation_failure = diagnostics::Failure{"invalid_streaminginfo",
                    qcodex::localization::message(
                        "message.record-streaming.transient_filename_does_not_match_its_declared_hash")};
                return false;
            }
            result.push_back({std::move(name), key});
        }
        operation_output = std::move(result);
        return true;
    }
}

namespace qcodex::asset_readers::ff25::native::fastfile {
    /// @brief 借用 Module 实际来源所固定的记录布局，供名称闭包和完整图读取共用。
    template<class Reader>
    const FeatureRecord *source_module_layout(const Reader &graph, zone::View module, diagnostics::Failure &failure) {
        const auto *layouts = source_feature_layouts(graph, module, failure);
        if (!layouts) {
            return nullptr;
        }
        const auto *layout = layouts->root_for_extent(378, module.size);
        if (!layout) {
            failure = {"dependency_visibility_unavailable", "FastFile module header differs from its source layout"};
        }
        return layout;
    }

    template<class Reader>
    bool read_source_module_names(
        const Reader &graph, zone::View module, std::vector<std::string> &names, diagnostics::Failure &failure) {
        ByteSpan header;
        if (!graph.bytes(module, header, failure)) {
            return false;
        }
        const auto *layout = source_module_layout(graph, module, failure);
        if (!layout) {
            return false;
        }
        const auto &names_field = *layout->child("names");
        const auto &text_field = *names_field.element->child("text");
        const auto count = zone::decode<std::uint32_t>(header.subspan(names_field.count_offset, sizeof(std::uint32_t)));
        std::optional<zone::View> array;
        if (!graph.resolve(module, names_field.offset, array, failure)) {
            return false;
        }
        if (!array) {
            if (count) {
                failure = {"dependency_visibility_unavailable", "FastFile module names are absent"};
                return false;
            }
            return true;
        }
        if (array->size != std::uint64_t(count) * names_field.stride) {
            failure = {"dependency_visibility_unavailable", "FastFile module name array extent differs"};
            return false;
        }
        for (std::uint32_t index = 0; index < count; ++index) {
            std::optional<zone::View> string;
            ByteSpan text;
            if (!graph.resolve(*array, std::size_t(index) * names_field.stride + text_field.offset, string, failure)) {
                return false;
            }
            if (!string || !graph.bytes(*string, text, failure)) {
                if (!string) {
                    failure = {"dependency_visibility_unavailable", "FastFile module contains an absent name"};
                }
                return false;
            }
            const auto body = text.empty() ? text : text.first(text.size() - 1);
            if (text.empty() || text.back() || std::ranges::find(body, 0) != body.end()) {
                failure = {
                    "dependency_visibility_unavailable", "FastFile module name is not a terminated native string"};
                return false;
            }
            const std::string logical(reinterpret_cast<const char *>(text.data()), text.size() - 1);
            if (logical.empty()) {
                failure = {"dependency_visibility_unavailable", "FastFile module request name is empty"};
                return false;
            }
            // SP A480110/MP 9ED8090按module+8(kind20/21)和+18低字节分组；
            // SP A4764F0/MP 9ECD500写入的是group+18，
            // 不能将module+18的0x5500/0x6A00等原始位直接当zone rawflags。
            // 此处只返回原名；source_visibility合并合法组的batch替代，不声明所选rawflags。
            names.push_back(logical);
        }
        return true;
    }

    /** @brief 只解释 gamemodeinit 实际引用的模块及 frontend，不按目录成员猜请求。 */
    template<class Reader>
    bool read_source_mode_names(
        const Reader &graph, zone::View root, std::vector<std::string> &names, diagnostics::Failure &failure) {
        // SP 1DBF240/MP 1CA2D50→1CA2FC0 独立核验 Module 和 frontend。
        ByteSpan header;
        if (!graph.bytes(root, header, failure)) {
            return false;
        }
        const auto *layouts = source_feature_layouts(graph, root, failure);
        if (!layouts) {
            return false;
        }
        const auto *layout = layouts->root_for_extent(376, root.size);
        if (!layout) {
            failure = {
                "dependency_visibility_unavailable", "FastFile gamemodeinit header differs from its source layout"};
            return false;
        }
        const auto &modules = *layout->child("modules");
        const auto &module_slot = *modules.element->child("module");
        const auto &frontend_slot = *layout->child("frontend");
        const auto count = zone::decode<std::uint64_t>(header.subspan(modules.count_offset, modules.count_width));
        std::optional<zone::View> array;
        if (!graph.resolve(root, modules.offset, array, failure)) {
            return false;
        }
        if ((count && !array) ||
            (array && (count > SIZE_MAX / modules.stride || array->size != count * modules.stride))) {
            failure = {"dependency_visibility_unavailable", "FastFile gamemodeinit module array extent differs"};
            return false;
        }
        for (std::size_t index = 0; index < count; ++index) {
            std::optional<zone::View> module;
            if (!graph.asset_field(
                    *array, index * modules.stride + module_slot.offset, module_slot.kind, module, failure)) {
                return false;
            }
            if (module && !read_source_module_names(graph, *module, names, failure)) {
                return false;
            }
        }
        std::optional<zone::View> frontend;
        return graph.asset_field(root, frontend_slot.offset, frontend_slot.kind, frontend, failure) &&
            (!frontend || read_source_module_names(graph, *frontend, names, failure));
    }

    /** @brief 从来源声明的目录、extra 和 synthetic 表读取原生文件名。 */
    template<class Reader>
    bool read_source_transient_names(const Reader &graph,
        zone::View header,
        std::vector<std::string> &names,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        const auto add_name = [&](zone::View parent, std::size_t field, std::uint64_t key, bool skip_empty) {
            ByteSpan parent_bytes;
            if (!graph.bytes(parent, parent_bytes, failure)) {
                return false;
            }
            if (field > parent_bytes.size() || parent_bytes.size() - field < 8) {
                failure = {"dependency_visibility_unavailable", "Native transient name field exceeds its row"};
                return false;
            }
            const auto raw = zone::decode<std::uint64_t>(parent_bytes.subspan(field, 8));
            // SP 22F50A7/50AC、MP 21EA307/30C对extra行NULL/空串明确跳过；
            // SP 22F4710、MP 21E9970的synthetic rows无该门。
            if (!raw) {
                if (skip_empty) {
                    return true;
                }
                failure = {"dependency_visibility_unavailable", "Native transient request name is absent"};
                return false;
            }
            std::optional<zone::View> target;
            ByteSpan text;
            if (!graph.resolve(parent, field, target, failure)) {
                return false;
            }
            if (!target) {
                failure = {"dependency_visibility_unavailable", "Native transient request name is not materialized"};
                return false;
            }
            if (!graph.bytes(*target, text, failure)) {
                return false;
            }
            const auto body = text.empty() ? text : text.first(text.size() - 1);
            if (text.empty() || text.back() || std::ranges::find(body, 0) != body.end()) {
                failure = {"dependency_visibility_unavailable", "Native transient request name is not terminated"};
                return false;
            }
            std::string logical(reinterpret_cast<const char *>(text.data()), text.size() - 1);
            if (logical.empty()) {
                if (skip_empty) {
                    return true;
                }
                failure = {"dependency_visibility_unavailable", "Native transient request name is empty"};
                return false;
            }
            std::uint64_t actual;
            if (!zone::name_identity(
                    ByteSpan(reinterpret_cast<const std::uint8_t *>(logical.data()), logical.size() + 1),
                    actual,
                    failure,
                    cancel)) {
                return false;
            }
            if (actual != (key & zone::name_mask)) {
                failure = {"dependency_visibility_unavailable",
                    "Native transient filename differs from its declared identity"};
                return false;
            }
            // 所有合法file type/group的名称batch替代取并集；不指定动态调度顺序或rawflags胜者。
            names.push_back(std::move(logical));
            return true;
        };
        std::vector<qcodex::asset_readers::ff25::native::TransientFile> files;
        if (!qcodex::asset_readers::ff25::native::read_transient_file_fields(
                graph, header, files, failure, cancel, true)) {
            return false;
        }
        for (const auto &file : files) {
            names.push_back(file.name);
        }
        const auto *root = streaming_header_layout(graph, header, failure);
        if (!root) {
            return false;
        }
        std::optional<zone::View> metadata;
        if (!graph.resolve(header, root->child("directory")->offset, metadata, failure)) {
            return false;
        }
        if (metadata) {
            // 当前22F4840从root+80取得200B目录；+70/+A8为40B file表。
            // 22F5072..50D6另读+78/+BC的32B rows，从index1的+10 name/+08 key注册。
            // MP 21E9AA0→139C350独立消费同三字段；21EA2D1..344为32B extra注册。
            ByteSpan bytes;
            if (!graph.bytes(*metadata, bytes, failure)) {
                return false;
            }
            const auto *layout = streaming_metadata_layout(graph, *metadata, failure);
            if (!layout) {
                return false;
            }
            if (!layout->constants.at("source_name_directory")) {
                // 明确缺少字段布局，区别于目录枚举或来源核验失败，不推断任何外部来源。
                failure = {"dependency_visibility_unsupported_layout",
                    std::format(
                        "Native transient request closure has no registered name layout for directory extent {}",
                        bytes.size())};
                return false;
            }
            const auto &field = *layout->child("extra_names");
            const auto count = zone::decode<std::uint32_t>(bytes.subspan(field.count_offset, field.count_width));
            const auto first = layout->constants.at("first_extra_name");
            if (count > first) {
                std::optional<zone::View> rows;
                if (!graph.resolve(*metadata, field.offset, rows, failure)) {
                    return false;
                }
                if (!rows || rows->size != std::uint64_t(count) * field.stride) {
                    failure = {"dependency_visibility_unavailable",
                        "Native transient extra filename rows differ from their source layout"};
                    return false;
                }
                const auto name_offset = field.element->child("text")->offset;
                const auto key = field.element->wire.at("key");
                for (std::size_t index = first; index < count; ++index) {
                    zone::View row;
                    ByteSpan fields;
                    if (!graph.subview(*rows, index * field.stride, field.stride, row, failure) ||
                        !graph.bytes(row, fields, failure) ||
                        !add_name(row, name_offset, zone::decode<std::uint64_t>(fields.subspan(key, 8)), true)) {
                        return false;
                    }
                }
            }
        }
        // SP 22F5112→22F4710、MP 21EA372→21E9970 还消费 synthetic 的 key/name 行。
        const auto &synthetic_field = *root->child("synthetic");
        std::optional<zone::View> synthetic;
        if (!graph.resolve(header, synthetic_field.offset, synthetic, failure)) {
            return false;
        }
        if (synthetic) {
            ByteSpan fields;
            if (!graph.bytes(*synthetic, fields, failure)) {
                return false;
            }
            if (fields.size() != synthetic_field.stride) {
                failure = {"dependency_visibility_unavailable",
                    "Native transient synthetic description differs from its source layout"};
                return false;
            }
            const auto &field = *synthetic_field.element->child("names");
            const auto count = zone::decode<std::uint32_t>(fields.subspan(field.count_offset, field.count_width));
            std::optional<zone::View> rows;
            if (!graph.resolve(*synthetic, field.offset, rows, failure)) {
                return false;
            }
            if ((count && !rows) || (rows && rows->size != std::uint64_t(count) * field.stride)) {
                failure = {"dependency_visibility_unavailable", "Native transient synthetic name array extent differs"};
                return false;
            }
            const auto name_offset = field.element->child("text")->offset;
            const auto key = field.element->wire.at("key");
            for (std::size_t index = 0; index < count; ++index) {
                zone::View row;
                ByteSpan values;
                if (!graph.subview(*rows, index * field.stride, field.stride, row, failure) ||
                    !graph.bytes(row, values, failure) ||
                    !add_name(row, name_offset, zone::decode<std::uint64_t>(values.subspan(key, 8)), false)) {
                    return false;
                }
            }
        }
        return true;
    }
}
