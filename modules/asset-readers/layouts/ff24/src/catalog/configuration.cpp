#include "configuration.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "types.hpp"
#include "../native/animation_references.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/serialization/structured_scripts.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <bit>
#include <format>
#include <algorithm>
#include <map>
#include <set>
#include <cstdlib>

namespace qcodex::asset_readers::ff24::catalog_detail {
    bool script_model_key(std::string_view text, std::uint64_t &output, diagnostics::Failure &failure) {
        if (text.starts_with("#x4")) {
            const auto literal = std::string(text.substr(3));
            output = std::strtoull(literal.c_str(), nullptr, 16) & UINT64_C(0x7fffffffffffffff);
            return true;
        }
        if (text.starts_with("#x")) {
            failure = {"unresolved_model_literal",
                "FF24 customization model literal requires an unobserved runtime fallback key"};
            return false;
        }
        if (text.starts_with(',')) {
            text.remove_prefix(1);
        }
        output = text.empty() ? 0 : script_reference_key(text, UINT64_C(0x47f5817a5ef961ba));
        return true;
    }
    namespace {
        using ScriptLayouts = native::serialization::ScriptLayouts;

        struct ScriptRows {
            std::size_t count = 0;
            std::optional<std::size_t> first;
        };

        bool script_rows(const native::serialization::Memory &memory,
            std::size_t owner,
            native::ByteSpan bytes,
            const ScriptLayouts::Array &field,
            ScriptRows &output,
            diagnostics::Failure &failure) {
            output.count = iw_fastfile::data_word(bytes.subspan(field.count_offset, field.count_width));
            if (output.count > SIZE_MAX / field.stride) {
                failure = {"invalid_content", "FF24 script array extent exceeds its source range"};
                return false;
            }
            return memory.resolve(owner + field.offset, output.count * field.stride, output.first, failure);
        }

        bool script_properties(const native::serialization::Memory &memory,
            std::size_t at,
            ScriptRows &keys,
            ScriptRows &values,
            std::string_view diagnostic,
            diagnostics::Failure &failure) {
            const auto &layout = memory.script_layouts();
            native::ByteSpan header;
            if (!memory.bytes(at, layout.object.wire.size, header, failure) ||
                !script_rows(memory, at, header, *layout.projection.property_keys, keys, failure) ||
                !script_rows(memory, at, header, *layout.projection.property_values, values, failure)) {
                return false;
            }
            if (keys.count != values.count || (keys.count && (!keys.first || !values.first))) {
                failure = {"invalid_content", std::string(diagnostic)};
                return false;
            }
            return true;
        }

        bool script_value_at(const native::serialization::Memory &memory,
            std::size_t row,
            const iw_fastfile::RecordLayout &layout,
            ScriptValue &output,
            diagnostics::Failure &failure) {
            native::ByteSpan bytes;
            if (!memory.bytes(row, layout.size, bytes, failure)) {
                return false;
            }
            output = {bytes[layout.at("tag")], row + layout.at("payload"), row + layout.at("tag")};
            return true;
        }
    }

    bool script_property(const native::serialization::Memory &memory,
        std::size_t object,
        std::uint64_t property,
        std::optional<ScriptValue> &output,
        diagnostics::Failure &failure) {
        const auto &layout = memory.script_layouts();
        ScriptRows keys, values;
        if (!script_properties(memory,
                object,
                keys,
                values,
                "FF24 ScriptObject has nonempty properties without key/value storage",
                failure)) {
            return false;
        }
        std::optional<ScriptValue> result;
        const auto key_offset = layout.word.at("value");
        std::size_t first = 0, last = keys.count;
        while (first < last) {
            const auto middle = (first + last) / 2;
            native::ByteSpan raw;
            std::uint64_t key;
            if (!memory.bytes(*keys.first + middle * layout.word.size, layout.word.size, raw, failure) ||
                !native::u64(raw, key_offset, key, failure)) {
                return false;
            }
            if (key == property) {
                if (!script_value_at(
                        memory, *values.first + middle * layout.value.size, layout.value, result.emplace(), failure)) {
                    return false;
                }
                break;
            }
            if (key < property) {
                first = middle + 1;
            } else {
                last = middle;
            }
        }
        output = result;
        return true;
    }

    bool script_text(const native::serialization::Memory &memory,
        const ScriptValue &value,
        std::optional<std::string> &output,
        diagnostics::Failure &failure) {
        const auto &layout = memory.script_layouts();
        std::optional<std::string> result;
        if (value.tag == layout.projection.text_tag) {
            std::optional<std::size_t> descriptor, text;
            if (!memory.resolve(value.payload, layout.string.size, descriptor, failure) ||
                (descriptor && !memory.resolve(*descriptor + layout.string.at("text"), 1, text, failure))) {
                return false;
            }
            if (text) {
                std::string content;
                bool terminated;
                if (!memory.text(*text, 1 << 20, content, terminated, failure)) {
                    return false;
                }
                if (!terminated) {
                    failure = {"invalid_content", "FF24 ScriptValue text is not terminated within its loaded range"};
                    return false;
                }
                result = std::move(content);
            }
        }
        output = std::move(result);
        return true;
    }

    bool script_array(const native::serialization::Memory &memory,
        const ScriptValue &value,
        std::vector<ScriptValue> &output,
        diagnostics::Failure &failure) {
        const auto &layout = memory.script_layouts();
        std::vector<ScriptValue> result;
        if (value.tag == layout.projection.list_tag) {
            std::optional<std::size_t> descriptor;
            if (!memory.resolve(value.payload, layout.lists.wire.size, descriptor, failure)) {
                return false;
            }
            if (descriptor) {
                native::ByteSpan header;
                ScriptRows rows;
                if (!memory.bytes(*descriptor, layout.lists.wire.size, header, failure) ||
                    !script_rows(memory, *descriptor, header, *layout.projection.list_values, rows, failure)) {
                    return false;
                }
                if (rows.count && !rows.first) {
                    failure = {"invalid_content", "FF24 ScriptArray has values without storage"};
                    return false;
                }
                for (std::size_t index = 0; index < rows.count; ++index) {
                    if (!script_value_at(memory,
                            *rows.first + index * layout.value.size,
                            layout.value,
                            result.emplace_back(),
                            failure)) {
                        return false;
                    }
                }
            }
        }
        output = std::move(result);
        return true;
    }

    std::uint64_t script_reference_key(std::string_view text, std::uint64_t seed) {
        auto hash = seed;
        for (std::size_t index = 0; index < text.size();) {
            const auto byte = static_cast<unsigned char>(text[index]);
            if (byte == '/' || byte == '\\') {
                hash = ((hash ^ '/') * UINT64_C(0x100000001b3)) & UINT64_C(0x7fffffffffffffff);
                do {
                    ++index;
                } while (index < text.size() && (text[index] == '/' || text[index] == '\\'));
            } else {
                const auto normalized = byte >= 'A' && byte <= 'Z' ? std::int64_t(byte + ('a' - 'A'))
                                                                   : std::int64_t(static_cast<std::int8_t>(byte));
                hash = (hash ^ static_cast<std::uint64_t>(normalized)) * UINT64_C(0x100000001b3);
                ++index;
            }
        }
        return (hash & UINT64_C(0x7fffffffffffffff)) | (seed & UINT64_C(0x8000000000000000));
    }
    bool script_reference(const native::serialization::Memory &memory,
        const ScriptValue &value,
        std::uint64_t seed,
        std::optional<std::uint64_t> &output,
        diagnostics::Failure &failure) {
        std::optional<std::uint64_t> result;
        const auto &projection = memory.script_layouts().projection;
        if (value.tag == projection.reference_tag) {
            native::ByteSpan raw;
            std::uint64_t key;
            if (!memory.bytes(value.payload, 8, raw, failure) || !native::u64(raw, 0, key, failure)) {
                return false;
            }
            result = key;
        } else if (value.tag == projection.text_tag) {
            std::optional<std::string> text;
            if (!script_text(memory, value, text, failure)) {
                return false;
            }
            if (text) {
                result = script_reference_key(*text, seed);
            }
        }
        output = result;
        return true;
    }
    namespace {
        /** @brief 已完成类型化读取中的配置引用投影；原生偏移不泄漏给共享业务。 */
        struct References {
            struct TypedField {
                std::size_t offset, count;
                std::uint32_t kind;
            };
            const native::serialization::Memory &memory;
            std::vector<native::AnimationReference> values;
            diagnostics::Failure &failure;
            std::stop_token stop;
            std::vector<ConfigurationScriptString> tokens;

