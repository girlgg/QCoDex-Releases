#include "ebx.hpp"
#include "rfl2.hpp"
#include <qcodex/asset/data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <type_traits>

namespace qcodex::asset_readers::frostbite {
    namespace {
        using asset::DataValue;
        using asset::DataFieldState;

        /// @brief 某次共享声明中的实际类型位置，索引仅用于该声明。
        struct Layout {
            const Rfl2Schema *schema;
            std::size_t index;

            const Rfl2Type &type() const {
                return schema->types[index];
            }

            std::span<const Rfl2Field> fields() const {
                return type().field_count
                    ? std::span(schema->fields).subspan(type().first_field, type().field_count)
                    : std::span<const Rfl2Field>();
            }

            std::optional<Layout> child(std::size_t child_index) const {
                if (child_index >= schema->types.size()) {
                    return std::nullopt;
                }
                return Layout{schema, child_index};
            }
        };

        /// @brief 比较字段布局和实际可达的内联、数组及枚举声明；MP/SP 的表索引本身允许不同。
        bool same_layout(Layout left, Layout right) {
            if (left.schema == right.schema && left.index == right.index) {
                return true;
            }
            std::vector<std::pair<Layout, Layout>> pending{{left, right}};
            std::set<std::pair<std::size_t, std::size_t>> compared;
            while (!pending.empty()) {
                const auto [a, b] = pending.back();
                pending.pop_back();
                if (!compared.emplace(a.index, b.index).second) {
                    continue;
                }
                const auto &ta = a.type();
                const auto &tb = b.type();
                if (ta.identity != tb.identity || ta.name_hash != tb.name_hash || ta.size != tb.size ||
                    ta.alignment != tb.alignment || ta.flags != tb.flags || ta.field_count != tb.field_count) {
                    return false;
                }
                const auto fa = a.fields();
                const auto fb = b.fields();
                const auto enum_owner = ((ta.flags >> 5) & 31) == 8;
                for (std::size_t n = 0; n < fa.size(); ++n) {
                    if (fa[n].name_hash != fb[n].name_hash || fa[n].offset != fb[n].offset || fa[n].flags != fb[n].flags) {
                        return false;
                    }
                    const auto kind = fa[n].kind();
                    if (!enum_owner && (kind == 0 || kind == 2 || kind == 8)) {
                        const auto ca = a.child(fa[n].class_ref);
                        const auto cb = b.child(fb[n].class_ref);
                        if (!ca || !cb) {
                            return false;
                        }
                        pending.emplace_back(*ca, *cb);
                    }
                }
            }
            return true;
        }

        /// @brief 类型选择只接受 EFIX 的完整身份；有不同读法的候选交给调用者报告。
        struct ResolvedLayout {
            std::optional<Layout> layout;
            unsigned sources = 0;
            bool ambiguous = false;
        };

        ResolvedLayout resolve_layout(
            const std::array<Rfl2Schema, 2> &schemas, const Ebx &ebx, std::size_t index) {
            if (index >= ebx.types.size() / 16 || index >= ebx.signatures.size() / 4) {
                return {};
            }
            const auto key = hex_bytes(ebx.types.subspan(index * 16, 16)) +
                hex_bytes(ebx.signatures.subspan(index * 4, 4));
            ResolvedLayout result;
            for (std::size_t profile = 0; profile < schemas.size(); ++profile) {
                const auto &schema = schemas[profile];
                const auto [begin, end] = schema.by_identity.equal_range(key);
                for (auto at = begin; at != end; ++at) {
                    const Layout candidate{&schema, at->second};
                    if (result.layout && !same_layout(*result.layout, candidate)) {
                        return {{}, 0, true};
                    }
                    result.layout = candidate;
                    result.sources |= 1u << profile;
                }
            }
            return result;
        }

