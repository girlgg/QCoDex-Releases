#pragma once
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 由来源提供方选择的脚本值解释。未确认的标量只输出原始字。
    enum class ScriptKind {
        raw,
        boolean,
        integer,
        real,
        symbol,
        text,
        wrapped,
        dictionary,
        list,
        symbol32
    };
    /// @brief 带指针的分支借用对应来源布局。inner 仅用于字符串包装对象。
    struct ScriptBranch {
        ScriptKind kind = ScriptKind::raw;
        const RecordLayout *target = nullptr;
        std::size_t inner = 0;
    };

    /** @brief 从已经绑定的内存独立生成有序属性树，保留双键数组与原始标签。
     * @note 借用来源和布局，限制递归及别名展开总数，任何子节点失败都不发布根。
     */
    template<class Reader, class View, class Policy, class Value = asset::DataValue> struct ScriptTree {
        using Object = typename Value::Object;
        using Span = std::span<const std::uint8_t>;
        const Reader &reader;
        const Policy &layout;
        diagnostics::Failure &failure;
        std::stop_token stop;
        std::size_t remaining = 1000000;
        bool partial = false;

        bool check(std::size_t depth) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (depth > 64) {
                failure = {"invalid_content", "ScriptBundle recursion depth exceeds 64"};
                return false;
            }
            if (!remaining) {
                failure = {"invalid_content", "ScriptBundle expanded node limit exceeded"};
                return false;
            }
            --remaining;
            return true;
        }
        bool read_array(View base,
            const RecordLayout &wire,
            std::string_view field,
            std::size_t stride,
            std::size_t &count,
            std::optional<View> &data) {
            Span bytes;
            if (!reader.bytes(base, wire.count_at(field), 4, bytes, failure)) {
                return false;
            }
            count = data_word(bytes);
            if (count > remaining) {
                failure = {"invalid_content",
                    std::format("ScriptBundle {} count {} exceeds remaining node budget {}", field, count, remaining)};
                return false;
            }
            if (!stride || count > SIZE_MAX / stride) {
                failure = {"invalid_content", std::format("ScriptBundle invalid {} count {}", field, count)};
                return false;
            }
            return reader.resolve(base, wire.at(field), count * stride, data, failure);
        }
        template<class Visit>
        bool array(View base,
            const RecordLayout &wire,
            std::string_view field,
            std::size_t stride,
            Value &output,
            Visit visit) {
            std::optional<View> data;
            std::size_t count;
            if (!read_array(base, wire, field, stride, count, data)) {
                return false;
            }
            if (!data && count) {
                failure = {"invalid_content", std::format("ScriptBundle missing {} array", field)};
                return false;
            }
            auto &items = output.value.template emplace<typename Value::Array>();
            if constexpr (requires { layout.graph; }) {
                if (!layout.reserve(count, sizeof(Value), failure)) {
                    return false;
                }
                items.reserve(count);
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (!check(0) || !visit(reader.at(*data, i * stride, stride), items.emplace_back())) {
                    return false;
                }
            }
            return true;
        }
        bool word(View base, std::size_t offset, std::size_t width, Value &out) {
            Span bytes;
            if (!reader.bytes(base, offset, width, bytes, failure)) {
                return false;
            }
            out.value = asset::DataSymbol{data_word(bytes), {}};
            return true;
        }
        bool dictionary(View base, Value &out, std::size_t depth) {
            if constexpr (requires { layout.graph; }) {
                return layout.visit(*this, base, out, depth, true);
            } else {
                return dictionary_fields(base, out, depth);
            }
        }
        bool dictionary_fields(View base, Value &out, std::size_t depth) {
            if (!check(depth)) {
                return false;
            }
            const auto &dict = layout.dictionary;
            std::optional<View> keys, secondary;
            std::size_t n, m;
            if (!read_array(base, dict, layout.keys, 8, n, keys) ||
                !read_array(base, dict, layout.secondary, 8, m, secondary)) {
                return false;
            }
            return array(
                base, dict, "values", layout.value.size, out, [&, i = std::size_t{}](View row, Value &item) mutable {
                auto &entry = item.value.template emplace<Object>();
                // 每条属性都有标签、类型、原始字和解释值，并可能带双键。
                const auto fields = 4 + (keys && i < n) + (secondary && i < m);
                if constexpr (requires { layout.graph; }) {
                    if (!layout.reserve(fields, sizeof(typename Object::value_type), failure)) {
                        return false;
                    }
                }
                entry.reserve(fields);
                if (keys && i < n) {
                    if (!word(*keys, i * 8, 8, entry.emplace_back("key", Value{}).data)) {
                        return false;
                    }
                    if constexpr (requires { layout.label(std::uint64_t{}); }) {
                        const auto key = std::get<asset::DataSymbol>(entry.front().data.value).number;
                        if (const auto name = layout.label(key); !name.empty()) {
                            entry.push_back({"name", {std::string(name)}});
                        }
                    }
                } else {
                    partial = true;
                }
                if (secondary && i < m && !word(*secondary, i * 8, 8, entry.emplace_back("secondary", Value{}).data)) {
                    return false;
                }
                ++i;
                return variant(row, layout.value, entry, depth);
            });
        }
        bool variant(View row, const RecordLayout &wire, Object &entry, std::size_t depth) {
            if (!check(depth)) {
                return false;
            }
            Span bytes;
            if (!reader.bytes(row, 0, wire.size, bytes, failure)) {
                return false;
            }
            const auto tag = bytes[wire.at("tag")];
            const auto at = wire.at("payload");
            auto raw = data_word(bytes.subspan(at, 8));
            const auto branch = layout.branch(tag);
            constexpr std::string_view names[] = {
                "unknown", "bool", "i32", "f32", "symbol", "string", "stringReference", "object", "list", "symbol32"};
            entry.push_back({"tag", {std::uint64_t(tag)}});
            entry.push_back({"type", {std::string(names[static_cast<std::size_t>(branch.kind)])}});
            entry.push_back({"payload", {asset::DataSymbol{raw, {}}}});
            auto &out = entry.emplace_back("value", Value{}).data;
            auto low = static_cast<std::uint32_t>(raw);
            using K = ScriptKind;
            switch (branch.kind) {
            case K::symbol32:
                out.value = asset::DataSymbol{low, {}};
                return true;
            case K::boolean:
                out.value = low != 0;
                return true;
            case K::integer:
                out.value = std::int64_t(std::bit_cast<std::int32_t>(low));
                return true;
            case K::real: {
                const auto number = std::bit_cast<float>(low);
                if (std::isfinite(number)) {
                    out.value = double(number);
                    return true;
                }
                partial = true;
                out.value = asset::DataSymbol{low, {}};
                return true;
            }
            case K::raw:
                partial = true;
                out.value = asset::DataSymbol{raw, {}};
                return true;
            case K::symbol:
                out.value = asset::DataSymbol{raw, {}};
                return true;
            default:
                break;
            }
            std::optional<View> child;
            if (!reader.resolve(row, at, branch.target->size, child, failure)) {
                return false;
            }
            if (!child) {
                if (raw) {
                    failure = {"invalid_content", std::format("ScriptBundle tag {} has an unbound payload", tag)};
                    return false;
                }
                return true;
            }
            if (branch.kind == K::dictionary) {
                return dictionary(*child, out, depth + 1);
            }
            if (branch.kind == K::list) {
                if constexpr (requires { layout.graph; }) {
                    return layout.visit(*this, *child, out, depth + 1, false);
                } else {
                    return layout.list(*this, *child, out, depth + 1);
                }
            }
            if (branch.kind == K::wrapped) {
                std::optional<View> inner;
                if (!reader.resolve(*child, branch.inner, layout.text.size, inner, failure)) {
                    return false;
                }
                if (!inner) {
                    Span slot;
                    if (!reader.bytes(*child, branch.inner, 8, slot, failure)) {
                        return false;
                    }
                    if (data_word(slot)) {
                        failure = {"invalid_content", "ScriptBundle string reference could not be resolved"};
                        return false;
                    }
                    return true;
                }
                child = inner;
            }
            std::string text;
            bool present = false;
            if (!reader.string(*child, layout.text.at("text"), text, present, failure)) {
                return false;
            }
            if (present) {
                if constexpr (requires { layout.graph; }) {
                    if (!layout.reserve(text.size(), 1, failure)) {
                        return false;
                    }
                }
                out.value = std::move(text);
            }
            return true;
        }
    };
}
