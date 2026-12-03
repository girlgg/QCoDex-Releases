#include "configuration.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "types.hpp"
#include "../native/animation_references.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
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
    bool script_property(const native::serialization::Memory &memory,
        std::size_t object,
        std::uint64_t property,
        std::optional<ScriptValue> &output,
        diagnostics::Failure &failure) {
        native::ByteSpan raw;
        std::uint32_t count;
        if (!memory.bytes(object, 32, raw, failure) || !native::u32(raw, 0, count, failure)) {
            return false;
        }
        std::optional<std::size_t> keys, values;
        if (!memory.resolve(object + 8, std::size_t(count) * 8, keys, failure) ||
            !memory.resolve(object + 24, std::size_t(count) * 16, values, failure)) {
            return false;
        }
        if (count && (!keys || !values)) {
            failure = {"invalid_content", "FF24 ScriptObject has nonempty properties without key/value storage"};
            return false;
        }
        std::optional<ScriptValue> result;
        std::size_t first = 0, last = count;
        while (first < last) {
            const auto middle = (first + last) / 2;
            std::uint64_t key;
            if (!memory.bytes(*keys + middle * 8, 8, raw, failure) || !native::u64(raw, 0, key, failure)) {
                return false;
            }
            if (key == property) {
                const auto value = *values + middle * 16;
                if (!memory.bytes(value, 16, raw, failure)) {
                    return false;
                }
                result = ScriptValue{raw[0], value + 8};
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
        std::optional<std::string> result;
        if (value.tag == 5) {
            std::optional<std::size_t> descriptor, text;
            if (!memory.resolve(value.payload, 16, descriptor, failure) ||
                (descriptor && !memory.resolve(*descriptor, 1, text, failure))) {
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
        std::vector<ScriptValue> result;
        if (value.tag == 8) {
            std::optional<std::size_t> descriptor, rows;
            if (!memory.resolve(value.payload, 24, descriptor, failure)) {
                return false;
            }
            if (descriptor) {
                native::ByteSpan raw;
                std::uint32_t count;
                if (!memory.bytes(*descriptor, 4, raw, failure) || !native::u32(raw, 0, count, failure) ||
                    !memory.resolve(*descriptor + 8, std::size_t(count) * 16, rows, failure)) {
                    return false;
                }
                if (count && !rows) {
                    failure = {"invalid_content", "FF24 ScriptArray has values without storage"};
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = *rows + index * 16;
                    if (!memory.bytes(row, 16, raw, failure)) {
                        return false;
                    }
                    result.push_back({raw[0], row + 8});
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
        if (value.tag == 15) {
            native::ByteSpan raw;
            std::uint64_t key;
            if (!memory.bytes(value.payload, 8, raw, failure) || !native::u64(raw, 0, key, failure)) {
                return false;
            }
            result = key;
        } else if (value.tag == 5) {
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
            bool script_string_array(
                std::size_t slot, std::size_t count, std::size_t stride, const std::string &field) {
                std::optional<std::size_t> array;
                if (!memory.resolve(slot, count * stride, array, failure)) {
                    return false;
                }
                for (std::size_t index = 0; array && index < count; ++index) {
                    if (!script_string(*array + index * stride, std::format("{}[{}]", field, index))) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 03adcbf0/03add280/03add0c0 的实际 ScriptString 调用，不解释状态运行条件。 */
            bool class_tokens(std::size_t header) {
                native::ByteSpan root;
                if (!memory.bytes(header, 80, root, failure) || !script_string(header + 20, "AnimClass+0x14")) {
                    return false;
                }
                const auto count_a = std::size_t(root[24]) | std::size_t(root[25]) << 8;
                const auto count_b = std::size_t(root[26]) | std::size_t(root[27]) << 8;
                for (const auto offset : {32u, 40u, 48u, 56u, 72u}) {
                    if (!script_string_array(header + offset,
                            offset < 56 ? count_a : count_b,
                            4,
                            std::format("AnimClass+0x{:x}", offset))) {
                        return false;
                    }
                }
                std::optional<std::size_t> descriptor;
                if (!memory.resolve(header + 8, 24, descriptor, failure)) {
                    return false;
                }
                if (!descriptor) {
                    return true;
                }
                native::ByteSpan raw;
                if (!memory.bytes(*descriptor, 24, raw, failure) ||
                    !script_string(*descriptor, "AnimClass+0x8.descriptor+0x0")) {
                    return false;
                }
                const auto state_count = std::size_t(raw[4]) | std::size_t(raw[5]) << 8;
                const auto alias_count = std::size_t(raw[6]) | std::size_t(raw[7]) << 8;
                for (const auto [offset, count] :
                    {std::pair{std::size_t{8}, state_count}, std::pair{std::size_t{16}, alias_count}}) {
                    std::optional<std::size_t> rows;
                    if (!memory.resolve(*descriptor + offset, count * 48, rows, failure)) {
                        return false;
                    }
                    for (std::size_t index = 0; rows && index < count; ++index) {
                        const auto row = *rows + index * 48;
                        const auto field = std::format("AnimClass+0x8.descriptor+0x{:x}[{}]", offset, index);
                        if (!memory.bytes(row, 48, raw, failure) || !script_string(row, field + "+0x0") ||
                            !script_string(row + 4, field + "+0x4")) {
                            return false;
                        }
                        if (offset == 8) {
                            const auto entry_count = raw[17], condition_count = raw[18];
                            if (!script_string_array(row + 24, entry_count, 8, field + "+0x18")) {
                                return false;
                            }
                            std::optional<std::size_t> conditions;
                            if (!memory.resolve(row + 40, std::size_t(condition_count) * 16, conditions, failure)) {
                                return false;
                            }
                            for (std::size_t condition = 0; conditions && condition < condition_count; ++condition) {
                                if (!script_string(*conditions + condition * 16,
                                        std::format("{}+0x28[{}]+0x0", field, condition))) {
                                    return false;
                                }
                            }
                        } else {
                            std::uint32_t entry_count;
                            if (!native::u32(raw, 8, entry_count, failure) ||
                                !script_string_array(row + 16, entry_count, 4, field + "+0x10")) {
                                return false;
                            }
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
                    for (const auto offset : {8u, 24u, 52u, 56u, 60u, 64u, 68u, 72u, 76u, 80u, 84u, 88u}) {
                        if (!script_string(header + offset, std::format("Animset+0x{:x}", offset))) {
                            return false;
                        }
                    }
                    return true;
                }
                if (kind == 65) {
                    // 03ada0f0 仅在根 +0x3c 调用原序 ScriptString 表映射；集合首字段不作字符串解释。
                    return script_string(header + 60, "AIType+0x3c");
                }
                if (kind == 66) {
                    // 03ae0c30 对这八个原 u32 槽逐一调用 03bbd310 的原序表映射。
                    const auto first = tokens.size();
                    for (const auto offset : {12u, 16u, 20u, 24u, 28u, 32u, 36u, 80u}) {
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
                    for (std::size_t index = 0; index < 8; ++index) {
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
                    for (const auto offset : {8u, 12u, 60u, 80u}) {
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
                if (!memory.resolve_asset(slot, kind, types[kind].size, target, failure)) {
                    failure.message = localization::Text(std::format(
                                          "FF24 configuration {} (kind {}, slot {}): ", field, kind, slot)) +
                        failure.message;
                    return false;
                }
                if (!target) {
                    return true;
                }
                native::ByteSpan bytes, declaration;
                std::uint64_t raw = types[kind].fixed_key.value_or(0);
                if (!memory.bytes(slot, 8, declaration, failure) ||
                    !memory.bytes(*target, types[kind].size, bytes, failure) ||
                    (types[kind].key_offset && !native::u64(bytes, *types[kind].key_offset, raw, failure))) {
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
            bool skin_models(std::size_t object) {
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
                        !memory.bytes(value->payload - 8, 16, original, failure)) {
                        return false;
                    }
                    if (key) {
                        values.push_back({std::format("OperatorSkin+0x30[property=0x{:016x}].value", property),
                            9,
                            key,
                            value->payload - 8,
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
                } else if (width == 1) {
                    count = bytes.front();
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
                std::optional<std::size_t> descriptor;
                return memory.resolve(slot, 16, descriptor, failure) &&
                    (!descriptor || array(*descriptor, 0, 4, 8, 21, owner));
            }
            bool material_rows(std::size_t slot, std::size_t count, std::string_view owner) {
                std::optional<std::size_t> data;
                if (!memory.resolve(slot, count * 192, data, failure)) {
                    return false;
                }
                for (std::size_t row = 0; data && row < count; ++row) {
                    if (!fields(*data + row * 192, {{136, 1, 91}, {144, 1, 142}}, std::format("{}[{}]", owner, row))) {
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
                native::ByteSpan bytes;
                std::uint32_t count;
                if (!memory.bytes(object, 32, bytes, failure) || !native::u32(bytes, 0, count, failure)) {
                    return false;
                }
                std::optional<std::size_t> keys, rows;
                if (!memory.resolve(object + 8, std::size_t(count) * 8, keys, failure) ||
                    !memory.resolve(object + 24, std::size_t(count) * 16, rows, failure)) {
                    return false;
                }
                if (count && (!keys || !rows)) {
                    failure = {"invalid_content", "FF24 script animation object lacks declared key/value rows"};
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    std::uint64_t key;
                    if (!memory.bytes(*keys + index * 8, 8, bytes, failure) || !native::u64(bytes, 0, key, failure) ||
                        !script_animation_value(*rows + index * 16,
                            std::format("{}.property[{};key=0x{:016x}]", field, index, key),
                            depth)) {
                        return false;
                    }
                }
                return true;
            }
            bool script_animation_array(std::size_t array, const std::string &field, std::size_t depth) {
                native::ByteSpan bytes;
                std::uint32_t first_count, second_count;
                if (!memory.bytes(array, 24, bytes, failure) || !native::u32(bytes, 0, first_count, failure) ||
                    !native::u32(bytes, 4, second_count, failure)) {
                    return false;
                }
                std::optional<std::size_t> first, second;
                if (!memory.resolve(array + 8, std::size_t(first_count) * 16, first, failure) ||
                    !memory.resolve(array + 16, std::size_t(second_count) * 32, second, failure)) {
                    return false;
                }
                if (first_count && !first || second_count && !second) {
                    failure = {"invalid_content", "FF24 script animation array lacks declared value rows"};
                    return false;
                }
                for (std::size_t index = 0; index < first_count; ++index) {
                    if (!script_animation_value(
                            *first + index * 16, std::format("{}.values[{}]", field, index), depth)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < second_count; ++index) {
                    const auto row = *second + index * 32;
                    std::uint32_t count;
                    std::optional<std::size_t> children;
                    if (!memory.bytes(row + 8, 4, bytes, failure) || !native::u32(bytes, 0, count, failure) ||
                        !memory.resolve(row + 16, std::size_t(count) * 24, children, failure)) {
                        return false;
                    }
                    if (count && !children) {
                        failure = {"invalid_content", "FF24 script animation secondary row lacks declared children"};
                        return false;
                    }
                    for (std::size_t child = 0; child < count; ++child) {
                        if (!script_animation_value(*children + child * 24 + 8,
                                std::format("{}.rows[{}].children[{}]", field, index, child),
                                depth)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool script_animation_value(std::size_t row, const std::string &field, std::size_t depth) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_content", "FF24 script animation value exceeds the native nesting limit"};
                    return false;
                }
                native::ByteSpan bytes;
                if (!memory.bytes(row, 16, bytes, failure)) {
                    return false;
                }
                const auto tag = bytes[0];
                std::optional<std::size_t> descriptor;
                if (tag == 6 || tag == 7) {
                    return memory.resolve(row + 8, 32, descriptor, failure) &&
                        (!descriptor || script_animations(*descriptor, field, depth + 1));
                }
                if (tag == 8) {
                    return memory.resolve(row + 8, 24, descriptor, failure) &&
                        (!descriptor || script_animation_array(*descriptor, field, depth + 1));
                }
                if (tag != 9) {
                    return true;
                }
                const native::Bytes declaration(bytes.begin(), bytes.end());
                std::optional<std::size_t> record, text;
                if (!memory.resolve(row + 8, 24, descriptor, failure) ||
                    (descriptor && !memory.resolve(*descriptor, 16, record, failure)) ||
                    (record && !memory.resolve(*record, 1, text, failure))) {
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
                    row,
                    "native-315aef0/3d2ff50/3d2f940/492f4a0;tag9 explicit @ prefix override=" + name +
                        ";tree compilation declaration;runtime action not selected",
                    declaration});
                return true;
            }
            bool customization_profile(std::size_t header) {
                for (const auto [property, seed] :
                    {std::pair{UINT64_C(0x0f86028eb2247509), UINT64_C(0x630c0fff6758a320)},
                        std::pair{UINT64_C(0xd6601fb901a83313), UINT64_C(0x273b574fbbe69e62)}}) {
                    std::optional<ScriptValue> value;
                    if (!script_property(memory, header + 16, property, value, failure)) {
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
                        values.push_back({std::format("ScriptBundle+0x10[property=0x{:016x}].value", property),
                            115,
                            *target,
                            value->payload - 8,
                            std::format(
                                "native-3159d60;tag={};seed=0x{:016x};conditional customization profile reference",
                                value->tag,
                                seed),
                            {}});
                    }
                    if (value->tag != 8) {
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
                        if (rows[index].tag != 6) {
                            continue;
                        }
                        if (!memory.resolve(rows[index].payload, 32, object, failure)) {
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
                            values.push_back(
                                {std::format("ScriptBundle+0x10[property=0x{:016x}].array[{}].property=0x{:016x}",
                                     property,
                                     index,
                                     row_property),
                                    115,
                                    script_reference_key(*text, row_seed),
                                    row_value->payload - 8,
                                    std::format("native-77a71c0;original array order;seed=0x{:016x};declaration only",
                                        row_seed),
                                    {}});
                        }
                    }
                }
                std::optional<ScriptValue> fallback;
                if (!script_property(memory, header + 16, UINT64_C(0x7cec32e721dd472d), fallback, failure)) {
                    return false;
                }
                std::optional<std::string> fallback_text;
                if (fallback && !script_text(memory, *fallback, fallback_text, failure)) {
                    return false;
                }
                if (fallback_text) {
                    values.push_back({"ScriptBundle+0x10[property=0x7cec32e721dd472d].value",
                        115,
                        script_reference_key(*fallback_text, UINT64_C(0x5401bb5448ac823c)),
                        fallback->payload - 8,
                        "native-5013210;fallback after no matching body record;not a selected skin match",
                        {}});
                }
                for (const auto property : {UINT64_C(0x9de543933e6e703a),
                         UINT64_C(0xa0f7f44c3f15492a),
                         UINT64_C(0x52f76c4f557328d2),
                         UINT64_C(0x650adf6751b17b69)}) {
                    std::optional<ScriptValue> model;
                    std::optional<std::string> model_text;
                    if (!script_property(memory, header + 16, property, model, failure) ||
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
                    values.push_back({std::format("ScriptBundle+0x10[property=0x{:016x}].value", property),
                        9,
                        model_key,
                        model->payload - 8,
                        property == UINT64_C(0x52f76c4f557328d2) || property == UINT64_C(0x650adf6751b17b69)
                            ? "native-77a7770/77a8130;package default model declaration;runtime modelType not selected"
                            : "native-77a7770/77a8130;package primary model declaration;runtime modelType not selected",
                        {}});
                }
                return true;
            }
            bool attachment(std::size_t header) {
                if (!array(header, 48, 4, 56, 164, "Attachment+0x38.blueprints") ||
                    !fixed(header + 344, 3, 9, "Attachment+0x158.models") ||
                    !array(header, 372, 4, 376, 9, "Attachment+0x178.models") ||
                    !array(header, 372, 4, 384, 9, "Attachment+0x180.models") ||
                    !fixed(header + 456, 20, 60, "Attachment+0x1c8.attachments") ||
                    !fields(header,
                        {{280, 1, 21}, {288, 2, 39}, {784, 1, 21}, {800, 2, 60}, {2424, 1, 21}, {2592, 1, 115}},
                        "Attachment") ||
                    !array(header, 332, 4, 688, 105, "Attachment+0x2b0.reticles") ||
                    !array(header, 336, 4, 696, 105, "Attachment+0x2b8.reticles") ||
                    !block(header + 736, 24, {{8, 1, 233}}, "Attachment+0x2e0.block") ||
                    !block(header + 824, 16, {{0, 1, 73}}, "Attachment+0x338.block") ||
                    !block(header + 888, 48, {{0, 4, 81}}, "Attachment+0x378.block") ||
                    !block(header + 912, 64, {{16, 3, 11}}, "Attachment+0x390.block") ||
                    !block(header + 1168, 160, {{0, 4, 11}, {32, 4, 21}, {112, 1, 60}}, "Attachment+0x490.block") ||
                    !block(header + 1176, 16, {{0, 1, 60}}, "Attachment+0x498.block") ||
                    !block(header + 1192,
                        96,
                        {{0, 4, 21}, {32, 2, 11}, {56, 2, 21}, {72, 2, 11}},
                        "Attachment+0x4a8.block") ||
                    !block(header + 1200, 32, {{0, 2, 90}, {16, 2, 144}}, "Attachment+0x4b0.block") ||
                    !block(header + 1216,
                        280,
                        {{16, 1, 9},
                            {32, 1, 60},
                            {48, 1, 62},
                            {72, 1, 200},
                            {88, 4, 62},
                            {128, 1, 200},
                            {160, 4, 62},
                            {200, 1, 62}},
                        "Attachment+0x4c0.block") ||
                    !block(header + 1224,
                        200,
                        {{32, 1, 62}, {160, 1, 90}, {176, 1, 142}, {192, 1, 142}},
                        "Attachment+0x4c8.block") ||
                    !block(header + 1360, 256, {{104, 1, 91}, {160, 1, 91}}, "Attachment+0x550.block") ||
                    !block(header + 1368, 472, {{112, 2, 91}, {264, 2, 91}}, "Attachment+0x558.block") ||
                    !material_rows(header + 1936, 30, "Attachment+0x790.rows")) {
                    return false;
                }
                std::optional<std::size_t> parameters;
                if (!memory.resolve(header + 912, 64, parameters, failure) ||
                    (parameters && !images(*parameters + 56, "Attachment+0x390.block+0x38.images"))) {
                    return false;
                }
                for (std::size_t index = 0; index < 11; ++index) {
                    const auto slot = header + 1424 + index * 8;
                    if (!block(slot, 80, {{0, 2, 142}}, std::format("Attachment+0x{:x}.block", slot - header))) {
                        return false;
                    }
                }
                std::optional<std::size_t> groups;
                if (!memory.resolve(header + 1944, 272, groups, failure)) {
                    return false;
                }
                for (std::size_t category = 0; groups && category < 17; ++category) {
                    if (!array(*groups + category * 16,
                            0,
                            4,
                            8,
                            60,
                            std::format("Attachment+0x798.block[{}]", category))) {
                        return false;
                    }
                }
                return true;
            }
            bool suit(std::size_t header) {
                if (!native::animation_references(memory, header, 86, values, failure, stop) ||
                    !fields(header,
                        {{32, 1, 88},
                            {768, 1, 101},
                            {776, 1, 100},
                            {808, 2, 77},
                            {1120, 1, 90},
                            {1144, 1, 90},
                            {1168, 4, 90},
                            {1216, 1, 90},
                            {1224, 4, 201},
                            {1256, 12, 95},
                            {1352, 7, 62},
                            {1408, 7, 62},
                            {1592, 1, 111},
                            {1688, 4, 9},
                            {1768, 1, 111},
                            {1856, 1, 91},
                            {1872, 1, 91},
                            {1888, 1, 91},
                            {1904, 1, 91},
                            {1920, 1, 91},
                            {1936, 1, 91},
                            {1952, 1, 91},
                            {1976, 1, 91},
                            {1992, 1, 91},
                            {2104, 1, 111},
                            {2192, 1, 91},
                            {2208, 1, 91},
                            {2224, 1, 91},
                            {2240, 1, 91},
                            {2256, 1, 91},
                            {2272, 1, 91},
                            {2288, 1, 91},
                            {2312, 1, 91},
                            {2328, 1, 91},
                            {2448, 2, 91},
                            {2472, 2, 91},
                            {2496, 5, 91},
                            {2544, 1, 111},
                            {2552, 4, 9},
                            {2592, 7, 142},
                            {2656, 5, 142}},
                        "Suit")) {
                    return false;
                }
                for (std::size_t index = 0; index < 8; ++index) {
                    if (!add(header + 1472 + index * 16, 62, std::format("Suit+0x5c0[{}]", index))) {
                        return false;
                    }
                }
                for (const auto first : {2776u, 2888u}) {
                    if (!fields(header, {{first, 12, 200}, {first + 96, 1, 207}, {first + 104, 1, 203}}, "Suit")) {
                        return false;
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
            /** @brief 03ada0f0/03ae0df0 的角色集合所有权；原并行 u32 值不充当选择权重。 */
            bool ai_type(std::size_t header) {
                if (!fields(header,
                        {{8, 1, 201}, {16, 1, 203}, {24, 1, 207}, {32, 1, 205}, {40, 1, 223}, {80, 1, 130}},
                        "AIType") ||
                    !script_animations(header + 160, "AIType+0xa0")) {
                    return false;
                }
                std::optional<std::size_t> groups;
                std::size_t count;
                if (!rows(header, 192, 4, 232, 32, groups, count)) {
                    return false;
                }
                for (std::size_t index = 0; groups && index < count; ++index) {
                    if (!array(*groups + index * 32,
                            4,
                            4,
                            8,
                            66,
                            std::format("AIType+0xe8.groups[{}]+0x8.characters", index))) {
                        return false;
                    }
                }
                return array(header + 200, 4, 4, 8, 66, "AIType+0xc8.group+0x8.characters");
            }
            bool weapon(std::size_t header) {
                if (!add(header + 40, 61, "Weapon+0x28") || !array(header, 976, 4, 984, 163, "Weapon+0x3d8") ||
                    !fields(header, {{1264, 3, 11}, {1288, 3, 21}}, "Weapon") ||
                    !images(header + 1392, "Weapon+0x570.images")) {
                    return false;
                }
                for (std::size_t category = 0; category < 17; ++category) {
                    if (!array(header + category * 16,
                            88,
                            4,
                            96,
                            60,
                            std::format("Weapon+0x58[{}].candidates", category)) ||
                        !array(header + category * 16,
                            704,
                            4,
                            712,
                            60,
                            std::format("Weapon+0x2c0[{}].candidates", category))) {
                        return false;
                    }
                    if (!table(header + 360 + category * 16,
                            0,
                            4,
                            8,
                            32,
                            {{0, 4, 142}},
                            std::format("Weapon+0x168[{}]", category))) {
                        return false;
                    }
                }
                std::optional<std::size_t> definition;
                if (!memory.resolve(header + 32, 16472, definition, failure)) {
                    return false;
                }
                if (!definition) {
                    return true;
                }
                if (!fixed(*definition + 8, 17, 9, "WeaponDef+0x08.models") ||
                    !fixed(*definition + 152, 2, 9, "WeaponDef+0x98.models") ||
                    !fixed(*definition + 184, 6, 92, "WeaponDef+0xb8.animation_packages") ||
                    !fixed(*definition + 232, 4, 7, "WeaponDef+0xe8.animations") ||
                    !fixed(*definition + 1424, 2, 9, "WeaponDef+0x590.models") ||
                    !add(*definition + 2464, 60, "WeaponDef+0x9a0") || !add(*definition + 3136, 7, "WeaponDef+0xc40") ||
                    !add(*definition + 6952, 9, "WeaponDef+0x1b28") ||
                    !fixed(*definition + 11008, 5, 58, "WeaponDef+0x2b00.gestures") ||
                    !add(*definition + 11312, 9, "WeaponDef+0x2c30") ||
                    !fixed(*definition + 11560, 2, 58, "WeaponDef+0x2d28.gestures") ||
                    !fixed(*definition + 11584, 2, 58, "WeaponDef+0x2d40.gestures") ||
                    !fixed(*definition + 11616, 2, 58, "WeaponDef+0x2d60.gestures") ||
                    !fixed(*definition + 11640, 2, 58, "WeaponDef+0x2d78.gestures") ||
                    !add(*definition + 11784, 9, "WeaponDef+0x2e08") ||
                    !add(*definition + 16448, 115, "WeaponDef+0x4040")) {
                    return false;
                }
                if (!fields(*definition,
                        {{952, 1, 21},
                            {1072, 1, 94},
                            {1088, 1, 93},
                            {1096, 1, 184},
                            {1112, 3, 11},
                            {1440, 4, 21},
                            {1472, 2, 11},
                            {1840, 4, 11},
                            {1872, 4, 21},
                            {2744, 1, 91},
                            {2800, 1, 91},
                            {3264, 2, 91},
                            {3416, 2, 91},
                            {6968, 5, 62},
                            {7112, 6, 62},
                            {7184, 1, 62},
                            {10024, 2, 130},
                            {10720, 2, 90},
                            {10736, 2, 144},
                            {10776, 2, 73},
                            {10792, 4, 81},
                            {10856, 1, 62},
                            {10864, 1, 90},
                            {11048, 1, 62},
                            {11072, 1, 90},
                            {11096, 1, 90},
                            {11664, 1, 62},
                            {11736, 1, 62},
                            {11752, 1, 90},
                            {11760, 2, 142},
                            {11928, 1, 62},
                            {12328, 1, 90},
                            {13272, 1, 90},
                            {16384, 1, 202}},
                        "WeaponDef") ||
                    !block(*definition + 888, 128, {{0, 16, 62}}, "WeaponDef+0x378.rows") ||
                    !material_rows(*definition + 9992, 30, "WeaponDef+0x2708.rows") ||
                    !table(*definition, 12088, 4, 12096, 32, {{16, 2, 93}}, "WeaponDef+0x2f40.overrides") ||
                    !table(*definition, 12104, 4, 12112, 32, {{16, 2, 94}}, "WeaponDef+0x2f50.overrides")) {
                    return false;
                }
                for (std::size_t index = 0; index < 12; ++index) {
                    if (!fixed(*definition + 8616 + index * 80, 2, 142, std::format("WeaponDef+0x21a8[{}]", index))) {
                        return false;
                    }
                }
                std::optional<std::size_t> material_pointers;
                std::size_t material_count;
                if (!rows(*definition, 10000, 4, 10008, 8, material_pointers, material_count)) {
                    return false;
                }
                for (std::size_t index = 0; material_pointers && index < material_count; ++index) {
                    if (!material_rows(*material_pointers + index * 8, 1, std::format("WeaponDef+0x2718[{}]", index))) {
                        return false;
                    }
                }
                native::ByteSpan count_bytes;
                std::uint32_t count;
                std::optional<std::size_t> rows;
                if (!memory.bytes(*definition + 11952, 4, count_bytes, failure) ||
                    !native::u32(count_bytes, 0, count, failure) ||
                    !memory.resolve(*definition + 11960, std::size_t(count) * 48, rows, failure)) {
                    return false;
                }
                if (count > 100000) {
                    failure = {"resource_limit", "FF24 weapon package override count exceeds 100000"};
                    return false;
                }
                if (count && !rows) {
                    failure = {"invalid_content", "FF24 weapon package override table is absent"};
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    if (!fixed(*rows + index * 48 + 16,
                            4,
                            92,
                            std::format("WeaponDef+0x2eb8.overrides[{}].packages", index))) {
                        return false;
                    }
                }
                for (std::size_t group = 0; group < 5; ++group) {
                    if (!fixed(*definition + 11976 + group * 24,
                            2,
                            92,
                            std::format("WeaponDef+0x2ec8[{}].packages", group))) {
                        return false;
                    }
                }
                return true;
            }
            /** @brief 0670cf60 的实际 Member40 条件：bit1 才以 keyB 查 kind116，保留未执行门。 */
            bool animset_members(std::size_t header) {
                native::ByteSpan root;
                std::uint32_t mode;
                std::optional<std::size_t> states;
                std::size_t state_count;
                if (!memory.bytes(header, 104, root, failure) || !native::u32(root, 48, mode, failure) ||
                    !rows(header, 40, 4, 32, 120, states, state_count)) {
                    return false;
                }
                for (std::size_t state = 0; states && state < state_count; ++state) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::optional<std::size_t> aliases;
                    std::size_t alias_count;
                    if (!rows(*states + state * 120, 16, 4, 8, 104, aliases, alias_count)) {
                        return false;
                    }
                    for (std::size_t alias = 0; aliases && alias < alias_count; ++alias) {
                        std::optional<std::size_t> members;
                        std::size_t member_count;
                        if (!rows(*aliases + alias * 104, 16, 4, 8, 40, members, member_count)) {
                            return false;
                        }
                        for (std::size_t member = 0; members && member < member_count; ++member) {
                            const auto at = *members + member * 40;
                            native::ByteSpan row;
                            if (!memory.bytes(at, 40, row, failure)) {
                                return false;
                            }
                            if ((row[32] & 2) == 0) {
                                continue;
                            }
                            std::uint64_t key_a;
                            if (!native::u64(row, 0, key_a, failure) ||
                                !raw_key(at + 8,
                                    116,
                                    std::format("header+32[{}]+8[{}]+8[{}].keyB+8", state, alias, member),
                                    std::format(
                                        "native-670cf60:Member+32.bit1!=0;original_flags=0x{:02x};root_mode={};keyA=0x{:016x};original source declaration;runtime alias/source override and tree registration not evaluated",
                                        row[32],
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
                case 115:
                    return customization_profile(header) && script_animations(header + 16, "ScriptBundle+0x10");
                case 163:
                    return add(header + 24, 9, "WeaponBlueprint+0x18") &&
                        fixed(header + 40, 17, 60, "WeaponBlueprint+0x28.attachments") &&
                        fixed(header + 176, 17, 164, "WeaponBlueprint+0xb0.attachment_blueprints") &&
                        fixed(header + 312, 7, 21, "WeaponBlueprint+0x138.images") &&
                        add(header + 448, 118, "WeaponBlueprint+0x1c0.camo") &&
                        script_animations(header + 456, "WeaponBlueprint+0x1c8");
                case 164:
                    return fixed(header + 16, 4, 9, "AttachmentBlueprint+0x10.models") &&
                        fields(header,
                            {{48, 6, 21},
                                {104, 1, 21},
                                {120, 1, 73},
                                {136, 1, 233},
                                {152, 1, 93},
                                {168, 1, 9},
                                {184, 2, 105},
                                {208, 4, 81},
                                {312, 1, 115}},
                            "AttachmentBlueprint") &&
                        script_animations(header + 320, "AttachmentBlueprint+0x140");
                case 220:
                    return array(header, 24, 8, 32, 221, "OperatorList+0x20.operators");
                case 221:
                    return array(header, 8, 8, 16, 222, "Operator+0x10.skins") &&
                        fixed(header + 40, 2, 21, "Operator+0x28.images") &&
                        script_animations(header + 56, "Operator+0x38");
                case 222:
                    return raw_key(header + 16,
                               9,
                               "OperatorSkin+0x10.head",
                               "native stable head model key;not a pointer or local ownership;all frozen definitions retained") &&
                        raw_key(header + 24,
                            9,
                            "OperatorSkin+0x18.body",
                            "native stable body model key;not a pointer or local ownership;all frozen definitions retained") &&
                        skin_models(header + 48) && add(header + 40, 21, "OperatorSkin+0x28.image") &&
                        script_animations(header + 48, "OperatorSkin+0x30");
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
        const catalog::IReferences *references) {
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
        if (selected.kind == 66) {
            return character_script_record(*source, ref, output, failure, stop);
        }
        if (selected.kind != 3 || !references) {
            return data_record(*source, ref, selected, output, failure, stop, references);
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
        asset::SourceRecord result;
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
        output = std::move(result);
        return true;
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