        std::size_t field_width(unsigned kind, std::optional<Layout> layout) {
            switch (kind) {
            case 2:
                return layout ? layout->type().size : 0;
            case 10:
            case 11:
            case 12:
                return 1;
            case 13:
            case 14:
                return 2;
            case 8:
            case 15:
            case 16:
            case 19:
                return 4;
            case 3:
            case 7:
            case 17:
            case 18:
            case 20:
            case 23:
            case 25:
            case 28:
                return 8;
            case 21:
            case 26:
                return 16;
            case 22:
                return 20;
            default:
                return 0;
            }
        }

        template<class Word> std::int64_t signed_value(View bytes, std::size_t at) {
            return std::bit_cast<std::make_signed_t<Word>>(little<Word>(bytes, at));
        }

        void raw_diagnostic(DataValue &value, std::string code, localization::Text reason) {
            value.state = value.encoding && value.encoding->size() ? DataFieldState::unknown_bytes
                                                                   : DataFieldState::unknown_use;
            value.value = asset::DataRawRange{value.encoding ? value.encoding->size() : 0};
            value.diagnostic = asset::DataDiagnostic{std::move(code), std::move(reason)};
        }

        /// @brief 一次原始 EBX 数据投影，所有外部读取都计入当前来源租约。
        class RecordFields {
        public:
            RecordFields(ContentRead &read, const asset::AssetRef &owner, const Ebx &ebx,
                const std::array<Rfl2Schema, 2> &schemas)
                : read(read), owner(owner), ebx(ebx), schemas(schemas) {}

            bool build(DataValue &output, diagnostics::Failure &failure) {
                if (ebx.objects.empty()) {
                    return invalid_content(failure, "EBX raw asset has no declared root");
                }
                DataValue root;
                const auto at = ebx.object(0);
                link_index.emplace(at, 0);
                link_objects.push_back(at);
                if (!object(at, root, failure)) {
                    return false;
                }
                auto targets = std::make_shared<std::vector<asset::DataLocalTarget>>();
                targets->push_back({{}, root});
                for (std::size_t n = 1; n < link_objects.size(); ++n) {
                    DataValue target;
                    if (!object(link_objects[n], target, failure)) {
                        return false;
                    }
                    targets->push_back({{}, std::move(target)});
                }
                root.local_targets = std::move(targets);
                output = std::move(root);
                return true;
            }

        private:
            std::shared_ptr<asset::DataEncoding> encoding(std::size_t at,
                std::size_t offset, std::size_t size, std::string format) const {
                auto result = std::make_shared<asset::DataEncoding>();
                result->offset = offset;
                result->position = asset::DataPosition{0, at, true};
                result->format = std::move(format);
                result->bytes.assign(ebx.bytes.begin() + at, ebx.bytes.begin() + at + size);
                return result;
            }

            bool object(std::size_t at, DataValue &output, diagnostics::Failure &failure) {
                const auto index = little<std::uint16_t>(ebx.bytes, at);
                const auto resolved = resolve_layout(schemas, ebx, index);
                DataValue::Object identity{{"type_guid", {ebx.type(at)}}, {"signature", {ebx.signature(at)}}};
                if (!resolved.layout) {
                    DataValue diagnostic;
                    raw_diagnostic(diagnostic,
                        resolved.ambiguous ? "ambiguous_ebx_layout" : "missing_ebx_layout",
                        resolved.ambiguous ? "Shared descriptions disagree for this EBX object"
                                           : "No exact RFL2 description for this EBX object");
                    identity.push_back({"layout", std::move(diagnostic)});
                    output.value = std::move(identity);
                    return true;
                }
                const auto layout = *resolved.layout;
                identity.push_back({"name_hash", {std::format("0x{:08x}", layout.type().name_hash)}});
                if (resolved.sources & 1) {
                    identity.push_back({"mp_rfl2_sha256", {schemas[0].sha256}});
                }
                if (resolved.sources & 2) {
                    identity.push_back({"sp_rfl2_sha256", {schemas[1].sha256}});
                }
                if (!members(layout, at, 0, identity, failure)) {
                    return false;
                }
                output.value = std::move(identity);
                return true;
            }

