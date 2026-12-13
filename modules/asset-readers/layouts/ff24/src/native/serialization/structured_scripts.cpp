#include "structured_scripts.hpp"
#include "source_state.hpp"
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using Value = glz::generic_sorted_u64;
        using Row = ScriptLayouts::Row;
        using Target = ScriptLayouts::Target;
        constexpr auto filename = "ff24-scriptbundle.toml";
        constexpr auto error = "invalid_ff24_script_layout";

        const Value *member(const Value &object, std::string_view key) {
            return object.is_object() && object.contains(key) ? &object.at(key) : nullptr;
        }

        template<class T> bool number(const Value &entry, std::string_view name, T &output) {
            const auto *value = member(entry, name);
            return value && qcodex::serialization::read_integer_value(*value, output);
        }

        bool binding(const Value &entry, std::size_t &alignment, bool &presence) {
            const auto *flag = member(entry, "presence");
            if (!flag || !flag->is_boolean() || !number(entry, "alignment", alignment) ||
                !std::has_single_bit(alignment) || alignment > 4096) {
                return false;
            }
            presence = flag->get_boolean();
            return true;
        }

        bool arrays(const Value &structures,
            std::string_view name,
            std::span<const std::string_view> children,
            const iw_fastfile::RecordLayoutReader &reader,
            const ScriptLayouts &complete,
            ScriptLayouts::Table &table,
            diagnostics::Failure &failure) {
            struct Element {
                std::string_view name;
                const iw_fastfile::RecordLayout *wire;
                Row row;
            };
            const Element elements[] = {{"ScriptWord", &complete.word, Row::bytes},
                {"ScriptValue", &complete.value, Row::value},
                {"ScriptListValue", &complete.list_value, Row::list_value},
                {"ScriptListRow", &complete.list.wire, Row::list}};
            for (const auto step : table.wire.read_order) {
                const auto field = children[step];
                const auto &declaration = structures.at(name).at("fields").at(field);
                const auto *element = member(declaration, "element");
                const auto found = element && element->is_string()
                    ? std::ranges::find(elements, element->get_string(), &Element::name)
                    : std::end(elements);
                ScriptLayouts::Array array;
                if (found == std::end(elements) || (name == "ScriptListRow" && found->row == Row::list) ||
                    !number(declaration, "count_width", array.count_width) || !std::has_single_bit(array.count_width) ||
                    array.count_width > 8 || !binding(declaration, array.alignment, array.presence)) {
                    failure = {error, std::format("Invalid FF24 script array {}.{}", name, field)};
                    return false;
                }
                if (!reader.array_count(name, field, array.count_width, table.wire, failure)) {
                    return false;
                }
                array.name = field;
                array.count_offset = table.wire.count_at(field);
                array.offset = table.wire.at(field);
                array.stride = found->wire->size;
                array.row = found->row;
                table.arrays.push_back(std::move(array));
            }
            return true;
        }

        bool routes(const Value &document, const Value &structures, ScriptLayouts &out, diagnostics::Failure &failure) {
            const auto *branches = member(document, "branches");
            const auto invalid = [&]() {
                failure = {error, "Invalid FF24 script tag or text reference"};
                return false;
            };
            const auto reference =
                [&](std::string_view name, const iw_fastfile::RecordLayout &wire, ScriptLayouts::Reference &result) {
                const auto &field = structures.at(name).at("fields").at("text");
                const auto *target = member(field, "target");
                result.offset = wire.at("text");
                return target && target->is_string() && target->get_string() == "ScriptString" &&
                    binding(field, result.alignment, result.presence);
            };
            ScriptLayouts::Reference short_text, long_text;
            if (!branches || !branches->is_object() || branches->get_object().empty() ||
                !reference("ScriptStringReference", out.string_reference, short_text) ||
                !reference("ScriptLongStringReference", out.long_string_reference, long_text)) {
                return invalid();
            }
            struct Child {
                std::string_view name;
                const iw_fastfile::RecordLayout *wire;
                Target target;
                ScriptLayouts::Reference reference{};
            };
            const Child children[] = {{"ScriptString", &out.string, Target::text},
                {"ScriptObject", &out.object.wire, Target::object},
                {"ScriptLists", &out.lists.wire, Target::lists},
                {"ScriptStringReference", &out.string_reference, Target::text_reference, short_text},
                {"ScriptLongStringReference", &out.long_string_reference, Target::text_reference, long_text}};
            for (const auto &[name, declaration] : branches->get_object()) {
                std::uint8_t tag;
                const auto [end, ec] = std::from_chars(name.data(), name.data() + name.size(), tag);
                const auto *child = member(declaration, "child");
                const auto found = child && child->is_string()
                    ? std::ranges::find(children, child->get_string(), &Child::name)
                    : std::end(children);
                std::size_t alignment;
                bool presence;
                if (ec != std::errc{} || end != name.data() + name.size() || found == std::end(children) ||
                    !binding(declaration, alignment, presence) ||
                    !out.branches
                        .try_emplace(tag,
                            ScriptLayouts::Branch{found->target, found->wire, found->reference, alignment, presence})
                        .second) {
                    return invalid();
                }
            }
            return true;
        }

        bool projection(const Value &document, ScriptLayouts &out, diagnostics::Failure &failure) {
            const auto *spec = member(document, "projection");
            const auto invalid = [&]() {
                failure = {error, "Invalid FF24 script consumer projection"};
                return false;
            };
            if (!spec || !spec->is_object()) {
                return invalid();
            }
            const auto array = [&](const ScriptLayouts::Table &table, std::string_view name, Row row) {
                const auto *field = member(*spec, name);
                const auto *found = field && field->is_string() ? table.array(field->get_string()) : nullptr;
                return found && found->row == row ? found : nullptr;
            };
            const auto tag = [&](std::string_view name, std::uint8_t &output, Target expected) {
                if (!number(*spec, name, output)) {
                    return false;
                }
                const auto *branch = out.branch(output);
                return branch && branch->target == expected;
            };
            auto &dest = out.projection;
            dest.property_keys = array(out.object, "property_keys", Row::bytes);
            dest.property_values = array(out.object, "property_values", Row::value);
            dest.list_values = array(out.lists, "list_values", Row::value);
            dest.list_rows = array(out.lists, "list_rows", Row::list);
            dest.list_row_values = array(out.list, "list_row_values", Row::list_value);
            return (dest.property_keys && dest.property_values && dest.list_values && dest.list_rows &&
                       dest.list_row_values && tag("text_tag", dest.text_tag, Target::text) &&
                       tag("object_entry_tag", dest.object_entry_tag, Target::object) &&
                       tag("list_tag", dest.list_tag, Target::lists) &&
                       tag("animation_text_tag", dest.animation_text_tag, Target::text_reference) &&
                       number(*spec, "reference_tag", dest.reference_tag) && !out.branch(dest.reference_tag) &&
                       number(*spec, "index_tag", dest.index_tag) && !out.branch(dest.index_tag)) ||
                invalid();
        }

        /// @brief 保留原有引用物化、源别名和递归上界，只从快照取得盘面字段。
        class BundleReader {
        public:
            explicit BundleReader(SourceState &source) : source(source), layouts(source.script_layouts()) {}

            bool object(std::uint64_t header, diagnostics::Failure &failure) {
                return table(header, layouts.object, 0, failure);
            }

        private:
            bool text(std::uint64_t header, diagnostics::Failure &failure) {
                source.observe_layout(header, layouts.string);
                return source.read_string(header + layouts.string.at("text"), failure);
            }

            bool value(std::uint64_t header,
                const iw_fastfile::RecordLayout &wire,
                std::size_t depth,
                diagnostics::Failure &failure) {
                source.observe_layout(header, wire);
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_fastfile", "FF24 script object exceeds the original nesting limit"};
                    return false;
                }
                std::uint64_t tag;
                if (!source.value(header + wire.at("tag"), 1, tag, failure)) {
                    return false;
                }
                const auto *branch = layouts.branch(static_cast<std::uint8_t>(tag));
                if (!branch) {
                    return true;
                }
                const auto &recipe = *branch;
                return source.read_fields(header + wire.at("payload"),
                    1,
                    recipe.wire->size,
                    recipe.alignment - 1,
                    recipe.presence,
                    [&](std::uint64_t record, diagnostics::Failure &issue) {
                    switch (recipe.target) {
                    case Target::text:
                        return text(record, issue);
                    case Target::object:
                        return table(record, layouts.object, depth + 1, issue);
                    case Target::lists:
                        return table(record, layouts.lists, depth + 1, issue);
                    case Target::text_reference:
                        source.observe_layout(record, *recipe.wire);
                        return source.read_fields(record + recipe.reference.offset,
                            1,
                            layouts.string.size,
                            recipe.reference.alignment - 1,
                            recipe.reference.presence,
                            [&](std::uint64_t string, diagnostics::Failure &problem) {
                            return text(string, problem);
                        },
                            issue);
                    }
                    return false;
                },
                    failure);
            }

            bool table(std::uint64_t header,
                const ScriptLayouts::Table &table_layout,
                std::size_t depth,
                diagnostics::Failure &failure) {
                source.observe_layout(header, table_layout.wire);
                std::array<std::uint64_t, 3> counts{};
                for (std::size_t index = 0; index < table_layout.arrays.size(); ++index) {
                    const auto &array = table_layout.arrays[index];
                    if (!source.value(header + array.count_offset, array.count_width, counts[index], failure)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < table_layout.arrays.size(); ++index) {
                    const auto &array = table_layout.arrays[index];
                    const auto count = counts[index];
                    if (!source.read_fields(header + array.offset,
                            count,
                            array.stride,
                            array.alignment - 1,
                            array.presence,
                            [&](std::uint64_t first, diagnostics::Failure &issue) {
                        if (array.row == Row::bytes) {
                            return true;
                        }
                        for (std::size_t row = 0; row < count; ++row) {
                            const auto slot = first + row * array.stride;
                            if (array.row == Row::list) {
                                if (!source.check_cancel(issue) || !table(slot, layouts.list, depth, issue)) {
                                    return false;
                                }
                            } else {
                                const auto &wire = array.row == Row::value ? layouts.value : layouts.list_value;
                                if (!value(slot, wire, depth, issue)) {
                                    return false;
                                }
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            }

            SourceState &source;
            const ScriptLayouts &layouts;
        };
    }

    const ScriptLayouts::Array *ScriptLayouts::Table::array(std::string_view name) const {
        const auto found = std::ranges::find(arrays, name, &Array::name);
        return found == arrays.end() ? nullptr : &*found;
    }

    const ScriptLayouts::Branch *ScriptLayouts::branch(std::uint8_t tag) const {
        const auto found = branches.find(tag);
        return found == branches.end() ? nullptr : &found->second;
    }

    bool load_script_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        ScriptLayouts &out,
        diagnostics::Failure &failure) {
        Value document;
        if (!iw_fastfile::read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        unsigned version;
        const auto *records = member(document, "struct");
        if (!records || !records->is_object() || !number(document, "schema_version", version) || version != 1) {
            failure = {error, "Invalid FF24 script layout schema"};
            return false;
        }
        const iw_fastfile::RecordLayoutReader reader{*records, filename, error};
        constexpr std::string_view object_fields[] = {"array_08", "array_10", "values"};
        constexpr std::string_view list_fields[] = {"values", "lists"};
        constexpr std::string_view row_fields[] = {"values"};
        if (!reader.record("ScriptObject", false, object_fields, {}, out.object.wire, failure) ||
            !reader.record("ScriptLists", false, list_fields, {}, out.lists.wire, failure) ||
            !reader.record("ScriptListRow", false, row_fields, {}, out.list.wire, failure) ||
            !reader.record("ScriptValue", false, {}, {{"tag", 1}, {"payload", 8}}, out.value, failure) ||
            !reader.record("ScriptListValue", false, {}, {{"tag", 1}, {"payload", 8}}, out.list_value, failure) ||
            !reader.record("ScriptString", false, {}, {{"text", 8}}, out.string, failure) ||
            !reader.record("ScriptStringReference", false, {}, {{"text", 8}}, out.string_reference, failure) ||
            !reader.record("ScriptLongStringReference", false, {}, {{"text", 8}}, out.long_string_reference, failure) ||
            !reader.record("ScriptWord", false, {}, {{"value", 8}}, out.word, failure) ||
            !reader.record("ScriptBundle",
                true,
                {},
                {{"registered_asset_key", 8}, {"data_descriptor", out.object.wire.size}},
                out.root,
                failure)) {
            return false;
        }
        return arrays(*records, "ScriptObject", object_fields, reader, out, out.object, failure) &&
            arrays(*records, "ScriptLists", list_fields, reader, out, out.lists, failure) &&
            arrays(*records, "ScriptListRow", row_fields, reader, out, out.list, failure) &&
            routes(document, *records, out, failure) && projection(document, out, failure);
    }

    bool read_script_bundle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &root = source.script_layouts().root;
        source.observe_layout(header, root);
        return read_script_object(source, header + root.at("data_descriptor"), failure);
    }

    bool read_script_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        BundleReader reader(source);
        return reader.object(header, failure);
    }
}