            bool script_string(std::size_t slot, std::string field) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (tokens.size() >= 200000) {
                    failure = {"resource_limit", "FF24 configuration declares more than 200000 scriptstring slots"};
                    return false;
                }
                native::ByteSpan bytes;
                std::uint32_t index;
                if (!memory.bytes(slot, 4, bytes, failure) || !native::u32(bytes, 0, index, failure)) {
                    return false;
                }
                tokens.push_back({std::move(field),
                    index,
                    index < memory.scriptstrings.size() ? memory.scriptstrings[index] : std::nullopt,
                    slot,
                    index < memory.scriptstrings.size()});
                return true;
            }
            /** @brief 03adcbf0/03add280/03add0c0 的实际 ScriptString 调用，不解释状态运行条件。 */
            bool class_tokens(std::size_t header) {
                using native::serialization::StructuredField;
                using native::serialization::StructuredRecord;
                const auto label = [](std::string_view owner, std::size_t offset) {
                    return std::format("{}+0x{:x}", owner, offset);
                };
                const auto array = [&](std::size_t owner,
                                       const StructuredField &field,
                                       std::size_t &count,
                                       std::optional<std::size_t> &first) {
                    native::ByteSpan bytes;
                    if (!memory.bytes(owner + field.count_offset, field.count_width, bytes, failure)) {
                        return false;
                    }
                    count = iw_fastfile::data_word(bytes);
                    return memory.resolve(owner + field.offset, count * field.stride, first, failure);
                };
                const auto tokens_from = [&](std::size_t owner,
                                             const StructuredField &field,
                                             std::string_view prefix,
                                             bool label_child = false) {
                    std::optional<std::size_t> first;
                    std::size_t count;
                    if (!array(owner, field, count, first)) {
                        return false;
                    }
                    const auto element = field.element->layout.at("label");
                    for (std::size_t index = 0; first && index < count; ++index) {
                        const auto path = std::format("{}[{}]", label(prefix, field.offset), index);
                        if (!script_string(
                                *first + index * field.stride + element, label_child ? label(path, element) : path)) {
                            return false;
                        }
                    }
                    return true;
                };
                const auto &root = *memory.root_layout(56).structured;
                const auto class_label = root.layout.at("class_label");
                if (!script_string(header + class_label, label("AnimClass", class_label))) {
                    return false;
                }
                for (const auto name : {"tokens_a_0", "tokens_a_1", "tokens_a_2", "tokens_b_0", "tokens_b_1"}) {
                    if (!tokens_from(header, *root.child(name), "AnimClass")) {
                        return false;
                    }
                }
                const auto &descriptor = *root.child("descriptor");
                std::optional<std::size_t> descriptor_at;
                if (!memory.resolve(header + descriptor.offset, descriptor.stride, descriptor_at, failure)) {
                    return false;
                }
                if (!descriptor_at) {
                    return true;
                }
                const auto prefix = label("AnimClass", descriptor.offset) + ".descriptor";
                const auto descriptor_label = descriptor.element->layout.at("descriptor_label");
                if (!script_string(*descriptor_at + descriptor_label, label(prefix, descriptor_label))) {
                    return false;
                }
                for (const auto name : {"states", "aliases"}) {
                    const auto &group = *descriptor.element->child(name);
                    const StructuredRecord &element = *group.element;
                    std::optional<std::size_t> first;
                    std::size_t count;
                    if (!array(*descriptor_at, group, count, first)) {
                        return false;
                    }
                    const auto label_0 = element.layout.at("label_0");
                    const auto label_1 = element.layout.at("label_1");
                    for (std::size_t index = 0; first && index < count; ++index) {
                        const auto row = *first + index * group.stride;
                        const auto field = std::format("{}[{}]", label(prefix, group.offset), index);
                        if (!script_string(row + label_0, label(field, label_0)) ||
                            !script_string(row + label_1, label(field, label_1)) ||
                            !tokens_from(row, *element.child("entries"), field)) {
                            return false;
                        }
                        if (const auto *conditions = element.child("conditions");
                            conditions && !tokens_from(row, *conditions, field, true)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool script_tokens(std::size_t header, std::uint32_t kind) {
                if (kind == 56) {
                    return class_tokens(header);
                }
                if (kind == 100) {
                    // 03add4b0 在根 mode 分支前映射这些原 u32 SS 槽；不把源编号当运行时驻留 ID。
                    const auto &layout = memory.root_layout(kind).structured->layout;
                    for (const auto field : native::serialization::animset_script_string_fields) {
                        const auto offset = layout.at(field);
                        if (!script_string(header + offset, std::format("Animset+0x{:x}", offset))) {
                            return false;
                        }
                    }
                    return true;
                }
                if (kind == 65) {
                    // 03ada0f0 仅在根 +0x3c 调用原序 ScriptString 表映射；集合首字段不作字符串解释。
                    const auto offset = memory.root_layout(kind).structured->layout.at("scriptstring_field_3c");
                    return script_string(header + offset, std::format("AIType+0x{:x}", offset));
                }
                if (kind == 66) {
                    // 03ae0c30 对这八个原 u32 槽逐一调用 03bbd310 的原序表映射。
                    const auto first = tokens.size();
                    const auto &layout = memory.root_layout(kind).structured->layout;
                    for (const auto name : native::serialization::character_script_string_fields) {
                        const auto offset = layout.at(name);
                        if (!script_string(header + offset, std::format("Character+0x{:x}", offset))) {
                            return false;
                        }
                    }
                    constexpr std::uint64_t properties[]{UINT64_C(0x6eb271094a7c4a96),
                        UINT64_C(0xa7fad3b5caaed323),
                        UINT64_C(0x98d29d9df306d35c),
                        UINT64_C(0x0e1b8a2cda2a36f9),
                        UINT64_C(0x8d0e6d3978535fdb),
                        UINT64_C(0xcb1b71997ebf2a1a),
                        UINT64_C(0x564f35e9942a9c10),
                        UINT64_C(0x55dc0c37ebfd143c)};
                    for (std::size_t index = 0; index < std::size(properties); ++index) {
                        auto &token = tokens[first + index];
                        token.consumer_property = properties[index];
                        token.consumer_ordinal = index < 6 ? static_cast<std::uint32_t>(index / 2 + 1)
                            : index == 6                   ? 4u
                                                           : 0u;
                        if (index >= 6) {
                            token.consumer_condition =
                                "native-6aa83c0:unconditional field declaration;runtime emission not executed";
                        } else if (index % 2 == 0) {
                            token.consumer_condition = std::format(
                                "native-6aa83c0:mapped(Character+0x{:x})!=0;runtime condition not evaluated",
                                token.slot - header);
                        } else {
                            token.consumer_condition = std::format(
                                "native-6aa83c0:mapped(Character+0x{:x})==0 && mapped(Character+0x{:x})!=0;runtime condition not evaluated",
                                tokens[first + index - 1].slot - header,
                                token.slot - header);
                        }
                    }
                }
                if (kind == 116) {
                    // 03adfc60 的四个 SS 槽；来源表编号不混同 formatter 的运行时驻留 ID。
                    const auto &layout = memory.root_layout(kind).structured->layout;
                    for (const auto field : native::serialization::blend_space_script_string_fields) {
                        const auto offset = layout.at(field);
                        if (!script_string(header + offset, std::format("BlendSpace2D+0x{:x}", offset))) {
                            return false;
                        }
                    }
                }
                return true;
            }

            bool add(std::size_t slot, std::uint32_t kind, std::string field) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<std::size_t> target;
                const auto &type = memory.root_layout(kind);
                if (!memory.resolve_asset(slot, kind, type.size, target, failure)) {
                    failure.message = localization::Text(std::format(
                                          "FF24 configuration {} (kind {}, slot {}): ", field, kind, slot)) +
                        failure.message;
                    return false;
                }
                if (!target) {
                    return true;
                }
                native::ByteSpan bytes, declaration;
                std::uint64_t raw = type.fixed_key.value_or(0);
                if (!memory.bytes(slot, 8, declaration, failure) || !memory.bytes(*target, type.size, bytes, failure) ||
                    (type.key_offset && !native::u64(bytes, *type.key_offset, raw, failure))) {
                    return false;
                }
                values.push_back({std::move(field),
                    kind,
                    raw,
                    *target,
                    {},
                    native::Bytes(declaration.begin(), declaration.end()),
                    true});
                return true;
            }
            bool fixed(std::size_t first, std::size_t count, std::uint32_t kind, std::string_view field) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!add(first + index * 8, kind, std::format("{}[{}]", field, index))) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 原字段直接存储稳定资产键；不把该键当作 Memory 中的指针或本地所有权。 */
            bool raw_key(std::size_t slot, std::uint32_t kind, std::string field, std::string condition) {
                native::ByteSpan bytes;
                std::uint64_t key;
                if (!memory.bytes(slot, 8, bytes, failure) || !native::u64(bytes, 0, key, failure)) {
                    return false;
                }
                if (key) {
                    values.push_back({std::move(field),
                        kind,
                        key,
                        slot,
                        std::move(condition),
                        native::Bytes(bytes.begin(), bytes.end())});
                }
                return true;
            }
            /** @brief 皮肤 ScriptObject 的明确模型声明；保留属性键和原值，不选择高细节或前端模式。 */
            bool skin_models(std::size_t object, std::string_view field) {
                const auto &wire = memory.script_layouts().value;
                for (const auto property : {UINT64_C(0x4c960bfa5ecaa9e0), UINT64_C(0x26e4975a02dc131a)}) {
                    std::optional<ScriptValue> value;
                    std::optional<std::string> text;
                    if (!script_property(memory, object, property, value, failure) ||
                        (value && !script_text(memory, *value, text, failure))) {
                        return false;
                    }
                    if (!text || text->empty()) {
                        continue;
                    }
                    std::uint64_t key;
                    native::ByteSpan original;
                    if (!script_model_key(*text, key, failure) ||
                        !memory.bytes(value->tag_slot - wire.at("tag"), wire.size, original, failure)) {
                        return false;
                    }
                    if (key) {
                        values.push_back({std::format("{}[property=0x{:016x}].value", field, property),
                            9,
                            key,
                            value->tag_slot,
                            std::format(
                                "explicit model text={};native model key conversion 2721730/501c880;property label hash={};declaration only;runtime variant/frontend selection unverified",
                                *text,
                                property == UINT64_C(0x4c960bfa5ecaa9e0) ? "headmodel" : "headmodelhighres"),
                            native::Bytes(original.begin(), original.end())});
                    }
                }
                return true;
            }
            /** @brief 与原生读取器固定 typed 槽逐项对应，不以字段标签推定选中状态。 */
            bool fields(std::size_t header, std::initializer_list<TypedField> fields, std::string_view owner) {
                for (const auto &field : fields) {
                    if (!fixed(header + field.offset,
                            field.count,
                            field.kind,
                            std::format("{}+0x{:x}", owner, field.offset))) {
                        return false;
                    }
                }
                return true;
            }
            bool block(
                std::size_t slot, std::size_t size, std::initializer_list<TypedField> fields, std::string_view owner) {
                std::optional<std::size_t> header;
                return memory.resolve(slot, size, header, failure) && (!header || this->fields(*header, fields, owner));
            }
            /** @brief 依已声明的字段与内嵌范围投影直接资产引用。 */
            bool declared_assets(std::size_t header,
                const native::serialization::StructuredRecord &record,
                std::string_view owner,
                std::size_t relative = 0) {
                using native::serialization::StructuredAction;
                for (const auto &field : record.fields) {
                    const auto offset = relative + field.offset;
                    if (field.action == StructuredAction::asset &&
                        !add(header + field.offset, field.kind, std::format("{}+0x{:x}[0]", owner, offset))) {
                        return false;
                    }
                    if (field.action == StructuredAction::inline_array &&
                        !configured_inline_assets(header, field, std::format("{}+0x{:x}", owner, offset))) {
                        return false;
                    }
                    if (field.action == StructuredAction::embedded &&
                        !declared_assets(header + field.offset, *field.element, owner, offset)) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 只读取存在的原始行数组，数量宽度与步长由对应布局给定。 */
            bool rows(std::size_t header,
                std::size_t count_offset,
                std::size_t width,
                std::size_t pointer_offset,
                std::size_t stride,
                std::optional<std::size_t> &output,
                std::size_t &length) {
                output.reset();
                length = 0;
                std::optional<std::size_t> declared;
                if (!memory.resolve(header + pointer_offset, 0, declared, failure)) {
                    return false;
                }
                if (!declared) {
                    return true;
                }
                native::ByteSpan bytes;
                std::uint64_t count = 0;
                if (!memory.bytes(header + count_offset, width, bytes, failure)) {
                    return false;
                }
                if (width == 8) {
                    if (!native::u64(bytes, 0, count, failure)) {
                        return false;
                    }
                } else if (width == 4) {
                    std::uint32_t value;
                    if (!native::u32(bytes, 0, value, failure)) {
                        return false;
                    }
                    count = value;
                } else if (width == 1 || width == 2) {
                    count = iw_fastfile::data_word(bytes);
                } else {
                    failure = {"invalid_content", "FF24 configuration count width is not a declared layout"};
                    return false;
                }
                if (count > 100000 || stride > SIZE_MAX / std::max<std::uint64_t>(count, 1)) {
                    failure = {"resource_limit", "FF24 configuration reference table exceeds its bounded range"};
                    return false;
                }
                length = static_cast<std::size_t>(count);
                return memory.resolve(header + pointer_offset, length * stride, output, failure);
            }
            bool table(std::size_t header,
                std::size_t count_offset,
                std::size_t width,
                std::size_t pointer_offset,
                std::size_t stride,
                std::initializer_list<TypedField> fields,
                std::string_view owner) {
                std::optional<std::size_t> data;
                std::size_t count;
                if (!rows(header, count_offset, width, pointer_offset, stride, data, count)) {
                    return false;
                }
                for (std::size_t row = 0; data && row < count; ++row) {
                    if (!this->fields(*data + row * stride, fields, std::format("{}[{}]", owner, row))) {
                        return false;
                    }
                }
                return true;
            }
            bool images(std::size_t slot, std::string_view owner) {
                const auto &layout = memory.configuration_record("ImageArrayDescriptor");
                const auto &images = *layout.child("images");
                std::optional<std::size_t> descriptor;
                return memory.resolve(slot, layout.layout.size, descriptor, failure) &&
                    (!descriptor || configured_array(*descriptor, images, owner));
            }
            bool material_rows(std::size_t slot, std::size_t count, std::string_view owner) {
                const auto &layout = memory.configuration_record("WeaponMaterialRow");
                std::optional<std::size_t> data;
                if (!memory.resolve(slot, count * layout.layout.size, data, failure)) {
                    return false;
                }
                for (std::size_t row = 0; data && row < count; ++row) {
                    if (!declared_assets(*data + row * layout.layout.size, layout, std::format("{}[{}]", owner, row))) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 遍历原 ScriptObject 的值序列，只投影已证 tag9 显式 @ 的 kind7 覆盖声明。
             * @note 315aef0→3d30140→3d2ff50 登记前缀键；3d2f940→492f4a0 将该键用于 typed7。
             * 不带显式覆盖的树内名字仍依赖实际树编译，不据名字创建资产引用或选择动作。
             */
            bool script_animations(std::size_t object, std::string field, std::size_t depth = 0) {
                if (depth >= 256) {
                    failure = {"invalid_content", "FF24 script animation object exceeds the native nesting limit"};
                    return false;
                }
                const auto &layout = memory.script_layouts();
                ScriptRows keys, rows;
                if (!script_properties(memory,
                        object,
                        keys,
                        rows,
                        "FF24 script animation object lacks declared key/value rows",
                        failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < keys.count; ++index) {
                    native::ByteSpan bytes;
                    std::uint64_t key;
                    if (!memory.bytes(*keys.first + index * layout.word.size, layout.word.size, bytes, failure) ||
                        !native::u64(bytes, layout.word.at("value"), key, failure) ||
                        !script_animation_value(*rows.first + index * layout.value.size,
                            layout.value,
                            std::format("{}.property[{};key=0x{:016x}]", field, index, key),
                            depth)) {
                        return false;
                    }
                }
                return true;
            }

            bool script_animation_array(std::size_t array, const std::string &field, std::size_t depth) {
                const auto &layout = memory.script_layouts();
                native::ByteSpan header;
                ScriptRows first, second;
                if (!memory.bytes(array, layout.lists.wire.size, header, failure) ||
                    !script_rows(memory, array, header, *layout.projection.list_values, first, failure) ||
                    !script_rows(memory, array, header, *layout.projection.list_rows, second, failure)) {
                    return false;
                }
                if ((first.count && !first.first) || (second.count && !second.first)) {
                    failure = {"invalid_content", "FF24 script animation array lacks declared value rows"};
                    return false;
                }
                for (std::size_t index = 0; index < first.count; ++index) {
                    if (!script_animation_value(*first.first + index * layout.value.size,
                            layout.value,
                            std::format("{}.values[{}]", field, index),
                            depth)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < second.count; ++index) {
                    const auto row = *second.first + index * layout.list.wire.size;
                    native::ByteSpan bytes;
                    ScriptRows children;
                    if (!memory.bytes(row, layout.list.wire.size, bytes, failure) ||
                        !script_rows(memory, row, bytes, *layout.projection.list_row_values, children, failure)) {
                        return false;
                    }
                    if (children.count && !children.first) {
                        failure = {"invalid_content", "FF24 script animation secondary row lacks declared children"};
                        return false;
                    }
                    for (std::size_t child = 0; child < children.count; ++child) {
                        if (!script_animation_value(*children.first + child * layout.list_value.size,
                                layout.list_value,
                                std::format("{}.rows[{}].children[{}]", field, index, child),
                                depth)) {
                            return false;
                        }
                    }
                }
                return true;
            }

            bool script_animation_value(
                std::size_t row, const iw_fastfile::RecordLayout &wire, const std::string &field, std::size_t depth) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_content", "FF24 script animation value exceeds the native nesting limit"};
                    return false;
                }
                const auto &layout = memory.script_layouts();
                native::ByteSpan bytes;
                if (!memory.bytes(row, wire.size, bytes, failure)) {
                    return false;
                }
                const auto tag_offset = wire.at("tag");
                const auto tag = bytes[tag_offset];
                const auto *branch = layout.branch(tag);
                if (!branch) {
                    return true;
                }
                const auto payload = row + wire.at("payload");
                std::optional<std::size_t> descriptor;
                if (branch->target == ScriptLayouts::Target::object) {
                    return memory.resolve(payload, branch->wire->size, descriptor, failure) &&
                        (!descriptor || script_animations(*descriptor, field, depth + 1));
                }
                if (branch->target == ScriptLayouts::Target::lists) {
                    return memory.resolve(payload, branch->wire->size, descriptor, failure) &&
                        (!descriptor || script_animation_array(*descriptor, field, depth + 1));
                }
                if (tag != layout.projection.animation_text_tag) {
                    return true;
                }
                const native::Bytes declaration(bytes.begin() + tag_offset, bytes.end());
                std::optional<std::size_t> record, text;
                if (!memory.resolve(payload, branch->wire->size, descriptor, failure) ||
                    (descriptor &&
                        !memory.resolve(*descriptor + branch->reference.offset, layout.string.size, record, failure)) ||
                    (record && !memory.resolve(*record + layout.string.at("text"), 1, text, failure))) {
                    return false;
                }
                if (!text) {
                    return true;
                }
                std::string name;
                bool terminated;
                if (!memory.text(*text, 1 << 20, name, terminated, failure)) {
                    return false;
                }
                if (!terminated) {
                    failure = {"invalid_content", "FF24 script animation name is not terminated in its loaded range"};
                    return false;
                }
                const auto split = name.find('@');
                if (split == std::string::npos || !split) {
                    return true;
                }
                std::uint64_t key;
                // 3d2ff50 经 5f547c0 将显式前缀复制到含终止符的 256B 缓冲，
                // 随后与原 model literal 使用同一 47f5817a5ef961ba 名字键算法。
                const auto prefix = std::string_view(name).substr(0, std::min(split, std::size_t{255}));
                if (!script_model_key(prefix, key, failure)) {
                    return false;
                }
                values.push_back({field,
                    7,
                    key,
                    row + tag_offset,
                    std::format("native-315aef0/3d2ff50/3d2f940/492f4a0;tag{} explicit @ prefix override=", tag) +
                        name + ";tree compilation declaration;runtime action not selected",
                    declaration});
                return true;
            }
            bool customization_profile(std::size_t header) {
                const auto &script = memory.script_layouts();
                const auto data = script.root.at("data_descriptor");
                const auto owner = std::format("ScriptBundle+0x{:x}", data);
                for (const auto [property, seed] :
                    {std::pair{UINT64_C(0x0f86028eb2247509), UINT64_C(0x630c0fff6758a320)},
                        std::pair{UINT64_C(0xd6601fb901a83313), UINT64_C(0x273b574fbbe69e62)}}) {
                    std::optional<ScriptValue> value;
                    if (!script_property(memory, header + data, property, value, failure)) {
                        return false;
                    }
                    if (!value) {
                        continue;
                    }
                    std::optional<std::uint64_t> target;
                    if (!script_reference(memory, *value, seed, target, failure)) {
                        return false;
                    }
                    if (target) {
                        values.push_back({std::format("{}[property=0x{:016x}].value", owner, property),
                            115,
                            *target,
                            value->tag_slot,
                            std::format(
                                "native-3159d60;tag={};seed=0x{:016x};conditional customization profile reference",
                                value->tag,
                                seed),
                            {}});
                    }
                    if (value->tag != script.projection.list_tag) {
                        continue;
                    }
                    const auto row_property = property == UINT64_C(0x0f86028eb2247509) ? UINT64_C(0xb79831bfd2f012cd)
                                                                                       : UINT64_C(0xabd6bc6c9254122b);
                    const auto row_seed = property == UINT64_C(0x0f86028eb2247509) ? UINT64_C(0x5401bb5448ac823c)
                                                                                   : UINT64_C(0x0e59bd054b26763a);
                    std::vector<ScriptValue> rows;
                    if (!script_array(memory, *value, rows, failure)) {
                        return false;
                    }
                    for (std::size_t index = 0; index < rows.size(); ++index) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        std::optional<std::size_t> object;
                        if (rows[index].tag != script.projection.object_entry_tag) {
                            continue;
                        }
                        if (!memory.resolve(rows[index].payload, script.object.wire.size, object, failure)) {
                            return false;
                        }
                        std::optional<ScriptValue> row_value;
                        if (!object || !script_property(memory, *object, row_property, row_value, failure)) {
                            if (!object) {
                                continue;
                            }
                            return false;
                        }
                        std::optional<std::string> text;
                        if (row_value && !script_text(memory, *row_value, text, failure)) {
                            return false;
                        }
                        if (text && !text->empty()) {
                            values.push_back({std::format("{}[property=0x{:016x}].array[{}].property=0x{:016x}",
                                                  owner,
                                                  property,
                                                  index,
                                                  row_property),
                                115,
                                script_reference_key(*text, row_seed),
                                row_value->tag_slot,
                                std::format(
                                    "native-77a71c0;original array order;seed=0x{:016x};declaration only", row_seed),
                                {}});
                        }
                    }
                }
                std::optional<ScriptValue> fallback;
                if (!script_property(memory, header + data, UINT64_C(0x7cec32e721dd472d), fallback, failure)) {
                    return false;
                }
                std::optional<std::string> fallback_text;
                if (fallback && !script_text(memory, *fallback, fallback_text, failure)) {
                    return false;
                }
                if (fallback_text) {
                    values.push_back({owner + "[property=0x7cec32e721dd472d].value",
                        115,
                        script_reference_key(*fallback_text, UINT64_C(0x5401bb5448ac823c)),
                        fallback->tag_slot,
                        "native-5013210;fallback after no matching body record;not a selected skin match",
                        {}});
                }
                for (const auto property : {UINT64_C(0x9de543933e6e703a),
                         UINT64_C(0xa0f7f44c3f15492a),
                         UINT64_C(0x52f76c4f557328d2),
                         UINT64_C(0x650adf6751b17b69)}) {
                    std::optional<ScriptValue> model;
                    std::optional<std::string> model_text;
                    if (!script_property(memory, header + data, property, model, failure) ||
                        (model && !script_text(memory, *model, model_text, failure))) {
                        return false;
                    }
                    if (!model_text || model_text->empty()) {
                        continue;
                    }
                    std::uint64_t model_key;
                    if (!script_model_key(*model_text, model_key, failure)) {
                        return false;
                    }
                    values.push_back({std::format("{}[property=0x{:016x}].value", owner, property),
                        9,
                        model_key,
                        model->tag_slot,
                        property == UINT64_C(0x52f76c4f557328d2) || property == UINT64_C(0x650adf6751b17b69)
                            ? "native-77a7770/77a8130;package default model declaration;runtime modelType not selected"
                            : "native-77a7770/77a8130;package primary model declaration;runtime modelType not selected",
                        {}});
                }
                return true;
            }
            bool attachment(std::size_t header) {
                using native::serialization::StructuredAction;
                const auto &layout = *memory.root_layout(60).structured;
                const auto reference_array = [&](std::string_view member, std::string_view label) {
                    const auto &field = *layout.child(member);
                    return configured_array(header, field, std::format("Attachment+0x{:x}.{}", field.offset, label));
                };
                const auto inline_references = [&](std::string_view member) {
                    const auto &field = *layout.child(member);
                    return configured_inline_assets(
                        header, field, std::format("Attachment+0x{:x}.{}", field.offset, member));
                };
                if (!reference_array("blueprints", "blueprints") || !inline_references("models") ||
                    !reference_array("world_models", "models") || !reference_array("view_models", "models") ||
                    !inline_references("attachments")) {
                    return false;
                }
                for (const auto name :
                    {"field_118", "sounds", "field_310", "attachments_320", "field_978", "field_a20"}) {
                    const auto &field = *layout.child(name);
                    const auto label = std::format("Attachment+0x{:x}", field.offset);
                    if (field.action == StructuredAction::asset) {
                        if (!add(header + field.offset, field.kind, label + "[0]")) {
                            return false;
                        }
                    } else if (!configured_inline_assets(header, field, label)) {
                        return false;
                    }
                }
                if (!reference_array("reticles_a", "reticles") || !reference_array("reticles_b", "reticles")) {
                    return false;
                }
                for (const auto name : {"field_2e0",
                         "field_338",
                         "field_378",
                         "field_390",
                         "field_490",
                         "field_498",
                         "field_4a8",
                         "field_4b0",
                         "field_4c0",
                         "field_4c8",
                         "field_550",
                         "field_558"}) {
                    const auto &field = *layout.child(name);
                    std::optional<std::size_t> target;
                    if (!memory.resolve(header + field.offset, field.element->layout.size, target, failure) ||
                        (target &&
                            !declared_assets(
                                *target, *field.element, std::format("Attachment+0x{:x}.block", field.offset)))) {
                        return false;
                    }
                }
                const auto &rows = *layout.child("material_rows");
                if (!material_rows(
                        header + rows.offset, *rows.fixed_count, std::format("Attachment+0x{:x}.rows", rows.offset))) {
                    return false;
                }
                const auto &parameters = *layout.child("field_390");
                const auto &image = *parameters.element->child("images");
                std::optional<std::size_t> descriptors;
                if (!memory.resolve(
                        header + parameters.offset, parameters.element->layout.size, descriptors, failure) ||
                    (descriptors &&
                        !images(*descriptors + image.offset,
                            std::format("Attachment+0x{:x}.block+0x{:x}.images", parameters.offset, image.offset)))) {
                    return false;
                }
                const auto &pairs = *layout.child("material_pairs");
                const auto &pair = *pairs.element->child("pair");
                for (std::size_t index = 0; index < *pairs.fixed_count; ++index) {
                    const auto offset = pairs.offset + index * pairs.stride + pair.offset;
                    std::optional<std::size_t> target;
                    if (!memory.resolve(header + offset, pair.element->layout.size, target, failure) ||
                        (target &&
                            !declared_assets(*target, *pair.element, std::format("Attachment+0x{:x}.block", offset)))) {
                        return false;
                    }
                }
                const auto &groups = *layout.child("attachment_groups");
                const auto &inline_groups = *groups.element->child("groups");
                const auto &group_array = *inline_groups.element->child("attachments");
                std::optional<std::size_t> grouping;
                if (!memory.resolve(header + groups.offset, groups.element->layout.size, grouping, failure)) {
                    return false;
                }
                for (std::size_t category = 0; grouping && category < *inline_groups.fixed_count; ++category) {
                    if (!configured_array(*grouping + inline_groups.offset + category * inline_groups.stride,
                            group_array,
                            std::format("Attachment+0x{:x}.block[{}]", groups.offset, category))) {
                        return false;
                    }
                }
                return true;
            }
            bool suit(std::size_t header) {
                using native::serialization::StructuredAction;
                const auto &record = *memory.root_layout(86).structured;
                if (!native::animation_references(memory, header, 86, values, failure, stop)) {
                    return false;
                }
                for (const auto &field : record.fields) {
                    if (field.name == "animation_packages" || field.name == "spaced_effects" ||
                        field.name == "spaced_effect_final") {
                        continue;
                    }
                    const auto label = std::format("Suit+0x{:x}", field.offset);
                    if (field.action == StructuredAction::asset &&
                        !add(header + field.offset, field.kind, label + "[0]")) {
                        return false;
                    }
                    if (field.action == StructuredAction::inline_array &&
                        !configured_inline_assets(header, field, label)) {
                        return false;
                    }
                }
                const auto &spaced = *record.child("spaced_effects");
                const auto &last = *record.child("spaced_effect_final");
                const auto label = std::format("Suit+0x{:x}", spaced.offset);
                if (!configured_inline_assets(header, spaced, label) ||
                    !add(header + last.offset, last.kind, std::format("{}[{}]", label, *spaced.fixed_count))) {
                    return false;
                }
                for (const auto &group : record.fields) {
                    if (group.action != StructuredAction::embedded) {
                        continue;
                    }
                    for (const auto &field : group.element->fields) {
                        const auto offset = group.offset + field.offset;
                        const auto label = std::format("Suit+0x{:x}", offset);
                        if (field.action == StructuredAction::asset &&
                            !add(header + offset, field.kind, label + "[0]")) {
                            return false;
                        }
                        if (field.action == StructuredAction::inline_array &&
                            !configured_inline_assets(header + group.offset, field, label)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool array(std::size_t header,
                std::size_t count_offset,
                std::size_t width,
                std::size_t pointer_offset,
                std::uint32_t kind,
                std::string_view field) {
                std::optional<std::size_t> data;
                std::size_t count;
                return rows(header, count_offset, width, pointer_offset, 8, data, count) &&
                    (!data || fixed(*data, count, kind, field));
            }

            /** @brief 从冻结的单引用行声明投影原数组顺序及 typed 目标。 */
            bool configured_array(
                std::size_t header, const native::serialization::StructuredField &field, std::string_view label) {
                std::optional<std::size_t> data;
                std::size_t count;
                if (field.fixed_count) {
                    count = *field.fixed_count;
                    if (!memory.resolve(header + field.offset, count * field.stride, data, failure)) {
                        return false;
                    }
                } else if (!rows(header,
                               field.count_offset,
                               field.count_width,
                               field.offset,
                               field.stride,
                               data,
                               count)) {
                    return false;
                }
                const auto &slot = field.element->fields.front();
                for (std::size_t index = 0; data && index < count; ++index) {
                    if (!add(*data + index * field.stride + slot.offset,
                            slot.kind,
                            std::format("{}[{}]", label, index))) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 依声明的内嵌行顺序投影 typed 槽，并保留每个槽的原始索引。 */
            bool configured_inline_assets(
                std::size_t header, const native::serialization::StructuredField &field, std::string_view label) {
                for (std::size_t index = 0; index < *field.fixed_count; ++index) {
                    for (const auto &slot : field.element->fields) {
                        if (slot.action != native::serialization::StructuredAction::asset) {
                            continue;
                        }
                        auto path = std::format("{}[{}]", label, index);
                        if (field.element->fields.size() > 1) {
                            path += "." + slot.name;
                        }
                        if (!add(header + field.offset + index * field.stride + slot.offset,
                                slot.kind,
                                std::move(path))) {
                            return false;
                        }
                    }
                }
                return true;
            }

            bool weapon_blueprint(std::size_t header) {
                const auto &record = *memory.root_layout(163).structured;
                const auto &model = *record.child("model");
                if (!add(header + model.offset, model.kind, std::format("WeaponBlueprint+0x{:x}", model.offset))) {
                    return false;
                }
                for (const auto name : {"attachments", "attachment_blueprints", "images"}) {
                    const auto &array = *record.child(name);
                    if (!configured_inline_assets(
                            header, array, std::format("WeaponBlueprint+0x{:x}.{}", array.offset, name))) {
                        return false;
                    }
                }
                const auto &camo = *record.child("camo");
                const auto script = record.layout.at("data_descriptor");
                return add(header + camo.offset, camo.kind, std::format("WeaponBlueprint+0x{:x}.camo", camo.offset)) &&
                    script_animations(header + script, std::format("WeaponBlueprint+0x{:x}", script));
            }

            bool attachment_blueprint(std::size_t header) {
                using native::serialization::StructuredAction;
                const auto &record = *memory.root_layout(164).structured;
                const auto model_base = record.layout.at("world_model");
                std::size_t model_index = 0;
                for (const auto &field : record.fields) {
                    if (field.name == "world_model" || field.name == "field_18" || field.name == "field_20" ||
                        field.name == "view_model") {
                        if (!add(header + field.offset,
                                field.kind,
                                std::format("AttachmentBlueprint+0x{:x}.models[{}]", model_base, model_index++))) {
                            return false;
                        }
                        continue;
                    }
                    const auto label = std::format("AttachmentBlueprint+0x{:x}", field.offset);
                    if (field.action == StructuredAction::asset &&
                        !add(header + field.offset, field.kind, label + "[0]")) {
                        return false;
                    }
                    if (field.action == StructuredAction::inline_array &&
                        !configured_inline_assets(header, field, label)) {
                        return false;
                    }
                    if (field.action == StructuredAction::script_object &&
                        !script_animations(header + field.offset, label)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03ada0f0/03ae0df0 的角色集合所有权；原并行 u32 值不充当选择权重。 */
            bool ai_type(std::size_t header) {
                const auto &record = *memory.root_layout(65).structured;
                for (const auto &field : record.fields) {
                    if (field.action == native::serialization::StructuredAction::asset &&
                        !add(header + field.offset, field.kind, std::format("AIType+0x{:x}[0]", field.offset))) {
                        return false;
                    }
                }
                const auto script = record.layout.at("data_descriptor");
                if (!script_animations(header + script, std::format("AIType+0x{:x}", script))) {
                    return false;
                }
                const auto &array = *record.child("groups");
                const auto &embedded = *record.child("inline_group");
                const auto &characters = *array.element->child("characters");
                std::optional<std::size_t> groups;
                std::size_t count;
                if (!rows(header, array.count_offset, array.count_width, array.offset, array.stride, groups, count)) {
                    return false;
                }
                for (std::size_t index = 0; groups && index < count; ++index) {
                    if (!configured_array(*groups + index * array.stride,
                            characters,
                            std::format("AIType+0x{:x}.groups[{}]+0x{:x}.characters",
                                array.offset,
                                index,
                                characters.offset))) {
                        return false;
                    }
                }
                return configured_array(header + embedded.offset,
                    characters,
                    std::format("AIType+0x{:x}.group+0x{:x}.characters", embedded.offset, characters.offset));
            }
            bool weapon(std::size_t header) {
                using native::serialization::StructuredAction;
                const auto &root = *memory.root_layout(61).structured;
                const auto label = [](std::string_view owner, std::size_t offset) {
                    return std::format("{}+0x{:02x}", owner, offset);
                };
                const auto &alternative = *root.child("alternative_weapon");
                const auto &variants = *root.child("variants");
                const auto &blueprints = *variants.element->child("blueprints");
                const auto &materials = *root.child("materials");
                const auto &images_field = *root.child("images");
                const auto &image_descriptor = *root.child("image_descriptor");
                if (!add(header + alternative.offset, alternative.kind, label("Weapon", alternative.offset)) ||
                    !configured_array(
                        header + variants.offset, blueprints, label("Weapon", variants.offset + blueprints.offset)) ||
                    !configured_inline_assets(header, materials, label("Weapon", materials.offset)) ||
                    !configured_inline_assets(header, images_field, label("Weapon", images_field.offset)) ||
                    !images(header + image_descriptor.offset, label("Weapon", image_descriptor.offset) + ".images")) {
                    return false;
                }
                const auto &candidate_groups = *root.child("candidate_groups");
                const auto &equipment_groups = *root.child("equipment_groups");
                const auto &material_groups = *root.child("material_groups");
                const auto &candidate_table = *candidate_groups.element->child("attachments");
                const auto &equipment_table = *equipment_groups.element->child("attachments");
                const auto &material_table = *material_groups.element->child("rows");
                for (std::size_t category = 0; category < *candidate_groups.fixed_count; ++category) {
                    if (!configured_array(header + candidate_groups.offset + category * candidate_groups.stride,
                            candidate_table,
                            std::format("{}[{}].candidates", label("Weapon", candidate_groups.offset), category)) ||
                        !configured_array(header + equipment_groups.offset + category * equipment_groups.stride,
                            equipment_table,
                            std::format("{}[{}].candidates", label("Weapon", equipment_groups.offset), category))) {
                        return false;
                    }
                    const auto group = header + material_groups.offset + category * material_groups.stride;
                    std::optional<std::size_t> data;
                    std::size_t count;
                    if (!rows(group,
                            material_table.count_offset,
                            material_table.count_width,
                            material_table.offset,
                            material_table.stride,
                            data,
                            count)) {
                        return false;
                    }
                    for (std::size_t row = 0; data && row < count; ++row) {
                        if (!declared_assets(*data + row * material_table.stride,
                                *material_table.element,
                                std::format("{}[{}][{}]", label("Weapon", material_groups.offset), category, row))) {
                            return false;
                        }
                    }
                }
                const auto &definition_field = *root.child("definition");
                std::optional<std::size_t> definition;
                if (!memory.resolve(
                        header + definition_field.offset, definition_field.element->layout.size, definition, failure)) {
                    return false;
                }
                if (!definition) {
                    return true;
                }
                const auto &layout = *definition_field.element;
                const auto single = [&](std::string_view name) {
                    const auto &field = *layout.child(name);
                    return add(*definition + field.offset, field.kind, label("WeaponDef", field.offset));
                };
                const auto inlined = [&](std::string_view name, std::string_view role) {
                    const auto &field = *layout.child(name);
                    return configured_inline_assets(
                        *definition, field, std::format("{}.{}", label("WeaponDef", field.offset), role));
                };
                if (!inlined("base_models", "models") || !inlined("other_models", "models") ||
                    !inlined("animation_packages", "animation_packages") || !inlined("animations", "animations") ||
                    !inlined("models_590", "models") || !single("field_9a0") || !single("field_c40") ||
                    !single("field_1b28") || !inlined("gestures", "gestures") || !single("field_2c30") ||
                    !inlined("gestures_2d28", "gestures") || !inlined("gestures_2d40", "gestures") ||
                    !inlined("gestures_2d60", "gestures") || !inlined("gestures_2d78", "gestures") ||
                    !single("field_2e08") || !single("field_4040")) {
                    return false;
                }
                for (const auto *reference : layout.direct_references) {
                    const auto &field = *reference;
                    if (field.action == StructuredAction::embedded) {
                        if (!declared_assets(*definition + field.offset, *field.element, "WeaponDef", field.offset)) {
                            return false;
                        }
                    } else if (field.action == StructuredAction::asset) {
                        if (!add(*definition + field.offset, field.kind, label("WeaponDef", field.offset) + "[0]")) {
                            return false;
                        }
                    } else if (!configured_inline_assets(*definition, field, label("WeaponDef", field.offset))) {
                        return false;
                    }
                }
                const auto &effect_rows = *layout.child("field_378");
                const auto &effect_slot = effect_rows.element->fields.front();
                const auto &material_rows_field = *layout.child("material_rows");
                if (!configured_array(*definition,
                        effect_rows,
                        std::format("{}.rows+0x{:x}", label("WeaponDef", effect_rows.offset), effect_slot.offset)) ||
                    !material_rows(*definition + material_rows_field.offset,
                        *material_rows_field.fixed_count,
                        label("WeaponDef", material_rows_field.offset) + ".rows")) {
                    return false;
                }
                for (const auto name : {"sound_overrides", "effect_overrides"}) {
                    const auto &field = *layout.child(name);
                    std::optional<std::size_t> overrides;
                    std::size_t count;
                    if (!rows(*definition,
                            field.count_offset,
                            field.count_width,
                            field.offset,
                            field.stride,
                            overrides,
                            count)) {
                        return false;
                    }
                    for (std::size_t row = 0; overrides && row < count; ++row) {
                        if (!declared_assets(*overrides + row * field.stride,
                                *field.element,
                                std::format("{}.overrides[{}]", label("WeaponDef", field.offset), row))) {
                            return false;
                        }
                    }
                }
                const auto &pairs = *layout.child("material_pairs");
                const auto &pair_fields = *pairs.element->child("materials");
                for (std::size_t index = 0; index < *pairs.fixed_count; ++index) {
                    if (!configured_inline_assets(*definition + pairs.offset + index * pairs.stride,
                            pair_fields,
                            std::format("{}[{}]", label("WeaponDef", pairs.offset), index))) {
                        return false;
                    }
                }
                const auto &pointers = *layout.child("material_pointers");
                const auto &material_pointer = *pointers.element->child("row");
                std::optional<std::size_t> material_pointers;
                std::size_t material_count;
                if (!rows(*definition,
                        pointers.count_offset,
                        pointers.count_width,
                        pointers.offset,
                        pointers.stride,
                        material_pointers,
                        material_count)) {
                    return false;
                }
                for (std::size_t index = 0; material_pointers && index < material_count; ++index) {
                    if (!material_rows(*material_pointers + index * pointers.stride + material_pointer.offset,
                            *material_pointer.fixed_count,
                            std::format("{}[{}]", label("WeaponDef", pointers.offset), index))) {
                        return false;
                    }
                }
                const auto &animation_overrides = *layout.child("animation_overrides");
                const auto &packages = *animation_overrides.element->child("packages");
                native::ByteSpan count_bytes;
                std::uint32_t count;
                std::optional<std::size_t> override_rows;
                if (!memory.bytes(*definition + animation_overrides.count_offset,
                        animation_overrides.count_width,
                        count_bytes,
                        failure) ||
                    !native::u32(count_bytes, 0, count, failure) ||
                    !memory.resolve(*definition + animation_overrides.offset,
                        std::size_t(count) * animation_overrides.stride,
                        override_rows,
                        failure)) {
                    return false;
                }
                if (count > 100000) {
                    failure = {"resource_limit", "FF24 weapon package override count exceeds 100000"};
                    return false;
                }
                if (count && !override_rows) {
                    failure = {"invalid_content", "FF24 weapon package override table is absent"};
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    if (!configured_inline_assets(*override_rows + index * animation_overrides.stride,
                            packages,
                            std::format(
                                "{}.overrides[{}].packages", label("WeaponDef", animation_overrides.offset), index))) {
                        return false;
                    }
                }
                const auto &groups = *layout.child("package_groups");
                const auto &group = *groups.element->child("pair");
                const auto &group_packages = *group.element->child("packages");
                for (std::size_t index = 0; index < *groups.fixed_count; ++index) {
                    if (!configured_inline_assets(*definition + groups.offset + index * groups.stride + group.offset,
                            group_packages,
                            std::format("{}[{}].packages", label("WeaponDef", groups.offset), index))) {
                        return false;
                    }
                }
                const auto &last_group = *layout.child("last_package_group");
                return configured_inline_assets(*definition + last_group.offset,
                    *last_group.element->child("packages"),
                    std::format("{}[{}].packages", label("WeaponDef", groups.offset), *groups.fixed_count));
            }
            /** @brief 0670cf60 的实际 Member40 条件：bit1 才以 keyB 查 kind116，保留未执行门。 */
            bool animset_members(std::size_t header) {
                const auto &layout = *memory.root_layout(100).structured;
                const auto &state_table = *layout.child("states");
                const auto &alias_table = *state_table.element->child("aliases");
                const auto &member_table = *alias_table.element->child("members");
                const auto &member_layout = *member_table.element;
                const auto flags_offset = member_layout.layout.at("flags");
                const auto first_key_offset = member_layout.layout.at("key_a");
                const auto second_key_offset = member_layout.layout.at("key_b");
                const auto mask = member_layout.constants.find("blend_space_mask")->second;
                const auto target_kind =
                    static_cast<std::uint32_t>(member_layout.constants.find("blend_space_kind")->second);
                native::ByteSpan root;
                std::uint32_t mode;
                std::optional<std::size_t> states;
                std::size_t state_count;
                if (!memory.bytes(header, layout.layout.size, root, failure) ||
                    !native::u32(root, layout.root_selector->offset, mode, failure) ||
                    !rows(header,
                        state_table.count_offset,
                        state_table.count_width,
                        state_table.offset,
                        state_table.stride,
                        states,
                        state_count)) {
                    return false;
                }
                for (std::size_t state = 0; states && state < state_count; ++state) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::optional<std::size_t> aliases;
                    std::size_t alias_count;
                    if (!rows(*states + state * state_table.stride,
                            alias_table.count_offset,
                            alias_table.count_width,
                            alias_table.offset,
                            alias_table.stride,
                            aliases,
                            alias_count)) {
                        return false;
                    }
                    for (std::size_t alias = 0; aliases && alias < alias_count; ++alias) {
                        std::optional<std::size_t> members;
                        std::size_t member_count;
                        if (!rows(*aliases + alias * alias_table.stride,
                                member_table.count_offset,
                                member_table.count_width,
                                member_table.offset,
                                member_table.stride,
                                members,
                                member_count)) {
                            return false;
                        }
                        for (std::size_t member = 0; members && member < member_count; ++member) {
                            const auto at = *members + member * member_table.stride;
                            native::ByteSpan row;
                            if (!memory.bytes(at, member_table.stride, row, failure)) {
                                return false;
                            }
                            const auto flags = row[flags_offset];
                            if ((flags & mask) == 0) {
                                continue;
                            }
                            std::uint64_t key_a;
                            if (!native::u64(row, first_key_offset, key_a, failure) ||
                                !raw_key(at + second_key_offset,
                                    target_kind,
                                    std::format("header+{}[{}]+{}[{}]+{}[{}].keyB+{}",
                                        state_table.offset,
                                        state,
                                        alias_table.offset,
                                        alias,
                                        member_table.offset,
                                        member,
                                        second_key_offset),
                                    std::format(
                                        "native-670cf60:Member+{}.bit{}!=0;original_flags=0x{:02x};root_mode={};keyA=0x{:016x};original source declaration;runtime alias/source override and tree registration not evaluated",
                                        flags_offset,
                                        std::countr_zero(mask),
                                        flags,
                                        mode,
                                        key_a))) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            }
            bool configuration(std::size_t header, std::uint32_t kind) {
                switch (kind) {
                case 60:
                    return attachment(header);
                case 61:
                    return weapon(header);
                case 65:
                    return ai_type(header);
                case 66:
                    return true;
                case 86:
                    return suit(header);
                case 100:
                    return native::animation_references(memory, header, kind, values, failure, stop) &&
                        animset_members(header);
                case 115: {
                    const auto offset = memory.script_layouts().root.at("data_descriptor");
                    return customization_profile(header) &&
                        script_animations(header + offset, std::format("ScriptBundle+0x{:x}", offset));
                }
                case 163:
                    return weapon_blueprint(header);
                case 164:
                    return attachment_blueprint(header);
                case 220: {
                    const auto &operators = *memory.root_layout(kind).structured->child("field_20");
                    return configured_array(
                        header, operators, std::format("OperatorList+0x{:x}.operators", operators.offset));
                }
                case 221: {
                    const auto &actor = *memory.root_layout(kind).structured;
                    const auto &skins = *actor.child("skins");
                    const auto &image_0 = *actor.child("image_0");
                    const auto &image_1 = *actor.child("image_1");
                    const auto script = actor.layout.at("data_descriptor");
                    const auto image_label = std::format("Operator+0x{:x}.images", image_0.offset);
                    return configured_array(header, skins, std::format("Operator+0x{:x}.skins", skins.offset)) &&
                        add(header + image_0.offset, image_0.kind, image_label + "[0]") &&
                        add(header + image_1.offset, image_1.kind, image_label + "[1]") &&
                        script_animations(header + script, std::format("Operator+0x{:x}", script));
                }
                case 222: {
                    const auto &skin = *memory.root_layout(kind).structured;
                    const auto head = skin.layout.at("head_model_key");
                    const auto body = skin.layout.at("body_model_key");
                    const auto &image = *skin.child("image");
                    const auto script = skin.layout.at("data_descriptor");
                    const auto script_label = std::format("OperatorSkin+0x{:x}", script);
                    return raw_key(header + head,
                               9,
                               std::format("OperatorSkin+0x{:x}.head", head),
                               "native stable head model key;not a pointer or local ownership;all frozen definitions retained") &&
                        raw_key(header + body,
                            9,
                            std::format("OperatorSkin+0x{:x}.body", body),
                            "native stable body model key;not a pointer or local ownership;all frozen definitions retained") &&
                        skin_models(header + script, script_label) &&
                        add(header + image.offset,
                            image.kind,
                            std::format("OperatorSkin+0x{:x}.image", image.offset)) &&
                        script_animations(header + script, script_label);
                }
                default:
                    return native::animation_references(memory, header, kind, values, failure, stop);
                }
            }
        };
    }
    bool configuration_scriptstrings(const native::serialization::Memory &memory,
        std::size_t header,
        std::uint32_t kind,
        std::vector<ConfigurationScriptString> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        References references{memory, {}, failure, stop};
        if (!references.script_tokens(header, kind)) {
            return false;
        }
        output = std::move(references.tokens);
        return true;
    }
    bool configuration_fields(const native::serialization::Memory &memory,
        std::size_t header,
        std::uint32_t kind,
        std::vector<native::AnimationReference> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        References references{memory, {}, failure, stop};
        if (!references.configuration(header, kind)) {
            return false;
        }
        output = std::move(references.values);
        return true;
    }
    bool configuration_references_available(const asset::AssetRef &ref) {
        Occurrence occurrence;
        diagnostics::Failure failure;
        if (!catalog_detail::occurrence(ref, occurrence, failure)) {
            return false;
        }
        switch (occurrence.kind) {
        case 56:
        case 57:
        case 58:
        case 60:
        case 61:
        case 65:
        case 66:
        case 86:
        case 87:
        case 92:
        case 100:
        case 106:
        case 115:
        case 116:
        case 163:
        case 164:
        case 220:
        case 221:
        case 222:
        case 225:
            return true;
        default:
            return false;
        }
    }
    bool configuration_record_available(const asset::AssetRef &ref) {
        Occurrence selected;
        diagnostics::Failure failure;
        return occurrence(ref, selected, failure) &&
            (selected.kind == 193 ||
                (!(selected.key >> 63) && (selected.kind == 66 || data_record_type(selected.kind))));
    }
    bool configuration_record(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &game,
        const asset::AssetRef &ref,
        asset::SourceRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        bool include_body) {
        Occurrence selected;
        if (!occurrence(ref, selected, failure)) {
            return false;
        }
        if (selected.kind != 66 && !data_record_type(selected.kind)) {
            failure = {"unsupported_asset", "FF24 asset type has no record reader"};
            return false;
        }
        if ((selected.key >> 63) && selected.kind != 193) {
            failure = {"configuration_reference_only", "FF24 reference-only header has no local data definition"};
            return false;
        }
        compression::Oodle decoder;
        std::shared_ptr<const LoadedSource> source;
        if (!compression::Oodle::open(decoder, failure, stop) ||
            !load_records(cpu_cache,
                game,
                ref,
                decoder,
                source,
                failure,
                stop,
                selected.kind == 66 ? std::nullopt : std::optional{selected.ordinal})) {
            return false;
        }
        const auto publish = [&](asset::SourceRecord result) {
            if (include_body) {
                std::size_t header;
                diagnostics::Failure issue;
                result.body = source->records.body_view(
                    source->header(ref, header, issue) ? std::optional{header} : std::nullopt);
            }
            output = std::move(result);
            return true;
        };
        asset::SourceRecord result;
        if (selected.kind == 66) {
            return character_script_record(*source, ref, result, failure, stop) && publish(std::move(result));
        }
        if (selected.kind != 3 || !references) {
            return data_record(*source, ref, selected, result, failure, stop, references) && publish(std::move(result));
        }
        Dependencies dependencies(cpu_cache, game, references, decoder, stop);
        ResolvedRecord library;
        native::physics_library::Library reflection;
        diagnostics::Failure reflection_failure;
        const bool resolved =
            dependencies.resolve(0, native::physics_asset::reflection_key, library, reflection_failure) &&
            native::physics_library::read_record(
                library.source->records, library.header, reflection, reflection_failure, stop);
        if (!resolved && reflection_failure.kind == diagnostics::FailureKind::cancelled) {
            failure = std::move(reflection_failure);
            return false;
        }
        if (!data_record(*source, ref, selected, result, failure, stop, references, resolved ? &reflection : nullptr)) {
            return false;
        }
        if (!resolved) {
            result.record.diagnostics.push_back({reflection_failure.code, reflection_failure.message});
        } else {
            auto lease = std::make_shared<ContentLease>();
            lease->sources.push_back(result.lease);
            for (const auto &[id, observation] : dependencies.observations()) {
                if (!source_components(result, observation.receipt, failure)) {
                    return false;
                }
                result.dependencies.push_back(observation.ref);
                lease->sources.push_back(observation.receipt.lease);
            }
            result.lease = std::move(lease);
        }
        return publish(std::move(result));
    }
    bool character_script_record(const LoadedSource &source,
        const asset::AssetRef &ref,
        asset::SourceRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Occurrence selected;
        std::size_t header;
        if (!occurrence(ref, selected, failure)) {
            return false;
        }
        if (selected.kind != 66 || selected.key >> 63) {
            failure = {"unsupported_character_record", "Character script fields require a real Character66 definition"};
            return false;
        }
        if (!source.header(ref, header, failure)) {
            return false;
        }
        native::ByteSpan bytes;
        std::vector<ConfigurationScriptString> tokens;
        if (!source.records.bytes(header, 88, bytes, failure) ||
            !configuration_scriptstrings(source.records, header, 66, tokens, failure, stop)) {
            return false;
        }
        asset::SourceRecord result;
        static_cast<asset::SourceReceipt &>(result) = source.receipt;
        result.asset = ref;
        if (const auto &range = source.records.selected_body_range; range && range->ordinal == selected.ordinal) {
            result.data_body_range = asset::DataBodyRange{range->begin, range->end, true};
        }
        auto &record = result.record;
        record.logical_key = std::format("{:016x}", selected.key);
        record.native_key = record.logical_key;
        record.type_name = "character";
        record.pool_enum = 66;
        record.record_size = 88;
        record.domain = "native:24:asset";
        record.bytes.assign(bytes.begin(), bytes.end());
        record.fields.push_back({0, 8, "native_key", record.logical_key});
        record.fields.push_back({11,
            1,
            "native-82d5fd0:character filter byte; compared to explicit caller input",
            std::format("0x{:02x}", bytes[11])});
        for (const auto &token : tokens) {
            if (!token.table_index_valid) {
                failure = {"invalid_scriptstring_index",
                    std::format("Character66 {} source table index {} exceeds {} entries",
                        token.field,
                        token.index,
                        source.records.scriptstrings.size())};
                return false;
            }
            const auto offset = static_cast<std::uint32_t>(token.slot - header);
            const auto relation = std::format("native-6aa83c0;consumer_order={};script_property=0x{:016x};{}",
                *token.consumer_ordinal,
                *token.consumer_property,
                token.consumer_condition);
            record.fields.push_back({offset,
                4,
                std::format("ScriptString;source_index=0x{:08x};source_text_present={};{}",
                    token.index,
                    token.text.has_value(),
                    relation),
                token.text.value_or("")});
            record.dependencies.push_back({offset,
                "ff24.scriptstring",
                std::format("source_index=0x{:08x};source table namespace;not an asset key", token.index),
                relation});
        }
        std::uint64_t qword;
        if (!native::u64(bytes, 48, qword, failure)) {
            return false;
        }
        record.fields.push_back({48,
            8,
            "native-6aa83c0;consumer_order=5;script_property=0xf3e9ecdecb04bde5;VM value tag9;original qword",
            std::format("0x{:016x}", qword)});
        record.diagnostics.push_back({"bounded_character_record",
            "Original Character66 88B, declared script fields, original alternatives and source-order ScriptString entries; runtime conditions are not evaluated and complete native assets remain native.original exports"});
        std::array<std::uint8_t, 88> wire;
        if (!source.records.original_header(header, wire, failure)) {
            return false;
        }
        using namespace iw_fastfile;
        std::vector<SourceWord> layout{{"registered_asset_key", 0, 8, "u64 LE", true},
            {"filter_byte", 11, 1, "u8"},
            {"script_value_qword", 48, 8, "u64 LE", true}};
        for (const auto &token : tokens) {
            layout.push_back({token.field, token.slot - header, 4, "u32 LE ScriptString index"});
        }
        std::ranges::sort(layout, {}, &SourceWord::offset);
        auto fields = source_words(wire, layout);
        for (const auto &token : tokens) {
            auto &field = native_slot(fields, token.slot - header);
            if (token.text) {
                field.summary = asset::DataSymbol{token.index, {}};
                field.value = *token.text;
            }
        }
        if (const auto position = source.records.header_origins.find(header);
            position != source.records.header_origins.end()) {
            locate_fields(fields, asset::DataPosition{std::nullopt, position->second, true});
        }
        result.data = std::make_shared<const asset::DataValue>(asset::DataValue{std::move(fields)});
        result.data_partial = true;
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!result.lease || !result.lease->verify(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool configuration_references(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &game,
        const asset::AssetRef &root,
        asset::SourceReceipt &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *catalog) {
        if (!catalog || !configuration_references_available(root)) {
            failure = {"unsupported_asset",
                "FF24 native configuration reference discovery requires a supported root and frozen catalog"};
            return false;
        }
        Occurrence occurrence;
        compression::Oodle decoder;
        std::shared_ptr<const LoadedSource> loaded;
        std::size_t header;
        if (!catalog_detail::occurrence(root, occurrence, failure) ||
            !compression::Oodle::open(decoder, failure, stop) ||
            !load_records(cpu_cache, game, root, decoder, loaded, failure, stop) ||
            !loaded->header(root, header, failure)) {
            return false;
        }
        References references{loaded->records, {}, failure, stop};
        if (occurrence.key >> 63) {
            references.values.push_back({"registered_key",
                occurrence.kind,
                occurrence.key,
                header,
                "reference-only root; inspect registered real bodies before interpreting content",
                {}});
        } else if (!references.configuration(header, occurrence.kind) ||
            !references.script_tokens(header, occurrence.kind)) {
            return false;
        }
        asset::SourceReceipt result = loaded->receipt;
        asset::ReferenceDiscovery graph;
        graph.reader = root.reader_revision;
        graph.part = "native_configuration";
        graph.coverage =
            "Native configuration/package declarations, source-order ScriptString slots and explicit ScriptAnim @ prefix overrides; original fields, explicit names and 64-bit asset keys are retained. ScriptString indices belong to the source table, not the asset namespace. Owned typed pointers match the same frozen source and original header position; raw/script keys and placeholder pointers retain all real candidates. Candidate membership is not a runtime action or equipment choice.";
        graph.nodes.push_back(
            {root.asset_id, root.native_key.value_or(root.asset_id), "root", root.type_id, {}, {root.ordinal}, root});
        std::set<std::uint32_t> string_nodes;
        for (const auto &token : references.tokens) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto id =
                std::format("ff24:scriptstring:{}:{}:{}", root.source_id, root.source_generation, token.index);
            if (string_nodes.insert(token.index).second) {
                graph.nodes.push_back({id,
                    token.text.value_or(token.table_index_valid ? "null" : std::format("0x{:08x}", token.index)),
                    "scriptstring",
                    {},
                    !token.table_index_valid
                        ? std::optional<localization::Text>{"Original ScriptString index exceeds the source table"}
                        : std::nullopt,
                    {},
                    {}});
            }
            const auto consumer = token.consumer_property
                ? std::format(";script_property=0x{:016x};consumer_order={};{}",
                      *token.consumer_property,
                      *token.consumer_ordinal,
                      token.consumer_condition)
                : std::string{};
            graph.edges.push_back({root.asset_id,
                id,
                token.field,
                std::format(
                    "scriptstring;original_index=0x{:08x};source_table_index_valid={};source_text_available={};source table namespace;not an asset key{}",
                    token.index,
                    token.table_index_valid,
                    token.text.has_value(),
                    consumer)});
            if (graph.nodes.size() > 100000 || graph.edges.size() > 200000) {
                failure = {"resource_limit", "FF24 configuration scriptstring graph exceeds node or edge limits"};
                return false;
            }
        }
        ReferenceCandidates index(*loaded, root, *catalog, stop);
        std::set<std::string> nodes{root.asset_id};
        if (references.values.size() > 200000) {
            failure = {"resource_limit", "FF24 configuration has more than 200000 declared reference slots"};
            return false;
        }
        for (const auto &reference : references.values) {
            std::vector<const catalog::CatalogEntry *> candidates;
            const auto owned_header =
                reference.typed_pointer ? std::optional<std::size_t>{reference.header} : std::nullopt;
            if (!index.find(reference.kind, reference.key, owned_header, candidates, failure)) {
                return false;
            }
            const bool owned = reference.typed_pointer && !(reference.key >> 63);
            const auto resolution = candidates.empty()
                ? (owned ? "owned-local-unregistered" : "missing_dependency")
                : (owned ? "owned" : (candidates.size() > 1 ? "ambiguous_dependency" : "reference-only"));
            const auto native_reference =
                std::format("typed{};asset_key=0x{:016x};resolution={};candidate_count={};declaration={}{}",
                    reference.kind,
                    reference.key,
                    resolution,
                    candidates.size(),
                    reference.typed_pointer ? "typed-pointer" : "original-key",
                    reference.condition.empty() ? "" : ";condition=" + reference.condition);
            if (candidates.empty()) {
                const auto id = std::format("ff24:{}:{}:{}", reference.kind, root.asset_id, reference.field);
                if (nodes.insert(id).second) {
                    graph.nodes.push_back({id,
                        std::format("0x{:016x}", reference.key),
                        std::string(types[reference.kind].name),
                        std::format("native:24:{:08x}", reference.kind),
                        owned ? "Owned source record is not registered at its original header position"
                              : "No registered real body matches this declared native key",
                        {},
                        {}});
                }
                graph.edges.push_back({root.asset_id, id, reference.field, native_reference});
            } else {
                for (const auto *candidate : candidates) {
                    const auto &ref = candidate->ref;
                    if (nodes.insert(ref.asset_id).second) {
                        graph.nodes.push_back({ref.asset_id,
                            candidate->name,
                            std::string(types[reference.kind].name),
                            ref.type_id,
                            !owned && candidates.size() > 1
                                ? std::optional<
                                      localization::Text>{"Multiple real sources retained; no source is selected"}
                                : std::nullopt,
                            {ref.ordinal},
                            ref});
                        result.dependencies.push_back(ref);
                    }
                    graph.edges.push_back({root.asset_id, ref.asset_id, reference.field, native_reference});
                }
            }
            if (graph.nodes.size() > 100000 || graph.edges.size() > 200000) {
                failure = {"resource_limit", "FF24 configuration reference discovery exceeds node or edge limits"};
                return false;
            }
        }
        std::ranges::sort(graph.edges);
        graph.edges.erase(std::unique(graph.edges.begin(), graph.edges.end()), graph.edges.end());
        if (!result.lease || !result.lease->verify(failure)) {
            return false;
        }
        result.reference_discovery = std::move(graph);
        output = std::move(result);
        return true;
    }
}
