#include "tag0.hpp"
#include <qcodex/asset_readers/iw_fastfile/tag0_encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
#include <limits>
#include <map>
#include <set>

namespace qcodex::asset_readers::ff24::native::tag0 {
    namespace {
        bool invalid(diagnostics::Failure &failure, std::string message) {
            failure = {"invalid_content", std::move(message)};
            return false;
        }
        bool range(ByteSpan bytes, std::size_t at, std::size_t length) {
            return at <= bytes.size() && length <= bytes.size() - at;
        }
        std::uint32_t little32(ByteSpan bytes, std::size_t at) {
            return std::uint32_t(bytes[at]) | (std::uint32_t(bytes[at + 1]) << 8) |
                (std::uint32_t(bytes[at + 2]) << 16) | (std::uint32_t(bytes[at + 3]) << 24);
        }
        std::uint32_t big32(ByteSpan bytes, std::size_t at) {
            return (std::uint32_t(bytes[at]) << 24) | (std::uint32_t(bytes[at + 1]) << 16) |
                (std::uint32_t(bytes[at + 2]) << 8) | std::uint32_t(bytes[at + 3]);
        }
        std::optional<std::uint64_t> property(
            const SourceDocument &document, std::uint32_t type, std::optional<std::uint64_t> SourceType::*field) {
            for (std::size_t count = 0; type && count < document.types.size(); ++count) {
                if (type >= document.types.size()) {
                    return std::nullopt;
                }
                const auto &entry = document.types[type];
                if (entry.*field) {
                    return entry.*field;
                }
                type = entry.parent;
            }
            return std::nullopt;
        }
        const SourceType *canonical(const SourceDocument &document, std::uint32_t type) {
            for (std::size_t count = 0; type && count < document.types.size(); ++count) {
                if (type >= document.types.size()) {
                    return nullptr;
                }
                const auto &entry = document.types[type];
                if (entry.flags) {
                    return &entry;
                }
                type = entry.parent;
            }
            return nullptr;
        }
        /** @brief 仅解析本源块和反射声明，取消与错误不发布半个源图。
         * @note 原顶层与TYPE/INDX容器来自已核TAG0 consumer；保留类型编号的源内身份。
         */
        class Reader {
        public:
            Reader(ByteSpan blob, Profile profile, diagnostics::Failure &failure, std::stop_token stop)
                : blob(blob), profile(profile), failure(failure), stop(stop) {}
            bool read(SourceDocument &output, const SourceDocument *reflection = nullptr) {
                if (!check_stop() || !range(blob, 0, 8) ||
                    std::string_view(reinterpret_cast<const char *>(blob.data() + 4), 4) != "TAG0") {
                    if (!stop.stop_requested()) {
                        invalid(failure, "FF24 TAG0 source is not a complete TAG0 container");
                    }
                    return false;
                }
                if ((big32(blob, 0) & 0x3fffffffu) != blob.size()) {
                    return invalid(failure, "FF24 TAG0 extent differs from its declared blob");
                }
                if (!chunks(0, blob.size(), 0)) {
                    return false;
                }
                ByteSpan field_strings, names, bodies, patches;
                if (!chunk("DATA", document.data) || !chunk("ITEM", document.item_records) || !chunk("PTCH", patches) ||
                    (profile != Profile::cloth && !physics_sdk_version())) {
                    return false;
                }
                if (reflection) {
                    ByteSpan reference;
                    std::uint64_t tcid;
                    // kind 0 的反射库注册并重新写出的 TYPE 与源 TYPE 逐字节相同（cod23 kind 0 选择字节 +0x0b）。
                    if (!chunk("TCRF", reference)) {
                        return false;
                    }
                    if (reference.size() != 24 || !u64(reference, 0, tcid, failure) || tcid != 0x3b16a18389821f1a ||
                        blocks.contains("TNA1") || !std::ranges::all_of(reference.subspan(8), [](std::uint8_t n) {
                        return n == 0;
                    })) {
                        failure = {"unsupported_content", "FF24 physics TAG0 type context is unverified"};
                        return false;
                    }
                    document.types = reflection->types;
                    document.type_strings = reflection->type_strings;
                } else {
                    if (!chunk("TST1", document.type_strings) || !chunk("FST1", field_strings) ||
                        !chunk("TNA1", names) || !chunk("TBDY", bodies) ||
                        !strings(document.type_strings, type_names) || !strings(field_strings, field_names) ||
                        !type_table(names) || !type_bodies(bodies) || (profile != Profile::cloth && !type_hashes())) {
                        return false;
                    }
                }
                if (!item_table(document.item_records) || !patch_table(patches) ||
                    (!reflection && profile != Profile::physics_shape && !validate_values())) {
                    return false;
                }
                if (!check_stop()) {
                    return false;
                }
                output = std::move(document);
                return true;
            }