            bool members(Layout layout, std::size_t start, unsigned depth,
                DataValue::Object &output, diagnostics::Failure &failure) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (depth >= 64 || !contains(ebx.bytes.first(ebx.data_end), start, layout.type().size)) {
                    return invalid_content(failure, "EBX inline structure exceeds its declared range");
                }
                for (const auto &field : layout.fields()) {
                    const auto child = layout.child(field.class_ref);
                    const auto label = std::format("0x{:08x}", field.name_hash);
                    DataValue value;
                    if (field.flags == 0) {
                        if (!child || child->type().size > layout.type().size) {
                            return invalid_content(failure, "RFL2 base structure exceeds its derived record");
                        }
                        DataValue::Object base;
                        if (!members(*child, start, depth + 1, base, failure)) {
                            return false;
                        }
                        value.value = std::move(base);
                    } else {
                        const auto kind = field.kind();
                        const auto category = field.category();
                        const auto width = category == 4 ? 8 : field_width(kind, child);
                        if (field.offset > layout.type().size || width > layout.type().size - field.offset) {
                            return invalid_content(failure, "RFL2 field exceeds its declaring structure");
                        }
                        const auto at = start + field.offset;
                        if (category == 4) {
                            if (!array(kind, child, at, field.offset, depth + 1, value, failure)) {
                                return false;
                            }
                        } else if (category == 0 && width) {
                            if (!scalar(kind, child, at, field.offset, width, depth + 1, value, failure)) {
                                return false;
                            }
                        } else {
                            value.encoding = encoding(at, field.offset, 0, "EBX field");
                            raw_diagnostic(value, "unsupported_ebx_field", "The RFL2 field encoding is not supported");
                        }
                    }
                    output.push_back({label, std::move(value)});
                }
                return true;
            }

