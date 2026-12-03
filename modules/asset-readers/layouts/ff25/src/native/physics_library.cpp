#include "physics_library.hpp"
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/tag0_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/tag0_encoding.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace iw_fastfile;
        using asset::DataField;
        using asset::DataFieldState;
        using asset::DataValue;
        using fastfile::ByteSpan;

        struct Member {
            std::string_view name;
            std::size_t offset;
            std::uint32_t type;
        };

        struct Type {
            std::string_view name;
            std::uint32_t parent = 0;
            std::optional<std::uint32_t> format, target, size;
            std::vector<Member> members;
            bool declared = false;
        };

        struct Item {
            std::uint32_t type, tag, offset, count, stride;
        };

        struct Patch {
            std::uint32_t type, target;
        };

        /// @brief 读出 TAG0 声明中的原始变长整数，并记录实际消费的字节数。
        struct Tokens {
            ByteSpan bytes;
            std::size_t at = 0;
            std::size_t entry = 0;
            DataValue::Object fields;

            bool read(std::uint64_t &value, std::string_view name) {
                const auto first = at;
                if (tag0_integer(bytes, at, value) != Tag0IntegerStatus::decoded) {
                    return false;
                }
                fields.push_back({std::string(name),
                    with_encoding({value}, first - entry, "TAG0 packed unsigned", bytes.subspan(first, at - first))});
                return true;
            }

            bool read32(std::uint32_t &value, std::string_view name) {
                std::uint64_t raw;
                if (!read(raw, name) || raw > UINT32_MAX) {
                    return false;
                }
                value = static_cast<std::uint32_t>(raw);
                return true;
            }

            void next(DataValue::Array &rows) {
                rows.push_back(
                    with_encoding({std::move(fields)}, entry, "TAG0 declaration", bytes.subspan(entry, at - entry)));
                entry = at;
                fields.clear();
            }

            DataValue::Object table(DataValue::Object header, DataValue::Array rows, std::size_t first) const {
                if (first < at) {
                    header.push_back({"records",
                        with_encoding(
                            {std::move(rows)}, first, "TAG0 declarations", bytes.subspan(first, at - first))});
                }
                if (at < bytes.size()) {
                    header.push_back(source_range("Bytes", at, bytes.subspan(at)));
                }
                return header;
            }
        };

        std::vector<std::string_view> strings(ByteSpan bytes) {
            std::vector<std::string_view> result;
            for (std::size_t first = 0, at = 0; at < bytes.size(); ++at) {
                if (!bytes[at]) {
                    result.emplace_back(reinterpret_cast<const char *>(bytes.data() + first), at - first);
                    first = at + 1;
                }
            }
            return result;
        }

        /// @brief 每个字符串占用的源字节含终止符；字符串池尾部按原样保留。
        DataValue string_table(ByteSpan bytes, std::span<const std::string_view> values) {
            DataValue::Array rows;
            std::size_t at = 0;
            for (const auto text : values) {
                const auto size = text.size() + 1;
                rows.push_back(with_encoding({std::string(text)}, at, "NUL-terminated bytes", bytes.subspan(at, size)));
                at += size;
            }
            DataValue::Object result;
            if (at) {
                result.push_back(
                    {"strings", with_encoding({std::move(rows)}, 0, "TAG0 string table", bytes.first(at))});
            }
            if (at < bytes.size()) {
                result.push_back(source_range("Bytes", at, bytes.subspan(at)));
            }
            return {std::move(result)};
        }

        /// @brief 读取本文件 TNA1/TBDY，TYPE 编号仅用于同一已绑定载荷。
        bool read_types(
            const Tag0Block &block, ByteSpan bytes, std::vector<Type> &types, Tag0Views &views, std::stop_token stop) {
            const auto *type_strings = block.child("TST1");
            const auto *type_names = block.child("TNA1");
            const auto *field_strings = block.child("FST1");
            const auto *type_bodies = block.child("TBDY");
            if (!type_strings || !type_names || !field_strings || !type_bodies) {
                return false;
            }
            const auto type_pool = strings(type_strings->content(bytes));
            const auto field_pool = strings(field_strings->content(bytes));
            views.emplace(type_strings->offset, string_table(type_strings->content(bytes), type_pool));
            views.emplace(field_strings->offset, string_table(field_strings->content(bytes), field_pool));
            Tokens names{type_names->content(bytes)};
            std::uint32_t count;
            if (!names.read32(count, "type_count") || count < 2 || count - 1 > (names.bytes.size() - names.at) / 2) {
                return false;
            }
            auto name_header = std::move(names.fields);
            const auto first_name = names.at;
            names.entry = first_name;
            DataValue::Array name_rows;
            types.resize(count);
            for (std::size_t index = 1; index < types.size(); ++index) {
                std::uint32_t name, parameters;
                if (stop.stop_requested() || !names.read32(name, "name_index") || name >= type_pool.size() ||
                    !names.read32(parameters, "parameter_count") || parameters > (names.bytes.size() - names.at) / 2) {
                    return false;
                }
                types[index].name = type_pool[name];
                for (std::uint32_t parameter = 0; parameter < parameters; ++parameter) {
                    std::uint32_t parameter_name;
                    std::uint64_t value;
                    if (!names.read32(parameter_name, std::format("parameters[{}].name_index", parameter)) ||
                        parameter_name >= type_pool.size() ||
                        !names.read(value, std::format("parameters[{}].value", parameter))) {
                        return false;
                    }
                }
                names.next(name_rows);
            }
            views.emplace(
                type_names->offset, DataValue{names.table(std::move(name_header), std::move(name_rows), first_name)});
            Tokens bodies{type_bodies->content(bytes)};
            DataValue::Array body_rows;
            while (bodies.at < bodies.bytes.size() && bodies.bytes[bodies.at]) {
                std::uint32_t index, parent, flags;
                if (stop.stop_requested() || !bodies.read32(index, "type_index") ||
                    !bodies.read32(parent, "parent_type") || !bodies.read32(flags, "format_flags") || !index ||
                    index >= types.size() || parent >= types.size() || types[index].declared || (flags & ~0x7fu)) {
                    return false;
                }
                auto &type = types[index];
                type.parent = parent;
                type.declared = true;
                for (const auto &[bit, member] : {std::pair{1u, &Type::format}, {2u, &Type::target}}) {
                    if (flags & bit) {
                        std::uint32_t value;
                        if (!bodies.read32(value, bit == 1 ? "type_code" : "target_type") ||
                            (bit == 2 && (!value || value >= types.size()))) {
                            return false;
                        }
                        type.*member = value;
                    }
                }
                std::uint64_t version, abstract_value;
                if ((flags & 4u) && !bodies.read(version, "version")) {
                    return false;
                }
                if (flags & 8u) {
                    std::uint32_t size, alignment;
                    if (!bodies.read32(size, "size") || !bodies.read32(alignment, "alignment")) {
                        return false;
                    }
                    type.size = size & 0xffffu;
                }
                if ((flags & 16u) && !bodies.read(abstract_value, "abstract_value")) {
                    return false;
                }
                if (flags & 32u) {
                    std::uint32_t packed;
                    if (!bodies.read32(packed, "member_count_word") ||
                        (packed & 0xffffu) > (bodies.bytes.size() - bodies.at) / 4) {
                        return false;
                    }
                    for (std::uint32_t i = 0; i < (packed & 0xffffu); ++i) {
                        std::uint32_t name, attributes, offset, member_type;
                        std::uint64_t extra;
                        const auto member = std::format("members[{}].", i);
                        if (!bodies.read32(name, member + "name_index") ||
                            !bodies.read32(attributes, member + "attributes") ||
                            ((attributes & 0x80u) && !bodies.read(extra, member + "extra")) ||
                            !bodies.read32(offset, member + "offset") || !bodies.read32(member_type, member + "type") ||
                            name >= field_pool.size() || (attributes & 0x30u) != 0x20u || offset > 0xffffu ||
                            !member_type || member_type >= types.size()) {
                            return false;
                        }
                        type.members.push_back({field_pool[name], offset, member_type});
                    }
                }
                if (flags & 64u) {
                    std::uint32_t interfaces;
                    if (!bodies.read32(interfaces, "interface_count") ||
                        interfaces > (bodies.bytes.size() - bodies.at) / 2) {
                        return false;
                    }
                    for (std::uint32_t i = 0; i < interfaces; ++i) {
                        std::uint32_t related, value;
                        const auto interface_name = std::format("interfaces[{}].", i);
                        if (!bodies.read32(related, interface_name + "type") ||
                            !bodies.read32(value, interface_name + "value") || !related || related >= types.size()) {
                            return false;
                        }
                    }
                }
                bodies.next(body_rows);
            }
            for (std::uint32_t index = 1; index < types.size(); ++index) {
                auto parent = types[index].parent;
                for (std::size_t remaining = types.size(); parent; --remaining) {
                    if (!remaining) {
                        return false;
                    }
                    parent = types[parent].parent;
                }
            }
            views.emplace(type_bodies->offset, DataValue{bodies.table({}, std::move(body_rows), 0)});
            return true;
        }

        std::optional<std::uint32_t> property(
            std::span<const Type> types, std::uint32_t type, std::optional<std::uint32_t> Type::*member) {
            for (; type; type = types[type].parent) {
                if (const auto value = types[type].*member) {
                    return value;
                }
            }
            return {};
        }

        /// @brief THSH 将源 TYPE 编号与原始 32 位声明 hash 配对。
        bool read_hashes(ByteSpan bytes, std::size_t type_count, DataValue &output) {
            Tokens cursor{bytes};
            std::uint32_t count;
            if (!cursor.read32(count, "count") || count > (bytes.size() - cursor.at) / 5) {
                return false;
            }
            auto header = std::move(cursor.fields);
            const auto first = cursor.at;
            cursor.entry = first;
            DataValue::Array rows;
            for (std::uint32_t index = 0; index < count; ++index) {
                std::uint32_t type;
                if (!cursor.read32(type, "type_index") || !type || type >= type_count || bytes.size() - cursor.at < 4) {
                    return false;
                }
                const auto raw = bytes.subspan(cursor.at, 4);
                cursor.fields.push_back({"hash",
                    with_encoding({asset::DataSymbol{data_word(raw), {}}}, cursor.at - cursor.entry, "u32 LE", raw)});
                cursor.at += 4;
                cursor.next(rows);
            }
            output.value = cursor.table(std::move(header), std::move(rows), first);
            return true;
        }

        /// @brief 仅用源 TYPE 步长核对 ITEM 所占的 DATA 区间。
        bool read_items(ByteSpan bytes, std::size_t data_size, std::span<const Type> types, std::vector<Item> &items) {
            if (bytes.size() < 24 || bytes.size() % 12 || !std::ranges::all_of(bytes.first(12), [](auto byte) {
                return byte == 0;
            })) {
                return false;
            }
            items.push_back({});
            std::vector<std::pair<std::size_t, std::size_t>> ranges;
            for (std::size_t at = 12; at < bytes.size(); at += 12) {
                const auto word = static_cast<std::uint32_t>(data_word(bytes.subspan(at, 4)));
                const auto type = word & 0xffffffu;
                const auto tag = word >> 24;
                const auto offset = static_cast<std::uint32_t>(data_word(bytes.subspan(at + 4, 4)));
                const auto count = static_cast<std::uint32_t>(data_word(bytes.subspan(at + 8, 4)));
                if (!type || type >= types.size() || (tag != 0x10u && tag != 0x20u) || offset > data_size) {
                    return false;
                }
                const auto stride = property(types, type, &Type::size).value_or(0);
                if (!stride || count > (data_size - offset) / stride) {
                    return false;
                }
                items.push_back({type, tag, offset, count, stride});
                if (count) {
                    ranges.emplace_back(offset, offset + std::size_t(count) * stride);
                }
            }
            std::ranges::sort(ranges);
            return std::adjacent_find(ranges.begin(), ranges.end(), [](const auto &first, const auto &second) {
                return first.second > second.first;
            }) == ranges.end();
        }

        /// @brief PTCH 的位置从 DATA 正文起算。目标是盘面槽内的 ITEM 序号。
        bool read_patches(ByteSpan bytes,
            ByteSpan data,
            std::span<const Type> types,
            std::span<const Item> items,
            std::map<std::size_t, Patch> &patches,
            DataValue &output) {
            DataValue::Array groups;
            for (std::size_t at = 0; at < bytes.size();) {
                if (bytes.size() - at < 8) {
                    return false;
                }
                const auto start = at;
                const auto group_type = bytes.subspan(at, 4);
                const auto group_count = bytes.subspan(at + 4, 4);
                const auto type = static_cast<std::uint32_t>(data_word(group_type));
                const auto count = data_word(group_count);
                at += 8;
                if (!type || type >= types.size() || count > (bytes.size() - at) / 4) {
                    return false;
                }
                const auto kind = property(types, type, &Type::format).value_or(0) & 31;
                if (kind != 3 && kind != 6 && kind != 8) {
                    return false;
                }
                DataValue::Array offsets;
                offsets.reserve(static_cast<std::size_t>(count));
                for (std::size_t index = 0; index < count; ++index, at += 4) {
                    const auto wire = bytes.subspan(at, 4);
                    const auto offset = static_cast<std::size_t>(data_word(wire));
                    if (offset > data.size() || data.size() - offset < (kind == 8 ? 16u : 8u)) {
                        return false;
                    }
                    const auto target = data_word(data.subspan(offset, 8));
                    if (!target || target >= items.size() ||
                        (kind == 8 &&
                            (items[target].tag != 0x20u ||
                                property(types, type, &Type::target) != items[target].type)) ||
                        (kind == 3 && (items[target].tag != 0x20u || types[items[target].type].name != "char")) ||
                        !patches.emplace(offset, Patch{type, static_cast<std::uint32_t>(target)}).second) {
                        return false;
                    }
                    offsets.push_back(
                        with_encoding({asset::DataSymbol{offset, {}}}, index * 4, "DATA offset · u32 LE", wire));
                }
                DataValue::Object fields{
                    {"type_index", with_encoding({data_word(group_type)}, 0, "u32 LE", group_type)},
                    {"offset_count", with_encoding({count}, 4, "u32 LE", group_count)},
                    {"offsets",
                        with_encoding(
                            {std::move(offsets)}, 8, "DATA offsets", bytes.subspan(start + 8, at - start - 8))}};
                groups.push_back(
                    with_encoding({std::move(fields)}, start, "PTCH group", bytes.subspan(start, at - start)));
            }
            output.value = std::move(groups);
            return true;
        }

        struct Projection {
            ByteSpan data;
            std::span<const Type> types;
            std::span<const Item> items;
            std::map<std::size_t, Patch> patches;
            std::optional<asset::DataPosition> origin;
            std::stop_token stop;

            std::optional<asset::DataPosition> position(std::size_t at) const {
                auto result = origin;
                if (result) {
                    result->offset += at;
                }
                return result;
            }

            DataValue reference(std::size_t at, std::uint32_t type, std::uint32_t wrapper_type) {
                const auto token = data_word(data.subspan(at, 8));
                const auto patch = patches.find(at);
                if (patch != patches.end() && (patch->second.type == type || patch->second.type == wrapper_type)) {
                    const auto target = patch->second.target;
                    patches.erase(patch);
                    const auto &item = items[target];
                    DataValue value{asset::DataLocalLink{
                        target - 1, std::format("ITEM {} · {}", target, types[item.type].name), token}};
                    value.read_rule =
                        std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = item.count,
                            .stride = item.stride,
                            .offset_base = "TAG0 DATA via INDX/PTCH and ITEM",
                            .target = position(item.offset)});
                    return value;
                }
                DataValue value;
                if (token) {
                    value.value = asset::DataSymbol{token, {}};
                    value.state = DataFieldState::unbound_reference;
                } else {
                    value.state = DataFieldState::empty_reference;
                }
                return value;
            }

            bool record_members(std::uint32_t type,
                std::size_t at,
                std::size_t width,
                unsigned depth,
                DataValue::Object &fields,
                std::uint32_t wrapper_type) {
                if (depth >= 32 || stop.stop_requested()) {
                    return false;
                }
                const auto &declaration = types[type];
                if (declaration.parent && (property(types, declaration.parent, &Type::format).value_or(0) & 31) == 7 &&
                    !record_members(declaration.parent, at, width, depth + 1, fields, wrapper_type)) {
                    return false;
                }
                for (const auto &member : declaration.members) {
                    const auto extent = property(types, member.type, &Type::size);
                    if (!extent || member.offset > width || *extent > width - member.offset) {
                        return false;
                    }
                    DataValue child;
                    if (!value(member.type,
                            at + member.offset,
                            member.offset,
                            *extent,
                            depth + 1,
                            child,
                            member.offset == 0 ? wrapper_type : 0)) {
                        return false;
                    }
                    fields.push_back({std::string(member.name), std::move(child), {}, asset::DataFieldRole::member});
                }
                return true;
            }

            bool value(std::uint32_t type,
                std::size_t at,
                std::size_t relative,
                std::size_t width,
                unsigned depth,
                DataValue &output,
                std::uint32_t wrapper_type = 0) {
                const auto raw = data.subspan(at, width);
                const auto format = property(types, type, &Type::format).value_or(0);
                const auto kind = format & 31;
                std::string encoding(types[type].name);
                DataValue result;
                if (kind == 7 || kind == 8 || ((kind == 3 || kind == 6) && !types[type].members.empty())) {
                    DataValue::Object fields;
                    if (!record_members(type, at, width, depth, fields, kind == 7 ? 0 : type)) {
                        return false;
                    }
                    std::vector<std::pair<std::size_t, std::size_t>> occupied;
                    for (const auto &field : fields) {
                        const auto &source = *field.data.encoding;
                        occupied.emplace_back(*source.offset, *source.offset + source.size());
                    }
                    std::ranges::sort(occupied);
                    std::size_t end = 0;
                    for (const auto &[first, last] : occupied) {
                        if (first > end) {
                            auto gap = source_range("Bytes", end, raw.subspan(end, first - end));
                            gap.data = located(std::move(gap.data), position(at + end));
                            fields.push_back(std::move(gap));
                        }
                        end = (std::max)(end, last);
                    }
                    if (end < raw.size()) {
                        auto gap = source_range("Bytes", end, raw.subspan(end));
                        gap.data = located(std::move(gap.data), position(at + end));
                        fields.push_back(std::move(gap));
                    }
                    result.value = std::move(fields);
                } else if ((kind == 3 || kind == 6) && width == 8) {
                    result = reference(at, type, wrapper_type);
                    encoding += " · LE ITEM index";
                } else if (kind == 5 && width == 4) {
                    const auto bits = static_cast<std::uint32_t>(data_word(raw));
                    result.value = double(std::bit_cast<float>(bits));
                    encoding += " · f32 LE";
                } else if ((kind == 2 || kind == 4 || kind == 5) && width && width <= 8) {
                    const auto word = data_word(raw);
                    if (kind == 2 && word <= 1) {
                        result.value = word != 0;
                        encoding += " · bool";
                    } else if (kind == 4 && (format & 0x200u)) {
                        const auto sign = std::uint64_t{1} << (width * 8 - 1);
                        result.value = std::bit_cast<std::int64_t>((word ^ sign) - sign);
                        encoding += std::format(" · i{} LE", width * 8);
                    } else if (kind == 4) {
                        result.value = word;
                        encoding += std::format(" · u{} LE", width * 8);
                    } else {
                        result.value = asset::DataSymbol{word, {}};
                        result.state = DataFieldState::unknown_use;
                        encoding += " · LE bits";
                    }
                } else {
                    result.value = asset::DataRawRange{raw.size()};
                    result.state = DataFieldState::unknown_bytes;
                }
                output = located(with_encoding(std::move(result), relative, std::move(encoding), raw), position(at));
                return true;
            }

            bool project_items(DataValue::Object &fields, std::vector<asset::DataLocalTarget> &targets) {
                std::vector<std::pair<std::size_t, std::size_t>> occupied;
                for (std::size_t index = 1; index < items.size(); ++index) {
                    const auto &item = items[index];
                    const auto name = types[item.type].name;
                    const auto width = std::size_t(item.count) * item.stride;
                    const auto raw = data.subspan(item.offset, width);
                    DataValue result;
                    if (name == "char") {
                        if (raw.empty() || raw.back() != 0) {
                            return false;
                        }
                        result.value = std::string(reinterpret_cast<const char *>(raw.data()), raw.size() - 1);
                    } else if (item.tag == 0x10 && item.count == 1) {
                        if (!value(item.type, item.offset, item.offset, item.stride, 0, result)) {
                            return false;
                        }
                    } else {
                        DataValue::Array elements;
                        elements.reserve(item.count);
                        for (std::size_t row = 0; row < item.count; ++row) {
                            const auto relative = row * item.stride;
                            DataValue element;
                            if (stop.stop_requested() ||
                                !value(item.type, item.offset + relative, relative, item.stride, 0, element)) {
                                return false;
                            }
                            elements.push_back(std::move(element));
                        }
                        result.value = std::move(elements);
                    }
                    if (!result.encoding) {
                        result = located(with_encoding(std::move(result), item.offset, std::string(name), raw),
                            position(item.offset));
                    }
                    fields.push_back({std::format("ITEM {} · {}", index, name), result});
                    targets.push_back({std::nullopt, std::move(result)});
                    if (width) {
                        occupied.emplace_back(item.offset, item.offset + width);
                    }
                }
                std::ranges::sort(occupied);
                std::size_t end = 0;
                for (const auto &[first, last] : occupied) {
                    if (first > end) {
                        auto gap = source_range("Bytes", end, data.subspan(end, first - end));
                        gap.data = located(std::move(gap.data), position(end));
                        fields.push_back(std::move(gap));
                    }
                    end = last;
                }
                if (end < data.size()) {
                    auto gap = source_range("Bytes", end, data.subspan(end));
                    gap.data = located(std::move(gap.data), position(end));
                    fields.push_back(std::move(gap));
                }
                return patches.empty();
            }
        };
    }

    bool physics_library_payload(ByteSpan bytes,
        std::string_view root_type,
        std::optional<asset::DataPosition> origin,
        DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Tag0Block root;
        if (!read_tag0_block(bytes, 0, bytes.size(), root, stop)) {
            failure = stop.stop_requested()
                ? diagnostics::cancellation_failure()
                : diagnostics::Failure{"invalid_content", "FF25 TAG0 block extent is invalid"};
            return false;
        }
        Tag0Views views;
        const Tag0Coordinates coordinates{origin};
        std::vector<asset::DataLocalTarget> targets;
        const auto *sdk = root.child("SDKV");
        const auto *type = root.child("TYPE");
        const auto *index = root.child("INDX");
        const auto *data = root.child("DATA");
        const auto *items = index ? index->child("ITEM") : nullptr;
        const auto *patches = index ? index->child("PTCH") : nullptr;
        std::vector<Type> declarations;
        std::vector<Item> records;
        if (sdk && sdk->size == 16) {
            const auto wire = sdk->content(bytes);
            views.emplace(sdk->offset,
                DataValue{DataValue::Object{{"version",
                    with_encoding({std::string(reinterpret_cast<const char *>(wire.data()), wire.size())},
                        0,
                        "ASCII[8]",
                        wire)}}});
        }
        if (sdk && sdk->size == 16 && type && items && patches && data &&
            std::string_view(reinterpret_cast<const char *>(sdk->content(bytes).data()), 8) == "20240200" &&
            read_types(*type, bytes, declarations, views, stop) &&
            read_items(items->content(bytes), data->size - 8, declarations, records) && records[1].tag == 0x10u &&
            records[1].offset == 0 && records[1].count == 1 && declarations[records[1].type].name == root_type) {
            if (origin) {
                origin->offset += data->content_offset();
            }
            if (const auto *hash = type->child("THSH")) {
                DataValue hash_table;
                if (read_hashes(hash->content(bytes), declarations.size(), hash_table)) {
                    views.emplace(hash->offset, std::move(hash_table));
                }
            }
            constexpr SourceWord item_words[] = {{"type_and_tag", 0, 4, "u32 LE", true},
                {"data_offset", 4, 4, "u32 LE", true},
                {"count", 8, 4, "u32 LE"}};
            DataValue::Array item_rows;
            const auto wire = items->content(bytes);
            for (std::size_t offset = 0; offset < wire.size(); offset += 12) {
                const auto row = wire.subspan(offset, 12);
                item_rows.push_back(located(with_encoding({source_words(row, item_words)}, offset, "ITEM", row),
                    coordinates.at(items->content_offset() + offset)));
            }
            views.emplace(items->offset, DataValue{std::move(item_rows)});
            Projection projection{data->content(bytes), declarations, records, {}, origin, stop};
            DataValue::Object data_fields;
            DataValue patch_table;
            if (read_patches(
                    patches->content(bytes), projection.data, declarations, records, projection.patches, patch_table)) {
                views.emplace(patches->offset, std::move(patch_table));
                if (projection.project_items(data_fields, targets)) {
                    views.emplace(data->offset, DataValue{std::move(data_fields)});
                } else {
                    targets.clear();
                }
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const bool decoded_data = data && views.contains(data->offset);
        auto result = tag0_data(bytes, root, std::move(views), std::move(targets), &coordinates);
        if (!decoded_data) {
            result.state = DataFieldState::boundary_stop;
            result.diagnostic = asset::DataDiagnostic{"unsupported_content",
                "TAG0 DATA requires a verified SDKV, root TYPE, ITEM extents and PTCH slot mapping"};
        }
        output = std::move(result);
        return true;
    }
}