        private:
            bool check_stop() {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                return true;
            }
            bool chunks(std::size_t first, std::size_t last, std::size_t depth) {
                if (depth > 3) {
                    return invalid(failure, "FF24 TAG0 container nesting is unsupported");
                }
                auto at = first;
                while (at < last) {
                    if (!check_stop()) {
                        return false;
                    }
                    if (!range(blob, at, 8) || last - at < 8) {
                        return invalid(failure, "FF24 TAG0 block header is truncated");
                    }
                    const auto length = big32(blob, at) & 0x3fffffffu;
                    if (length < 8 || length > last - at) {
                        return invalid(failure, "FF24 TAG0 block exceeds its actual parent extent");
                    }
                    const std::string tag(reinterpret_cast<const char *>(blob.data() + at + 4), 4);
                    if (tag == "TAG0" || tag == "TYPE" || tag == "INDX") {
                        if (!chunks(at + 8, at + length, depth + 1)) {
                            return false;
                        }
                    } else if (!blocks.emplace(tag, blob.subspan(at + 8, length - 8)).second) {
                        return invalid(failure, std::format("FF24 TAG0 source repeats {} block", tag));
                    }
                    at += length;
                }
                return true;
            }
            bool chunk(std::string_view name, ByteSpan &output) {
                const auto found = blocks.find(name);
                if (found == blocks.end()) {
                    return invalid(failure, std::format("FF24 TAG0 source lacks {} block", name));
                }
                output = found->second;
                return true;
            }
            bool physics_sdk_version() {
                ByteSpan version;
                if (!chunk("SDKV", version)) {
                    return false;
                }
                if (std::string_view(reinterpret_cast<const char *>(version.data()), version.size()) != "20210100") {
                    failure = {"unsupported_content", "FF24 physics library TAG0 SDKV is unverified"};
                    return false;
                }
                return true;
            }
            bool strings(ByteSpan bytes, std::vector<std::string_view> &output) {
                auto end = bytes.size();
                while (end && bytes[end - 1] == 0xff) {
                    --end;
                }
                if (end && bytes[end - 1] != 0) {
                    return invalid(failure, "FF24 TAG0 name pool has no final source terminator");
                }
                std::size_t first = 0;
                for (std::size_t at = 0; at < end; ++at) {
                    if (bytes[at] == 0) {
                        output.emplace_back(reinterpret_cast<const char *>(bytes.data() + first), at - first);
                        first = at + 1;
                    }
                }
                return true;
            }
            bool token(ByteSpan bytes, std::size_t &at, std::uint64_t &output) {
                using enum iw_fastfile::Tag0IntegerStatus;
                const auto status = iw_fastfile::tag0_integer(bytes, at, output);
                if (status == decoded) {
                    return true;
                }
                return invalid(failure,
                    status == unknown_prefix ? "FF24 TAG0 packed token has an unverified prefix"
                                             : "FF24 TAG0 packed token is truncated");
            }
            bool token32(ByteSpan bytes, std::size_t &at, std::uint32_t &output) {
                std::uint64_t value;
                if (!token(bytes, at, value)) {
                    return false;
                }
                if (value > std::numeric_limits<std::uint32_t>::max()) {
                    return invalid(failure, "FF24 TAG0 type declaration exceeds its source 32-bit extent");
                }
                output = std::uint32_t(value);
                return true;
            }
            bool padding(ByteSpan bytes, std::size_t at) {
                if (std::any_of(bytes.begin() + at, bytes.end(), [](auto value) {
                    return value != 0;
                })) {
                    return invalid(failure, "FF24 TAG0 declaration has unexplained trailing tokens");
                }
                return true;
            }
            bool type_table(ByteSpan bytes) {
                std::size_t at = 0;
                std::uint32_t count;
                if (!token32(bytes, at, count)) {
                    return false;
                }
                if (!count || count - 1 > bytes.size() / 2) {
                    return invalid(failure, "FF24 TAG0 TNA1 type count exceeds its token source");
                }
                document.types.resize(count);
                for (std::uint32_t type = 1; type < count; ++type) {
                    if (!check_stop()) {
                        return false;
                    }
                    std::uint32_t name, parameters;
                    if (!token32(bytes, at, name) || !token32(bytes, at, parameters)) {
                        return false;
                    }
                    if (name >= type_names.size() || parameters > (bytes.size() - at) / 2) {
                        return invalid(failure, "FF24 TAG0 TNA1 name or parameter count is outside its pool");
                    }
                    auto &entry = document.types[type];
                    entry.name = type_names[name];
                    entry.name_offset = std::size_t(
                        type_names[name].data() - reinterpret_cast<const char *>(document.type_strings.data()));
                    for (std::uint32_t index = 0; index < parameters; ++index) {
                        std::uint32_t parameter_name;
                        std::uint64_t value;
                        if (!token32(bytes, at, parameter_name) || !token(bytes, at, value)) {
                            return false;
                        }
                        if (parameter_name >= type_names.size()) {
                            return invalid(failure, "FF24 TAG0 TNA1 parameter name is outside its pool");
                        }
                        entry.parameters.push_back({std::string(type_names[parameter_name]), value});
                    }
                }
                return padding(bytes, at);
            }
            bool type_bodies(ByteSpan bytes) {
                std::size_t at = 0;
                while (at < bytes.size() && bytes[at]) {
                    if (!check_stop()) {
                        return false;
                    }
                    std::uint32_t type, parent, flags;
                    if (!token32(bytes, at, type) || !token32(bytes, at, parent) || !token32(bytes, at, flags)) {
                        return false;
                    }
                    if (!type || type >= document.types.size() || parent >= document.types.size() ||
                        document.types[type].declared || (flags & ~0x1ffu)) {
                        return invalid(failure, "FF24 TAG0 TBDY type, parent or selection bits are invalid");
                    }
                    auto &entry = document.types[type];
                    entry.declared = true;
                    entry.parent = parent;
                    entry.selection = flags;
                    for (const auto [selection, field] : {std::pair{1u, &SourceType::flags},
                             std::pair{2u, &SourceType::related},
                             std::pair{4u, &SourceType::wire04},
                             std::pair{8u, &SourceType::extent},
                             std::pair{8u, &SourceType::alignment},
                             std::pair{16u, &SourceType::wire10}}) {
                        if (flags & selection) {
                            std::uint64_t value;
                            if (!token(bytes, at, value)) {
                                return false;
                            }
                            entry.*field = value;
                        }
                    }
                    if (entry.related && *entry.related >= document.types.size()) {
                        return invalid(failure, "FF24 TAG0 TBDY related type is outside its source table");
                    }
                    if (flags & 32) {
                        std::uint32_t count;
                        if (!token32(bytes, at, count)) {
                            return false;
                        }
                        if (count > (bytes.size() - at) / 4) {
                            return invalid(failure, "FF24 TAG0 TBDY member count exceeds its token source");
                        }
                        for (std::uint32_t index = 0; index < count; ++index) {
                            std::uint32_t name;
                            TypeMember member;
                            if (!token32(bytes, at, name) || !token(bytes, at, member.attributes)) {
                                return false;
                            }
                            if (member.attributes & 128) {
                                std::uint64_t value;
                                if (!token(bytes, at, value)) {
                                    return false;
                                }
                                member.attribute80 = value;
                            }
                            if (!token32(bytes, at, member.offset) || !token32(bytes, at, member.type)) {
                                return false;
                            }
                            if (name >= field_names.size() || !member.type || member.type >= document.types.size()) {
                                return invalid(
                                    failure, "FF24 TAG0 TBDY member name or type is outside its source table");
                            }
                            member.name = field_names[name];
                            entry.members.push_back(std::move(member));
                        }
                    }
                    if (flags & 64) {
                        std::uint32_t count;
                        if (!token32(bytes, at, count)) {
                            return false;
                        }
                        if (count > (bytes.size() - at) / 2) {
                            return invalid(failure, "FF24 TAG0 TBDY interface count exceeds its token source");
                        }
                        for (std::uint32_t index = 0; index < count; ++index) {
                            std::uint32_t interface_type;
                            std::uint64_t value;
                            if (!token32(bytes, at, interface_type) || !token(bytes, at, value)) {
                                return false;
                            }
                            if (!interface_type || interface_type >= document.types.size()) {
                                return invalid(failure, "FF24 TAG0 TBDY interface type is outside its source table");
                            }
                            entry.interfaces.emplace_back(interface_type, value);
                        }
                    }
                    if (flags & 128) {
                        std::uint64_t value;
                        if (!token(bytes, at, value)) {
                            return false;
                        }
                        entry.wire80 = value;
                    }
                }
                if (!padding(bytes, at)) {
                    return false;
                }
                for (std::uint32_t type = 1; type < document.types.size(); ++type) {
                    std::set<std::uint32_t> chain;
                    auto current = type;
                    while (current) {
                        if (!chain.emplace(current).second) {
                            return invalid(failure, "FF24 TAG0 source type parent chain is cyclic");
                        }
                        current = document.types[current].parent;
                    }
                }
                return true;
            }
            /** @brief 保留THSH原哈希与其源TYPE索引的关系；不构建运行时类型表。 */
            bool type_hashes() {
                ByteSpan bytes;
                if (!chunk("THSH", bytes)) {
                    return false;
                }
                std::size_t at = 0;
                std::uint32_t count;
                if (!token32(bytes, at, count)) {
                    return false;
                }
                if (count > (bytes.size() - at) / 5 || count >= document.types.size()) {
                    return invalid(failure, "FF24 TAG0 THSH count exceeds its source type records");
                }
                for (std::uint32_t index = 0; index < count; ++index) {
                    if (!check_stop()) {
                        return false;
                    }
                    std::uint32_t type;
                    if (!token32(bytes, at, type)) {
                        return false;
                    }
                    if (!type || type >= document.types.size() || document.types[type].source_hash ||
                        !range(bytes, at, 4)) {
                        return invalid(failure, "FF24 TAG0 THSH entry has an invalid or duplicate source type");
                    }
                    document.types[type].source_hash = little32(bytes, at);
                    at += 4;
                }
                return padding(bytes, at);
            }
            bool item_table(ByteSpan bytes) {
                if (bytes.size() % SourceItem::wire_size || bytes.empty()) {
                    return invalid(failure, "FF24 TAG0 ITEM table has an invalid source stride");
                }
                for (std::size_t at = 0; at < bytes.size(); at += SourceItem::wire_size) {
                    const auto flags = little32(bytes, at);
                    SourceItem item{
                        flags & 0xffffffu, flags & 0xff000000u, little32(bytes, at + 4), little32(bytes, at + 8)};
                    if (at == 0) {
                        if (item.type || item.flags || item.offset || item.count) {
                            return invalid(failure, "FF24 TAG0 ITEM zero entry is not its source null slot");
                        }
                    } else if (profile == Profile::physics_reflection && item.flags == 0x40000000u) {
                        if (!item.type || item.type >= document.types.size() || item.offset != 0xffffffffu ||
                            item.count || !document.types[item.type].source_hash) {
                            return invalid(failure, "FF24 TAG0 reflected TYPE ITEM has an invalid source declaration");
                        }
                    } else {
                        if (profile != Profile::cloth && item.flags != 0x10000000u && item.flags != 0x20000000u) {
                            failure = {"unsupported_content", "FF24 physics library TAG0 ITEM flags are unverified"};
                            return false;
                        }
                        const auto extent = property(document, item.type, &SourceType::extent);
                        if (profile != Profile::cloth && item.type && item.type < document.types.size() && !extent) {
                            failure = {
                                "unsupported_content", "FF24 physics library TAG0 DATA ITEM lacks a type layout"};
                            return false;
                        }
                        if (!item.type || item.type >= document.types.size() || !extent || !*extent ||
                            item.offset > document.data.size() ||
                            item.count > (document.data.size() - item.offset) / *extent) {
                            return invalid(failure,
                                std::format(
                                    "FF24 TAG0 ITEM {} type or DATA extent is invalid", at / SourceItem::wire_size));
                        }
                    }
                    document.items.push_back(item);
                }
                return true;
            }
            bool patch_table(ByteSpan bytes) {
                std::size_t at = 0;
                while (range(bytes, at, 4)) {
                    const auto type = little32(bytes, at);
                    at += 4;
                    if (!type) {
                        break;
                    }
                    if (type >= document.types.size() || !range(bytes, at, 4)) {
                        return invalid(failure, "FF24 TAG0 PTCH type or group header is invalid");
                    }
                    const auto count = little32(bytes, at);
                    at += 4;
                    if (count > (bytes.size() - at) / 4) {
                        return invalid(failure, "FF24 TAG0 PTCH group exceeds its source block");
                    }
                    for (std::uint32_t index = 0; index < count; ++index, at += 4) {
                        const auto offset = little32(bytes, at);
                        if (!range(document.data, offset, 8)) {
                            return invalid(failure, "FF24 TAG0 PTCH source slot exceeds DATA");
                        }
                        const auto target = little32(document.data, offset);
                        if (little32(document.data, offset + 4) || !target || target >= document.items.size()) {
                            return invalid(failure, "FF24 TAG0 PTCH target is not a real source ITEM reference");
                        }
                        document.patches.push_back({type, offset, target});
                    }
                }
                if (!padding(bytes, at)) {
                    return false;
                }
                std::ranges::sort(document.patches, {}, &SourcePatch::offset);
                if (std::adjacent_find(
                        document.patches.begin(), document.patches.end(), [](const auto &a, const auto &b) {
                    return a.offset == b.offset;
                }) != document.patches.end()) {
                    return invalid(failure, "FF24 TAG0 PTCH repeats a DATA pointer slot");
                }
                return true;
            }
            bool reference(std::uint32_t type, std::size_t at, std::uint32_t kind, std::size_t width) {
                std::uint32_t target;
                if (width != 8 || !referenced_item(document, std::uint32_t(at), target, failure)) {
                    if (width != 8) {
                        invalid(failure, "FF24 TAG0 source reference has an unsupported width");
                    }
                    return false;
                }
                if (target) {
                    attributed_patches.emplace(std::uint32_t(at));
                    const auto related = property(document, type, &SourceType::related);
                    if (profile != Profile::cloth) {
                        const auto patch = std::ranges::lower_bound(document.patches, at, {}, &SourcePatch::offset);
                        if (patch->type != type) {
                            return invalid(failure, "FF24 TAG0 PTCH source type differs from its declared field type");
                        }
                        const bool reflection_pointer = profile == Profile::physics_reflection && kind == 6 &&
                            related && *related && document.types[*related].name == "hkReflect::Type";
                        if (reflection_pointer || document.items[target].flags == 0x40000000u) {
                            if (!reflection_pointer || document.items[target].flags != 0x40000000u) {
                                return invalid(
                                    failure, "FF24 TAG0 reflection reference does not match its source ITEM");
                            }
                            return true;
                        }
                    }
                    if ((kind == 6 || kind == 8) && related && *related) {
                        auto actual = document.items[target].type;
                        while (actual && actual != *related) {
                            actual = document.types[actual].parent;
                        }
                        if (!actual) {
                            return invalid(failure,
                                "FF24 TAG0 source reference target does not inherit its declared element type");
                        }
                    }
                    if (kind == 3) {
                        const auto &item = document.items[target];
                        if (document.types[item.type].name != "char" || !item.count) {
                            return invalid(failure, "FF24 TAG0 string source does not refer to a nonempty char ITEM");
                        }
                        const auto text = document.data.subspan(item.offset, item.count);
                        if (text.back() != 0 || std::find(text.begin(), text.end() - 1, 0) != text.end() - 1) {
                            return invalid(failure, "FF24 TAG0 source string has invalid original termination");
                        }
                    }
                }
                return true;
            }
            bool value(std::uint32_t type,
                std::size_t at,
                std::size_t owner_begin,
                std::size_t owner_end,
                std::vector<std::uint32_t> &inline_types) {
                if (!check_stop()) {
                    return false;
                }
                const auto *entry = canonical(document, type);
                const auto extent = property(document, type, &SourceType::extent);
                if (!entry || !extent || at < owner_begin || at > owner_end || *extent > owner_end - at) {
                    return invalid(failure, "FF24 TAG0 source member type or inline extent is invalid");
                }
                if (std::find(inline_types.begin(), inline_types.end(), type) != inline_types.end()) {
                    return invalid(failure, "FF24 TAG0 source has a cyclic inline type declaration");
                }
                inline_types.push_back(type);
                const auto flags = *entry->flags;
                const auto kind = flags & 31;
                if (kind == 7 || (kind == 8 && flags >> 8)) {
                    if (kind == 8) {
                        const auto count = (flags >> 8) & 0xffffffffu;
                        const auto related = property(document, type, &SourceType::related);
                        const auto stride =
                            related ? property(document, std::uint32_t(*related), &SourceType::extent) : std::nullopt;
                        if (!related || !stride || !*stride || count > *extent / *stride) {
                            return invalid(failure, "FF24 TAG0 fixed-array source stride is invalid");
                        }
                        for (std::uint64_t index = 0; index < count; ++index) {
                            if (!value(std::uint32_t(*related),
                                    at + index * *stride,
                                    owner_begin,
                                    owner_end,
                                    inline_types)) {
                                return false;
                            }
                        }
                    }
                    for (const auto &field : entry->members) {
                        if (field.offset > *extent) {
                            return invalid(
                                failure, "FF24 TAG0 source member offset exceeds its declared containing extent");
                        }
                        if (!value(field.type, at + field.offset, at, at + *extent, inline_types)) {
                            return false;
                        }
                    }
                    if (entry->parent && !value(entry->parent, at, at, at + *extent, inline_types)) {
                        return false;
                    }
                    if (!entry->interfaces.empty()) {
                        failure = {"unsupported_content", "FF24 TAG0 source inline interface layout is not verified"};
                        return false;
                    }
                } else {
                    ++document.primitive_views;
                    if (kind == 2) {
                        if (*extent != 1) {
                            return invalid(failure, "FF24 TAG0 bool source has an unverified extent");
                        }
                    } else if (kind == 4) {
                        if ((*extent != 1 && *extent != 2 && *extent != 4 && *extent != 8) ||
                            flags >> 10 != *extent * 8) {
                            return invalid(failure, "FF24 TAG0 integer source width differs from its primitive flags");
                        }
                    } else if (kind == 5) {
                        const bool half16 =
                            profile != Profile::cloth && *extent == 2 && flags == 476677 && entry->name == "hkHalf16";
                        if (*extent != 4 && !half16) {
                            return invalid(failure, "FF24 TAG0 floating source has an unverified extent");
                        }
                    } else if (kind == 3 || kind == 6) {
                        if (!reference(type, at, std::uint32_t(kind), std::size_t(*extent))) {
                            return false;
                        }
                    } else if (kind == 8) {
                        if (*extent != 16 || !reference(type, at, std::uint32_t(kind), 8)) {
                            if (*extent != 16) {
                                invalid(failure, "FF24 TAG0 dynamic-array source has an unverified extent");
                            }
                            return false;
                        }
                    } else {
                        failure = {"unsupported_content",
                            std::format("FF24 TAG0 primitive source kind {} is not verified", kind)};
                        return false;
                    }
                }
                inline_types.pop_back();
                return true;
            }
            bool validate_values() {
                std::vector<std::uint32_t> inline_types;
                for (std::size_t id = 1; id < document.items.size(); ++id) {
                    const auto &item = document.items[id];
                    if (profile == Profile::physics_reflection && item.flags == 0x40000000u) {
                        continue;
                    }
                    const auto extent = *property(document, item.type, &SourceType::extent);
                    for (std::uint32_t index = 0; index < item.count; ++index) {
                        const auto at = std::size_t(item.offset) + std::size_t(index) * extent;
                        if (!value(item.type, at, at, at + extent, inline_types)) {
                            return false;
                        }
                        ++document.instances;
                    }
                }
                if (attributed_patches.size() != document.patches.size()) {
                    return invalid(failure, "FF24 TAG0 PTCH includes slots absent from its original reflected members");
                }
                return true;
            }
            ByteSpan blob;
            Profile profile;
            diagnostics::Failure &failure;
            std::stop_token stop;
            SourceDocument document;
            std::map<std::string, ByteSpan, std::less<>> blocks;
            std::vector<std::string_view> type_names, field_names;
            std::set<std::uint32_t> attributed_patches;
        };
    }
    bool read_source(
        ByteSpan blob, Profile profile, SourceDocument &output, diagnostics::Failure &failure, std::stop_token stop) {
        Reader reader(blob, profile, failure, stop);
        return reader.read(output);
    }
    bool read_referenced_physics(ByteSpan blob,
        const SourceDocument &reflection,
        SourceDocument &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Reader reader(blob, Profile::physics_library, failure, stop);
        return reader.read(output, &reflection);
    }
    std::optional<std::uint64_t> type_extent(const SourceDocument &document, std::uint32_t type) {
        return property(document, type, &SourceType::extent);
    }
    std::optional<std::uint64_t> type_format(const SourceDocument &document, std::uint32_t type) {
        return property(document, type, &SourceType::flags);
    }
    std::optional<std::uint64_t> type_related(const SourceDocument &document, std::uint32_t type) {
        return property(document, type, &SourceType::related);
    }
    bool member(const SourceDocument &document,
        std::uint32_t item,
        std::uint32_t index,
        std::string_view name,
        ByteSpan &bytes,
        std::uint32_t &member_type,
        diagnostics::Failure &failure) {
        if (!item || item >= document.items.size() || index >= document.items[item].count) {
            return invalid(failure, "FF24 TAG0 member request is outside its source ITEM");
        }
        const auto &instance = document.items[item];
        const auto instance_extent = property(document, instance.type, &SourceType::extent);
        auto type = instance.type;
        for (std::size_t depth = 0; type && depth < document.types.size(); ++depth) {
            const auto &entry = document.types[type];
            for (const auto &field : entry.members) {
                if (field.name != name) {
                    continue;
                }
                const auto extent = property(document, field.type, &SourceType::extent);
                if (!instance_extent || !extent || field.offset > *instance_extent ||
                    *extent > *instance_extent - field.offset) {
                    return invalid(failure, "FF24 TAG0 requested member exceeds its original source instance");
                }
                const auto at = std::size_t(instance.offset) + std::size_t(index) * *instance_extent + field.offset;
                if (!range(document.data, at, std::size_t(*extent))) {
                    return invalid(failure, "FF24 TAG0 requested member exceeds DATA");
                }
                bytes = document.data.subspan(at, std::size_t(*extent));
                member_type = field.type;
                return true;
            }
            type = entry.parent;
        }
        return invalid(failure, std::format("FF24 TAG0 source lacks required member {}", name));
    }
    bool referenced_item(
        const SourceDocument &document, std::uint32_t offset, std::uint32_t &target, diagnostics::Failure &failure) {
        if (!range(document.data, offset, 8) || little32(document.data, std::size_t(offset) + 4)) {
            return invalid(failure, "FF24 TAG0 source reference is outside DATA or has nonzero upper source bits");
        }
        const auto index = little32(document.data, offset);
        const auto patch = std::ranges::lower_bound(document.patches, offset, {}, &SourcePatch::offset);
        const bool declared = patch != document.patches.end() && patch->offset == offset;
        if ((index && (!declared || index >= document.items.size() || patch->target != index)) ||
            (!index && declared)) {
            return invalid(failure, "FF24 TAG0 source reference disagrees with original ITEM/PTCH declarations");
        }
        target = index;
        return true;
    }
}