            bool array(unsigned kind, std::optional<Layout> element, std::size_t at, std::size_t offset,
                unsigned depth, DataValue &output, diagnostics::Failure &failure) {
                output.encoding = encoding(at, offset, 8, "EBX array slot");
                EbxArrayExtent extent;
                if (!ebx.array_extent(at, extent, failure)) {
                    return false;
                }
                if (extent.count && (kind == 2 || kind == 8)) {
                    const auto index = little<std::uint16_t>(extent.declaration, 14);
                    if (index != 0xffff) {
                        const auto resolved = resolve_layout(schemas, ebx, index);
                        if (!resolved.layout) {
                            raw_diagnostic(output, "unresolved_ebx_array_element",
                                "The EBXX element lacks a unique compatible RFL2 description");
                            return true;
                        }
                        element = resolved.layout;
                    }
                }
                const auto stride = field_width(kind, element);
                auto rule = std::make_shared<asset::DataReadRule>();
                rule->count = extent.count;
                rule->count_width = 4;
                rule->stride = stride;
                rule->offset_base = "EBXD";
                if (extent.start) {
                    rule->target = asset::DataPosition{0, extent.start, true};
                }
                output.read_rule = std::move(rule);
                if (!extent.count) {
                    output.value = DataValue::Array{};
                    return true;
                }
                if (!stride) {
                    raw_diagnostic(output, "unsupported_ebx_array_element", "The RFL2 array element width is unknown");
                    return true;
                }
                if (!contains(ebx.bytes.first(ebx.data_end), extent.start, std::uint64_t{extent.count} * stride)) {
                    return invalid_content(failure, "RFL2 array elements exceed EBXD");
                }
                if (depth >= 64 || extent.count > remaining_elements) {
                    raw_diagnostic(output, "ebx_array_projection_limit", "The array exceeds this expansion budget");
                    return true;
                }
                remaining_elements -= extent.count;
                DataValue::Array elements;
                elements.reserve(extent.count);
                for (std::size_t n = 0; n < extent.count; ++n) {
                    if (read.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    DataValue item;
                    if (!scalar(kind, element, extent.start + n * stride, 0, stride, depth + 1, item, failure)) {
                        return false;
                    }
                    elements.push_back(std::move(item));
                }
                output.value = std::move(elements);
                return true;
            }

            bool scalar(unsigned kind, std::optional<Layout> layout, std::size_t at, std::size_t offset,
                std::size_t width, unsigned depth, DataValue &output, diagnostics::Failure &failure) {
                auto source = encoding(at, offset, width, std::format("EBX kind {}", kind));
                output.encoding = source;
                switch (kind) {
                case 2: {
                    DataValue::Object fields;
                    if (!members(*layout, at, depth + 1, fields, failure)) {
                        return false;
                    }
                    output.value = std::move(fields);
                    break;
                }
                case 3:
                    return pointer(at, output, failure);
                case 7: {
                    const auto relative = signed_value<std::uint32_t>(ebx.bytes, at);
                    if (relative == 0 || relative == -1) {
                        output.value = relative;
                    } else {
                        std::string_view text;
                        if (!ebx.string(at, text, failure)) {
                            return false;
                        }
                        output.value = std::string(text);
                    }
                    break;
                }
                case 8: {
                    const auto number = little<std::uint32_t>(ebx.bytes, at);
                    std::string name;
                    if (layout) {
                        for (const auto &field : layout->fields()) {
                            if (field.offset == number) {
                                if (!name.empty()) {
                                    name += " / ";
                                }
                                name += std::format("0x{:08x}", field.name_hash);
                            }
                        }
                    }
                    if (name.empty()) {
                        output.value = signed_value<std::uint32_t>(ebx.bytes, at);
                    } else {
                        output.value = asset::DataSymbol{number, std::move(name)};
                    }
                    break;
                }
                case 10:
                    if (ebx.bytes[at] > 1) {
                        raw_diagnostic(output, "unverified_ebx_bool", "The Boolean storage byte is not 0 or 1");
                    } else {
                        output.value = ebx.bytes[at] != 0;
                    }
                    break;
                case 11:
                    output.value = signed_value<std::uint8_t>(ebx.bytes, at);
                    break;
                case 12:
                    output.value = std::uint64_t{ebx.bytes[at]};
                    break;
                case 13:
                    output.value = signed_value<std::uint16_t>(ebx.bytes, at);
                    break;
                case 14:
                    output.value = std::uint64_t{little<std::uint16_t>(ebx.bytes, at)};
                    break;
                case 15:
                    output.value = signed_value<std::uint32_t>(ebx.bytes, at);
                    break;
                case 16:
                    output.value = std::uint64_t{little<std::uint32_t>(ebx.bytes, at)};
                    break;
                case 17:
                    output.value = signed_value<std::uint64_t>(ebx.bytes, at);
                    break;
                case 18:
                    output.value = little<std::uint64_t>(ebx.bytes, at);
                    break;
                case 19:
                case 20: {
                    const auto value = kind == 19
                        ? double(std::bit_cast<float>(little<std::uint32_t>(ebx.bytes, at)))
                        : std::bit_cast<double>(little<std::uint64_t>(ebx.bytes, at));
                    if (std::isfinite(value)) {
                        output.value = value;
                    } else {
                        raw_diagnostic(output, "nonfinite_ebx_float", "The field contains nonfinite float bits");
                    }
                    break;
                }
                case 21:
                case 22:
                    output.value = hex_bytes(ebx.bytes.subspan(at, width));
                    break;
                case 23: {
                    const auto token = little<std::uint64_t>(ebx.bytes, at);
                    if (!token) {
                        output.value = token;
                        output.state = DataFieldState::empty_reference;
                        return true;
                    }
                    std::string key;
                    if (!ebx.resource(at, key, failure)) {
                        return false;
                    }
                    return external(key, {}, token, output, failure);
                }
                default:
                    raw_diagnostic(output, "unsupported_ebx_field", "The RFL2 field encoding is not supported");
                    break;
                }
                return true;
            }

            bool pointer(std::size_t at, DataValue &output, diagnostics::Failure &failure) {
                const auto token = little<std::uint32_t>(ebx.bytes, at);
                if (!token) {
                    output.value = std::uint64_t{token};
                    output.state = DataFieldState::empty_reference;
                    return true;
                }
                if (token & 1u) {
                    View pair;
                    if (!ebx.external(at, pair, failure)) {
                        return false;
                    }
                    return external(hex_bytes(pair.first(16)), pair.last(16), token, output, failure);
                }
                std::size_t target;
                if (!ebx.internal(at, target, failure)) {
                    return false;
                }
                const auto [found, inserted] = link_index.emplace(target, link_objects.size());
                if (inserted) {
                    link_objects.push_back(target);
                }
                output.value = asset::DataLocalLink{found->second, std::format("EBX object at 0x{:x}", target), token};
                return true;
            }

            bool external(std::string key, View instance, std::uint64_t token,
                DataValue &output, diagnostics::Failure &failure) {
                const auto guid = hex_bytes(instance);
                const auto cache_key = key + guid;
                auto found = references.find(cache_key);
                if (found == references.end()) {
                    ExternalReference ref;
                    Body body;
                    diagnostics::Failure issue;
                    if (!read.body(owner, {}, key, body, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        ref.issue = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
                    } else {
                        if (!instance.empty()) {
                            Ebx target;
                            std::size_t object_at;
                            if (!target.parse(body.bytes, failure)) {
                                return false;
                            }
                            if (target.objects.empty() || hex_bytes(target.file_guid) != key ||
                                body.ref.type_id != "native:frostbite:ebx:" + target.type(target.object(0))) {
                                return invalid_content(failure, "EBX external reference has a different file identity");
                            }
                            if (!target.export_object(instance, object_at, issue)) {
                                ref.issue = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
                            } else {
                                ref.member = object_at != target.object(0);
                            }
                        } else if (!body.ref.type_id.starts_with("native:frostbite:res:")) {
                            return invalid_content(failure, "EBX ResourceRef does not identify a RES occurrence");
                        }
                        ref.asset = std::make_shared<const asset::AssetRef>(std::move(body.ref));
                    }
                    found = references.emplace(cache_key, std::move(ref)).first;
                }
                const auto &ref = found->second;
                if (ref.issue) {
                    output.value = asset::DataSymbol{token, key + (guid.empty() ? "" : " / " + guid)};
                    output.state = DataFieldState::unbound_reference;
                    output.diagnostic = ref.issue;
                } else if (ref.member) {
                    output.summary = asset::DataSymbol{token, key + " / " + guid};
                    output.value = DataValue::Object{{"owning_asset", {ref.asset}}, {"export_guid", {guid}}};
                } else {
                    output.value = ref.asset;
                }
                return true;
            }

            struct ExternalReference {
                std::shared_ptr<const asset::AssetRef> asset;
                std::optional<asset::DataDiagnostic> issue;
                bool member = false;
            };

            ContentRead &read;
            const asset::AssetRef &owner;
            const Ebx &ebx;
            const std::array<Rfl2Schema, 2> &schemas;
            std::map<std::size_t, std::size_t> link_index;
            std::vector<std::size_t> link_objects;
            std::unordered_map<std::string, ExternalReference> references;
            std::size_t remaining_elements = 262144;
        };
    }

    bool rfl2_record_type(std::string_view type) {
        constexpr std::string_view prefix = "native:frostbite:ebx:";
        return type.starts_with(prefix) && type.size() == prefix.size() + 32 &&
            std::ranges::all_of(type.substr(prefix.size()), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            });
    }

    bool read_rfl2_record(ContentRead &read, const asset::AssetRef &owner,
        const Ebx &ebx, asset::DataValue &output, diagnostics::Failure &failure) {
        std::array<Rfl2Schema, 2> schemas;
        return read_rfl2_schemas(read, schemas, failure) && RecordFields(read, owner, ebx, schemas).build(output, failure);
    }
}
