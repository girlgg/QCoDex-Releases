#include "physics_asset.hpp"
#include "physics_library.hpp"
#include <qcodex/asset_readers/iw_fastfile/tag0_data.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <cmath>
#include <format>
#include <numeric>

namespace qcodex::asset_readers::ff24::native::physics_asset {
    namespace {
        using namespace iw_fastfile;
        using asset::DataValue;
        using asset::Vec3;

        /// @brief 05B4E740 的原 u16 左移 16 位读取确认 S1E8M7；源值仍显示原位模式。
        constexpr std::string_view half_encoding = "hkHalf16 bits LE (S1E8M7)";

        /// @brief 05B730D0 以原 u8 索引 256 个 u16 项，05E6A840 确认读取规则；不转换源值。
        constexpr std::string_view ufloat8_encoding = "hkUFloat8 code (u8 table index)";

        constexpr std::string_view verified_reflection_sha256 =
            "28d44652dde6a159ba6a3ea1b05685ca95f6ccd2dfa5c892e9d5bcd30f50dd20";

        constexpr SourceWord item_layout[] = {
            {"type_and_flags", 0, 4, "u32 LE", true}, {"data_offset", 4, 4, "u32 LE", true}, {"count", 8, 4, "u32 LE"}};

        /// @brief 已核验的 HavokPhysicsAsset TYPE8 根及其 CRC 查找数组，消费见 0x296B720。
        constexpr std::size_t physics_root_size = 528;

        bool physics_root(ByteSpan data, ByteSpan items, ByteSpan reflection) {
            return data.size() >= physics_root_size && items.size() >= 2 * tag0::SourceItem::wire_size &&
                reflection.size() == 24 && data_word(reflection.first(8)) == 0x3b16a18389821f1a &&
                std::ranges::all_of(reflection.subspan(8),
                    [](auto byte) {
                return byte == 0;
            }) &&
                data_word(items.subspan(12, 4)) == 0x10000008 && data_word(items.subspan(16, 4)) == 0 &&
                data_word(items.subspan(20, 4)) == 1;
        }

        /// @brief TCRF 0x3b16a18389821f1a 下的源槽及其 ITEM 视图。
        struct PatchedSlot {
            std::uint32_t type, item;
            asset::DataField field;
        };
        using PatchedSlots = std::map<std::size_t, PatchedSlot>;

        /** @brief 展开与该 TCRF 的 TYPE 声明相符的系统、刚体和凸体，使用 PTCH 与 ITEM 的实存索引。
         * @note ITEM 计数与 hkArray 里的原始 m_size 各自保留。所有偏移以 TAG0 起点为基准。
         */
        struct PhysicsItems {
            ByteSpan data, items;
            std::size_t base;
            const PatchedSlots &slots;
            std::vector<asset::DataLocalTarget> &targets;
            std::stop_token stop;

            ByteSpan records(std::uint32_t item, std::uint32_t type, std::size_t width, bool single = false) const {
                const auto row = items.subspan(std::size_t(item) * tag0::SourceItem::wire_size, 12);
                const auto offset = data_word(row.subspan(4, 4));
                const auto count = data_word(row.last(4));
                if (data_word(row.first(4)) != type || offset < physics_root_size || offset > data.size() ||
                    (single && count != 1) || count > (data.size() - offset) / width) {
                    return {};
                }
                return data.subspan(offset, count * width);
            }

            DataValue::Object *reference(DataValue &field, std::size_t at, std::uint32_t type) const {
                const auto patch = slots.find(at);
                if (patch == slots.end()) {
                    if (data_word(field.encoding->bytes) == 0) {
                        field.value = std::monostate{};
                    }
                    return nullptr;
                }
                if (patch->second.type != type) {
                    return nullptr;
                }
                const auto &link = std::get<asset::DataLocalLink>(patch->second.field.data.value);
                field.value = link;
                return std::get_if<DataValue::Object>(&targets[link.index].view.value);
            }

            void name(DataValue &field, std::size_t at) const {
                if (auto *target = reference(field, at, 15)) {
                    const auto text = records(slots.at(at).item, 0x20000119, 1); // char TYPE281
                    if (!text.empty() && std::ranges::find(text, 0) == text.end() - 1) {
                        target->push_back({"Text",
                            with_encoding({std::string(reinterpret_cast<const char *>(text.data()), text.size() - 1)},
                                base + (text.data() - data.data()),
                                "CString",
                                text)});
                    }
                }
            }

            DataValue hull(ByteSpan raw, std::size_t at) const {
                constexpr SourceWord descriptor[] = {{"offset", 0, 4, "i32 LE"}, {"size", 4, 4, "i32 LE"}};
                constexpr SourceWord vector[] = {
                    {"x", 0, 4, "f32 LE"}, {"y", 4, 4, "f32 LE"}, {"z", 8, 4, "f32 LE"}, {"w", 12, 4, "f32 LE"}};
                constexpr SourceWord face[] = {
                    {"firstIndex", 0, 2, "u16 LE"}, {"numIndices", 2, 1, "u8"}, {"minHalfAngle", 3, 1, "u8"}};
                constexpr SourceWord edge[] = {
                    {"faceIndex", 0, 2, "u16 LE"}, {"edgeIndex", 2, 1, "u8"}, {"padding", 3, 1, "u8", true}};
                constexpr SourceWord index[] = {{"index", 0, 1, "u8"}};
                const struct {
                    std::string_view name;
                    std::uint32_t type;
                    std::size_t width;
                    std::span<const SourceWord> fields;
                } arrays[] = {{"vertices", 731, 12, std::span(vector).first(3)},
                    {"planes", 55, 16, vector},
                    {"faces", 966, 4, face},
                    {"indices", 129, 1, index},
                    {"faceLinks", 964, 4, edge},
                    {"vertexEdges", 964, 4, edge}};
                DataValue::Object fields;
                for (std::size_t i = 0; i < std::size(arrays); ++i) {
                    const auto &[name, type, width, layout] = arrays[i];
                    const auto wire = raw.subspan(i * 8, 8);
                    const auto slot = at + i * 8;
                    auto members = source_words(wire, descriptor, base + slot);
                    const auto delta =
                        std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(wire.first(4))));
                    const auto count = data_word(wire.last(4));
                    const auto first = static_cast<std::int64_t>(slot) + delta;
                    if (delta && count && first >= 0 && std::uint64_t(first) < data.size()) {
                        for (std::size_t entry = 12; entry < items.size(); entry += 12) {
                            const auto row = items.subspan(entry, 12);
                            if (data_word(row.subspan(4, 4)) != std::uint64_t(first) ||
                                data_word(row.last(4)) != count) {
                                continue;
                            }
                            const auto bytes =
                                records(static_cast<std::uint32_t>(entry / 12), 0x20000000 | type, width);
                            if (!bytes.empty() && !stop.stop_requested()) {
                                members.push_back({"Elements",
                                    source_records(bytes,
                                        base + first,
                                        width,
                                        [&](ByteSpan row_bytes, std::size_t row_at) -> DataValue {
                                    return {source_words(row_bytes, layout, row_at)};
                                })});
                                break;
                            }
                        }
                    }
                    fields.push_back(
                        {std::string(name), with_encoding({std::move(members)}, base + slot, "hkRelArrayView", wire)});
                }
                return {std::move(fields)};
            }

            void shape(DataValue &field, std::size_t at) const {
                auto *target = reference(field, at, 432);
                if (!target) {
                    return;
                }
                const auto raw = records(slots.at(at).item, 0x10000087, 120, true); // hknpConvexShape TYPE135
                if (raw.empty()) {
                    return;
                }
                constexpr SourceWord layout[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                    {"refCount", 16, 8, "u64 LE"},
                    {"type", 24, 1, "u8"},
                    {"dispatchType", 25, 1, "u8"},
                    {"flags", 26, 2, "u16 LE", true},
                    {"numShapeKeyBits", 28, 1, "u8"},
                    {"convexRadius", 32, 4, "f32 LE"},
                    {"userData", 40, 8, "u64 LE", true},
                    {"properties", 48, 16, "hknpShapeProperties"},
                    {"hull", 64, 48, "hknpConvexHull"},
                    {"maxAllowedPenetration", 112, 2, half_encoding, true}};
                const auto offset = std::size_t(raw.data() - data.data());
                auto fields = source_words(raw, layout, base + offset);
                std::ranges::find(fields, "hull", &asset::DataField::name)->data.value =
                    hull(raw.subspan(64, 48), offset + 64).value;
                target->push_back(
                    {"hknpConvexShape", with_encoding({std::move(fields)}, base + offset, "hknpConvexShape", raw)});
            }

            DataValue body(ByteSpan raw, std::size_t at) const {
                constexpr SourceWord layout[] = {{"shape", 0, 8, "ITEM index LE", true},
                    {"flags", 8, 4, "u32 LE", true},
                    {"collisionCntrl", 12, 2, "u16 LE", true},
                    {"collisionFilterInfo", 16, 4, "u32 LE", true},
                    {"materialId", 20, 2, "u16 LE"},
                    {"qualityId", 22, 1, "u8"},
                    {"name", 24, 8, "ITEM index LE", true},
                    {"userData", 32, 8, "u64 LE", true},
                    {"motionType", 40, 1, "u8"},
                    {"position", 48, 16, "hkVector4"},
                    {"orientation", 64, 16, "hkQuaternion"},
                    {"linearVelocity", 80, 16, "hkVector4"},
                    {"angularVelocity", 96, 16, "hkVector4"},
                    {"mass", 112, 4, "f32 LE"},
                    {"massDistribution", 120, 8, "ITEM index LE", true},
                    {"dragProperties", 128, 8, "ITEM index LE", true},
                    {"motionPropertiesId", 136, 2, "u16 LE"},
                    {"desiredBodyIndex", 140, 4, "hknpBodyIndex LE", true},
                    {"motionId", 144, 4, "u32 LE"},
                    {"collisionLookAheadDistance", 148, 4, "f32 LE"},
                    {"localFrame", 152, 8, "ITEM index LE", true},
                    {"activationPriority", 160, 1, "i8"},
                    {"extraFlags", 176, 4, "u32 LE", true},
                    {"attachedBody", 180, 4, "i32 LE"}};
                constexpr SourceWord vector[] = {
                    {"x", 0, 4, "f32 LE"}, {"y", 4, 4, "f32 LE"}, {"z", 8, 4, "f32 LE"}, {"w", 12, 4, "f32 LE"}};
                auto fields = source_words(raw, layout, at);
                for (auto &field : fields) {
                    const auto offset = *field.data.encoding->offset - at;
                    if (offset == 0) {
                        shape(field.data, at - base);
                    } else if (offset == 24) {
                        name(field.data, at + offset - base);
                    } else if (offset >= 48 && offset <= 96 && offset % 16 == 0) {
                        field.data.value = source_words(raw.subspan(offset, 16), vector, at + offset);
                    } else if (offset == 120 || offset == 128 || offset == 152) {
                        reference(field.data, at + offset - base, offset == 120 ? 861 : offset == 128 ? 859 : 832);
                    }
                }
                return {std::move(fields)};
            }

            void system() const {
                const auto patch = slots.find(8);
                if (patch == slots.end()) {
                    return;
                }
                const auto raw = records(patch->second.item, 0x1000000a, 136, true);
                auto root_link = patch->second.field.data;
                auto *target = reference(root_link, 8, 9);
                if (!target || raw.empty()) {
                    return;
                }
                constexpr SourceWord layout[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                    {"refCount", 16, 8, "u64 LE"},
                    {"materials", 24, 16, "hkArray"},
                    {"motionProperties", 40, 16, "hkArray"},
                    {"bodyCinfos", 56, 16, "hkArray"},
                    {"constraintCinfos", 72, 16, "hkArray"},
                    {"name", 88, 8, "ITEM index LE", true},
                    {"constraintGroupCInfo", 96, 40, "hknpConstraintGroupCinfo"}};
                constexpr SourceWord array[] = {{"m_data", 0, 8, "ITEM index LE", true},
                    {"m_size", 8, 4, "i32 LE"},
                    {"m_capacityAndFlags", 12, 4, "i32 LE", true}};
                const auto offset = std::size_t(raw.data() - data.data());
                auto fields = source_words(raw, layout, base + offset);
                constexpr std::uint32_t array_types[] = {45, 48, 493, 484};
                for (auto &field : fields) {
                    const auto member = *field.data.encoding->offset - base - offset;
                    const auto slot = offset + member;
                    if (member >= 24 && member <= 72) {
                        auto members = source_words(raw.subspan(member, 16), array, base + slot);
                        auto *array_target = reference(members.front().data, slot, array_types[(member - 24) / 16]);
                        if (member == 56 && array_target) {
                            const auto bodies =
                                records(slots.at(slot).item, 0x200001ee, 192); // ExtendedBodyCinfo TYPE494
                            if (!bodies.empty() && !stop.stop_requested()) {
                                auto elements = source_records(bodies,
                                    base + (bodies.data() - data.data()),
                                    192,
                                    [&](ByteSpan row, std::size_t at) -> DataValue {
                                    return stop.stop_requested() ? DataValue{} : body(row, at);
                                });
                                array_target->push_back({"Elements", std::move(elements)});
                            }
                        }
                        field.data.value = std::move(members);
                    } else if (member == 88) {
                        name(field.data, slot);
                    }
                }
                target->push_back({"hknpPhysicsSystemData",
                    with_encoding({std::move(fields)}, base + offset, "hknpPhysicsSystemData", raw)});
            }
        };

        /** @brief 保留 PTCH 分组和源顺序，并核验每个 DATA 槽中实际存储的 ITEM 索引。 */
        bool patch_fields(ByteSpan payload,
            const Tag0Block &data_block,
            const Tag0Block &items_block,
            const Tag0Block &patch_block,
            ByteSpan reflection,
            Tag0Views &views,
            std::vector<asset::DataLocalTarget> &targets,
            std::stop_token stop) {
            constexpr SourceWord group_layout[] = {{"type", 0, 4, "u32 LE"}, {"count", 4, 4, "u32 LE"}};
            constexpr SourceWord slot_layout[] = {{"item_index", 0, 8, "u64 LE", true}};
            const auto data = data_block.content(payload);
            const auto items = items_block.content(payload);
            const auto patches = patch_block.content(payload);
            const bool named_root = physics_root(data, items, reflection);
            constexpr auto stride = tag0::SourceItem::wire_size;
            PatchedSlots slots;
            std::vector<asset::DataLocalTarget> pending_targets;
            DataValue::Object groups;
            std::size_t at = 0;
            while (patches.size() - at >= 4 && data_word(patches.subspan(at, 4))) {
                if (stop.stop_requested() || patches.size() - at < 8) {
                    return false;
                }
                const auto count = data_word(patches.subspan(at + 4, 4));
                const auto patch_type = static_cast<std::uint32_t>(data_word(patches.subspan(at, 4)));
                if (count > (patches.size() - at - 8) / 4) {
                    return false;
                }
                const auto base = patch_block.content_offset() + at;
                const auto group_size = static_cast<std::size_t>(8 + count * 4);
                auto fields = source_words(patches.subspan(at, 8), group_layout, base);
                for (std::size_t i = 8; i < group_size; i += 4) {
                    const auto raw_offset = patches.subspan(at + i, 4);
                    const auto offset = static_cast<std::size_t>(data_word(raw_offset));
                    if (offset > data.size() || data.size() - offset < 8 || slots.contains(offset) ||
                        stop.stop_requested()) {
                        return false;
                    }
                    const auto raw_slot = data.subspan(offset, 8);
                    const auto index = data_word(raw_slot);
                    if (!index || index >= items.size() / stride) {
                        return false;
                    }
                    const auto item = index * stride;
                    const auto type = data_word(items.subspan(item, 4));
                    const auto target_offset = data_word(items.subspan(item + 4, 4));
                    const auto flags = type & 0xff000000u;
                    if (!(type & 0xffffffu) || (flags != 0x10000000u && flags != 0x20000000u) ||
                        target_offset >= data.size()) {
                        return false;
                    }
                    const auto absolute = data_block.content_offset() + offset;
                    auto slot = source_words(raw_slot, slot_layout, absolute);
                    auto item_view =
                        source_words(items.subspan(item, stride), item_layout, items_block.content_offset() + item);
                    if (named_root && offset == 8 && type == 0x1000000a) {
                        slot.front().name = "physicsSystemData";
                    }
                    if (named_root && type == 0x20000007) {
                        constexpr std::pair<std::size_t, std::string_view> lookups[] = {
                            {0x18, "bodyQualityNameCRCLookup"},
                            {0x28, "materialNameCRCLookup"},
                            {0x38, "motionPropertiesNameCRCLookup"}};
                        const auto lookup = std::ranges::find_if(lookups, [offset](const auto &entry) {
                            return entry.first == offset;
                        });
                        const auto elements = data_word(items.subspan(item + 8, 4));
                        if (lookup != std::end(lookups) && elements <= (data.size() - target_offset) / 4) {
                            slot.front().name = lookup->second;
                            const auto bytes = data.subspan(target_offset, elements * 4);
                            item_view.push_back({"Elements",
                                source_records(bytes,
                                    data_block.content_offset() + target_offset,
                                    4,
                                    [](ByteSpan wire, std::size_t at) -> DataValue {
                                constexpr SourceWord crc[] = {{"nameCRC32", 0, 4, "u32 LE", true}};
                                return {source_words(wire, crc, at)};
                            })});
                        }
                    }
                    bind_source_slot(
                        slot.front(), pending_targets, std::format("ITEM [{}]", index), {std::move(item_view)});
                    asset::DataField field{
                        "data_offset", with_encoding({asset::DataSymbol{offset, {}}}, base + i, "u32 LE", raw_offset)};
                    bind_source_slot(field, pending_targets, std::format("DATA +0x{:x}", offset), {slot});
                    fields.push_back(std::move(field));
                    slots.emplace(
                        offset, PatchedSlot{patch_type, static_cast<std::uint32_t>(index), std::move(slot.front())});
                }
                groups.push_back(
                    {"Group", with_encoding({std::move(fields)}, base, "PTCH group", patches.subspan(at, group_size))});
                at += group_size;
            }
            if (at < patches.size()) {
                const auto tail = patches.subspan(at);
                if (std::ranges::any_of(tail, [](auto byte) {
                    return byte != 0;
                })) {
                    return false;
                }
                groups.push_back(source_range("Bytes", patch_block.content_offset() + at, tail));
            }
            const auto project_range = [&](std::size_t cursor, std::size_t end, DataValue::Object &fields) {
                for (auto slot = slots.lower_bound(cursor); slot != slots.end() && slot->first < end; ++slot) {
                    const auto offset = slot->first;
                    if (offset < cursor || end - offset < 8) {
                        return false;
                    }
                    if (offset > cursor) {
                        fields.push_back(source_range(
                            "Bytes", data_block.content_offset() + cursor, data.subspan(cursor, offset - cursor)));
                    }
                    fields.push_back(std::move(slot->second.field));
                    cursor = offset + 8;
                }
                if (cursor < end) {
                    fields.push_back(source_range(
                        "Bytes", data_block.content_offset() + cursor, data.subspan(cursor, end - cursor)));
                }
                return true;
            };
            DataValue::Object fields;
            if (named_root) {
                PhysicsItems{data, items, data_block.content_offset(), slots, pending_targets, stop}.system();
                DataValue::Object root_fields;
                if (!project_range(0, physics_root_size, root_fields)) {
                    return false;
                }
                fields.push_back({"HavokPhysicsAsset",
                    with_encoding({std::move(root_fields)},
                        data_block.content_offset(),
                        "HavokPhysicsAsset",
                        data.first(physics_root_size))});
            }
            if (!project_range(named_root ? physics_root_size : 0, data.size(), fields)) {
                return false;
            }
            views.emplace(data_block.offset, DataValue{std::move(fields)});
            views.emplace(patch_block.offset, DataValue{std::move(groups)});
            targets = std::move(pending_targets);
            return true;
        }

        float scalar(ByteSpan bytes, std::size_t offset) {
            const auto word = std::uint32_t(bytes[offset]) | (std::uint32_t(bytes[offset + 1]) << 8) |
                (std::uint32_t(bytes[offset + 2]) << 16) | (std::uint32_t(bytes[offset + 3]) << 24);
            return std::bit_cast<float>(word);
        }

        bool invalid(diagnostics::Failure &failure, std::string_view field) {
            failure = {"invalid_content", "Invalid FF24 collision " + std::string(field)};
            return false;
        }

        bool reference(const tag0::SourceDocument &doc,
            std::uint32_t item,
            std::uint32_t index,
            std::string_view member,
            std::uint32_t &target,
            diagnostics::Failure &failure) {
            ByteSpan value;
            std::uint32_t type;
            if (!tag0::member(doc, item, index, member, value, type, failure)) {
                return false;
            }
            if (value.size() < 8) {
                return invalid(failure, member);
            }
            const auto offset = static_cast<std::uint32_t>(value.data() - doc.data.data());
            if (!tag0::referenced_item(doc, offset, target, failure)) {
                return false;
            }
            if (target) {
                const auto patch = std::ranges::lower_bound(doc.patches, offset, {}, &tag0::SourcePatch::offset);
                if (patch->type != type) {
                    return invalid(failure, member);
                }
            }
            return true;
        }

        /** @brief hkRelArrayView 使用槽相对字节位移和 u32 计数，目标还须有同址 ITEM 声明。 */
        bool hull_array(const tag0::SourceDocument &doc,
            ByteSpan hull,
            std::size_t field,
            std::string_view element,
            std::size_t stride,
            ByteSpan &output,
            diagnostics::Failure &failure) {
            std::uint32_t offset, count;
            if (!u32(hull, field, offset, failure) || !u32(hull, field + 4, count, failure)) {
                return false;
            }
            const auto at = std::size_t(hull.data() - doc.data.data()) + field + offset;
            if (!offset || !count || at > doc.data.size() || count > (doc.data.size() - at) / stride ||
                std::ranges::none_of(doc.items, [&](const tag0::SourceItem &item) {
                return item.offset == at && item.count == count && doc.types[item.type].name == element &&
                    tag0::type_extent(doc, item.type) == stride;
            })) {
                return invalid(failure, element);
            }
            output = doc.data.subspan(at, count * stride);
            return true;
        }

        Vec3 cross(Vec3 a, Vec3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }

        /** @brief 按刚体的源位置和 quaternion 变换局部顶点，保留碰撞空间单位。 */
        Vec3 place(const asset::CollisionBody &body, Vec3 point) {
            const auto &q = body.orientation;
            const Vec3 axis{q[0], q[1], q[2]};
            const auto t = cross(axis, point);
            const auto u = cross(axis, t);
            for (std::size_t i = 0; i < 3; ++i) {
                point[i] += body.position[i] + 2.f * (q[3] * t[i] + u[i]);
            }
            return point;
        }

        /** @brief 使用源 faces/indices 多边形，保留原绕序并剖分成显示三角形。 */
        bool convex(const tag0::SourceDocument &doc,
            std::uint32_t shape,
            asset::CollisionBody &body,
            diagnostics::Failure &failure) {
            ByteSpan hull, radius, vertices, faces, indices;
            std::uint32_t type;
            if (!tag0::member(doc, shape, 0, "convexRadius", radius, type, failure) ||
                !tag0::member(doc, shape, 0, "hull", hull, type, failure) ||
                !hull_array(doc, hull, 0, "hkFloat3", 12, vertices, failure) ||
                !hull_array(doc, hull, 16, "hknpConvexHull::Face", 4, faces, failure) ||
                !hull_array(doc, hull, 24, "hkUint8", 1, indices, failure)) {
                return false;
            }
            if (radius.size() != 4 || !std::isfinite(scalar(radius, 0)) || scalar(radius, 0) < 0 ||
                vertices.size() > 12 * 256 || faces.size() > 4 * 65536) {
                return invalid(failure, "convex layout");
            }
            body.radius = scalar(radius, 0);
            for (std::size_t at = 0; at < vertices.size(); at += 12) {
                const Vec3 vertex{scalar(vertices, at), scalar(vertices, at + 4), scalar(vertices, at + 8)};
                if (!std::ranges::all_of(vertex, [](float x) {
                    return std::isfinite(x);
                })) {
                    return invalid(failure, "vertex");
                }
                body.vertices.push_back(place(body, vertex));
            }
            for (std::size_t at = 0; at < faces.size(); at += 4) {
                const auto first = std::size_t(faces[at]) | (std::size_t(faces[at + 1]) << 8);
                const auto count = std::size_t(faces[at + 2]);
                if (count < 3 || first > indices.size() || count > indices.size() - first ||
                    std::ranges::any_of(indices.subspan(first, count), [&](std::uint8_t index) {
                    return index >= body.vertices.size();
                })) {
                    return invalid(failure, "face");
                }
                for (std::size_t i = 1; i + 1 < count; ++i) {
                    body.triangles.push_back({indices[first], indices[first + i], indices[first + i + 1]});
                }
            }
            return true;
        }
    }

    asset::DataValue payload_fields(ByteSpan bytes, std::stop_token stop) {
        Tag0Block root;
        if (!read_tag0_block(bytes, 0, bytes.size(), root, stop)) {
            return source_range("Payload bytes", 0, bytes).data;
        }
        Tag0Views views;
        std::vector<asset::DataLocalTarget> targets;
        const auto *sdk = root.child("SDKV");
        if (sdk && std::ranges::equal(sdk->content(bytes), std::string_view("20210100"))) {
            const auto version = sdk->content(bytes);
            views.emplace(sdk->offset,
                DataValue{DataValue::Object{{"version",
                    with_encoding({std::string("20210100")}, sdk->content_offset(), "ASCII[8]", version)}}});
            const auto *index = root.child("INDX");
            const auto *data = root.child("DATA");
            const auto *ref = root.child("TCRF");
            if (ref && ref->size == 32) {
                constexpr SourceWord ref_layout[] = {{"tcid", 0, 8, "u64 LE", true}};
                views.emplace(
                    ref->offset, DataValue{source_words(ref->content(bytes), ref_layout, ref->content_offset())});
            }
            const auto *items = index ? index->child("ITEM") : nullptr;
            const auto *patch = index ? index->child("PTCH") : nullptr;
            constexpr auto stride = tag0::SourceItem::wire_size;
            const auto item_bytes = items ? items->content(bytes) : ByteSpan{};
            if (!item_bytes.empty() && item_bytes.size() % stride == 0 &&
                std::ranges::all_of(item_bytes.first(stride), [](auto byte) {
                return byte == 0;
            })) {
                views.emplace(items->offset,
                    source_records(
                        item_bytes, items->content_offset(), stride, [](ByteSpan row, std::size_t at) -> DataValue {
                    return {source_words(row, item_layout, at)};
                }));
                if (data && patch) {
                    patch_fields(
                        bytes, *data, *items, *patch, ref ? ref->content(bytes) : ByteSpan{}, views, targets, stop);
                }
            }
        }
        return tag0_data(bytes, root, std::move(views), std::move(targets));
    }

    namespace {
        /** @brief 将已核验 TYPE 值投影到原始资产，引用目标共享同一 ITEM 身份。 */
        struct DeclaredPayload {
            const tag0::SourceDocument &source;
            std::size_t data_base;
            std::stop_token stop;

            DataValue value(const physics_library::Value &original) const {
                const auto raw = original.bytes;
                const auto offset = std::size_t(raw.data() - source.data.data());
                const auto format = tag0::type_format(source, original.type).value_or(0);
                const auto kind = format & 31;
                const auto &type = source.types[original.type];
                DataValue result;
                if (original.raw_scalar) {
                    const auto bits = *original.raw_scalar;
                    if (kind == 5 && raw.size() == 4) {
                        const auto number = std::bit_cast<float>(static_cast<std::uint32_t>(bits));
                        result.value = std::isfinite(number) ? DataValue{double(number)}.value
                                                             : DataValue{asset::DataSymbol{bits, {}}}.value;
                    } else if (format == 0x74605 && raw.size() == 2) {
                        result.value = asset::DataSymbol{bits, {}};
                    } else if (kind == 4 && (format & 0x200)) {
                        const auto sign = std::uint64_t{1} << (raw.size() * 8 - 1);
                        result.value = std::bit_cast<std::int64_t>((bits ^ sign) - sign);
                    } else {
                        result.value = bits;
                    }
                } else if (original.reference && kind != 8) {
                    const auto target = *original.reference;
                    if (target) {
                        result.value =
                            asset::DataLocalLink{target, std::format("ITEM [{}]", target), data_word(raw.first(8))};
                    }
                } else if (!original.elements.empty()) {
                    DataValue::Array elements;
                    for (const auto &element : original.elements) {
                        elements.push_back(value(element));
                    }
                    result.value = std::move(elements);
                } else {
                    DataValue::Object members;
                    for (const auto &member : original.members) {
                        const auto &declaration = source.types[member.declaring_type].members[member.member];
                        members.push_back({declaration.name, value(member.value)});
                    }
                    for (const auto &range : original.ranges) {
                        const auto at = data_base + offset + range.offset;
                        if (range.kind == physics_library::RangeKind::padding) {
                            members.push_back(source_padding(at, range.bytes));
                        } else {
                            members.push_back(source_range(range.kind == physics_library::RangeKind::initialization
                                    ? "Initialization slot"
                                    : range.kind == physics_library::RangeKind::empty_storage ? "Empty type storage"
                                                                                              : "Bytes",
                                at,
                                range.bytes));
                        }
                    }
                    std::ranges::stable_sort(members, {}, [](const asset::DataField &field) {
                        return field.data.encoding->offset.value_or(0);
                    });
                    const auto &relative = source.types[physics_library::relative_layout(source, original.type)];
                    const bool relative_pointer = relative.name == "hkRelPtr" && raw.size() == 8;
                    const bool relative_array = relative.name == "hkRelArray" && raw.size() == 16;
                    const bool relative_view = relative.name == "hkRelArrayView" && raw.size() == 8;
                    if (relative_pointer || relative_array || relative_view) {
                        const auto delta = relative_view ? std::int64_t(std::bit_cast<std::int32_t>(
                                                               static_cast<std::uint32_t>(data_word(raw.first(4)))))
                                                         : std::bit_cast<std::int64_t>(data_word(raw.first(8)));
                        const auto count = relative_pointer ? 1 : data_word(raw.subspan(relative_view ? 4 : 8, 4));
                        const auto element = std::ranges::find(relative.parameters, "tT", &tag0::TypeParameter::name);
                        const auto magnitude =
                            delta < 0 ? std::uint64_t{0} - std::uint64_t(delta) : std::uint64_t(delta);
                        const bool bounded = delta < 0 ? magnitude <= offset : magnitude <= source.data.size() - offset;
                        const auto destination = delta < 0 ? offset - magnitude : offset + magnitude;
                        if (delta && count && bounded && element != relative.parameters.end()) {
                            for (std::size_t i = 1; i < source.items.size(); ++i) {
                                const auto &item = source.items[i];
                                auto actual = item.type;
                                while (actual && actual != element->value) {
                                    actual = source.types[actual].parent;
                                }
                                if (item.offset == destination && item.count == count && actual) {
                                    const auto slot = std::ranges::find(members, "offset", &asset::DataField::name);
                                    if (slot != members.end()) {
                                        slot->data.value = asset::DataLocalLink{i,
                                            std::format("ITEM [{}]", i),
                                            data_word(raw.first(relative_view ? 4 : 8))};
                                    }
                                    break;
                                }
                            }
                        }
                    }
                    result.value = std::move(members);
                }
                return with_encoding(std::move(result),
                    data_base + offset,
                    format == 0x74605 && raw.size() == 2              ? std::format("{} bits LE (S1E8M7)", type.name)
                        : type.name == "hkUFloat8" && raw.size() == 1 ? std::string(ufloat8_encoding)
                                                                      : type.name,
                    raw);
            }
        };
    }

    bool payload_fields(ByteSpan payload,
        ByteSpan library,
        const tag0::SourceDocument &reflection,
        DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::string digest;
        if (!crypto::sha256(std::as_bytes(library), digest, failure, stop)) {
            return false;
        }
        if (digest != verified_reflection_sha256) {
            failure = {"unsupported_content", "FF24 physicsasset reflection TYPE context is unverified"};
            return false;
        }
        physics_library::Library declared;
        if (!tag0::read_referenced_physics(payload, reflection, declared.source, failure, stop)) {
            return false;
        }
        Tag0Block root;
        if (!read_tag0_block(payload, 0, payload.size(), root, stop)) {
            return false;
        }
        const auto *data = root.child("DATA");
        const auto *index = root.child("INDX");
        const auto *items = index ? index->child("ITEM") : nullptr;
        if (!data || !items || declared.source.items.size() < 2 ||
            declared.source.types[declared.source.items[1].type].name != "HavokPhysicsAsset") {
            failure = {"invalid_content", "FF24 physicsasset has no declared DATA root"};
            return false;
        }
        const auto &source = declared.source;
        DeclaredPayload projection{source, data->content_offset(), stop};
        std::vector<asset::DataLocalTarget> targets(source.items.size());
        std::map<std::size_t, asset::DataField> ranges;
        for (std::uint32_t item = 1; item < source.items.size(); ++item) {
            physics_library::ReferencedObject object;
            if (!physics_library::read_item(declared, item, object, failure, stop)) {
                return false;
            }
            const auto &entry = source.items[item];
            const auto width = std::size_t(*tag0::type_extent(source, entry.type));
            const auto raw = source.data.subspan(entry.offset, width * entry.count);
            DataValue content;
            if (entry.flags == 0x10000000u && entry.count == 1) {
                content = projection.value(object.values.front());
            } else {
                std::size_t row = 0;
                content = source_records(
                    raw, data->content_offset() + entry.offset, width, [&](ByteSpan, std::size_t) -> DataValue {
                    return projection.value(object.values[row++]);
                });
            }
            auto header = source_words(source.item_records.subspan(std::size_t(item) * 12, 12),
                item_layout,
                items->content_offset() + std::size_t(item) * 12);
            const auto &name = source.types[entry.type].name;
            if (name == "char" && !raw.empty() && raw.back() == 0) {
                header.push_back({"Text",
                    with_encoding({std::string(reinterpret_cast<const char *>(raw.data()), raw.size() - 1)},
                        data->content_offset() + entry.offset,
                        "CString",
                        raw)});
            }
            header.push_back({entry.flags == 0x10000000u ? name : "Elements", content});
            targets[item].view.value = std::move(header);
            if (!raw.empty()) {
                ranges.emplace(entry.offset,
                    asset::DataField{
                        entry.flags == 0x10000000u ? name : std::format("ITEM [{}]", item), std::move(content)});
            }
        }
        DataValue::Object fields;
        std::size_t cursor = 0;
        for (auto &[offset, field] : ranges) {
            if (offset < cursor) {
                continue;
            }
            if (offset > cursor) {
                fields.push_back(source_range(
                    "Bytes", data->content_offset() + cursor, source.data.subspan(cursor, offset - cursor)));
            }
            cursor = offset + field.data.encoding->bytes.size();
            fields.push_back(std::move(field));
        }
        if (cursor < source.data.size()) {
            fields.push_back(source_range("Bytes", data->content_offset() + cursor, source.data.subspan(cursor)));
        }
        Tag0Views views;
        views.emplace(data->offset, DataValue{std::move(fields)});
        views.emplace(items->offset,
            source_records(
                source.item_records, items->content_offset(), 12, [&](ByteSpan raw, std::size_t at) -> DataValue {
            return {source_words(raw, item_layout, at)};
        }));
        if (const auto *patch = index->child("PTCH")) {
            const auto bytes = patch->content(payload);
            DataValue::Object groups;
            constexpr SourceWord group[] = {{"type", 0, 4, "u32 LE"}, {"count", 4, 4, "u32 LE"}};
            for (std::size_t at = 0; at + 8 <= bytes.size() && data_word(bytes.subspan(at, 4));) {
                const auto count = std::size_t(data_word(bytes.subspan(at + 4, 4)));
                const auto length = 8 + count * 4;
                auto members = source_words(bytes.subspan(at, 8), group, patch->content_offset() + at);
                for (std::size_t row = 0; row < count; ++row) {
                    const auto raw = bytes.subspan(at + 8 + row * 4, 4);
                    const auto slot = std::size_t(data_word(raw));
                    const auto target = data_word(source.data.subspan(slot, 8));
                    auto original = with_encoding(
                        {asset::DataLocalLink{std::size_t(target), std::format("ITEM [{}]", target), target}},
                        data->content_offset() + slot,
                        "ITEM index LE",
                        source.data.subspan(slot, 8));
                    auto field = asset::DataField{"data_offset",
                        with_encoding(
                            {asset::DataSymbol{slot, {}}}, patch->content_offset() + at + 8 + row * 4, "u32 LE", raw)};
                    bind_source_slot(field,
                        targets,
                        std::format("DATA +0x{:x}", slot),
                        {DataValue::Object{{"item_index", std::move(original)}}});
                    members.push_back(std::move(field));
                }
                groups.push_back({"Group",
                    with_encoding(
                        {std::move(members)}, patch->content_offset() + at, "PTCH group", bytes.subspan(at, length))});
                at += length;
                if (at < bytes.size() && (bytes.size() - at < 8 || !data_word(bytes.subspan(at, 4)))) {
                    groups.push_back(source_range("Bytes", patch->content_offset() + at, bytes.subspan(at)));
                }
            }
            views.emplace(patch->offset, DataValue{std::move(groups)});
        }
        if (const auto *sdk = root.child("SDKV")) {
            views.emplace(sdk->offset,
                DataValue{DataValue::Object{{"version",
                    with_encoding(
                        {std::string(reinterpret_cast<const char *>(sdk->content(payload).data()), sdk->size - 8)},
                        sdk->content_offset(),
                        "ASCII[8]",
                        sdk->content(payload))}}});
        }
        if (const auto *tcrf = root.child("TCRF")) {
            constexpr SourceWord layout[] = {{"tcid", 0, 8, "u64 LE", true}};
            views.emplace(
                tcrf->offset, DataValue{source_words(tcrf->content(payload), layout, tcrf->content_offset())});
        }
        output = tag0_data(payload, root, std::move(views), std::move(targets));
        return true;
    }

    bool read(ByteSpan payload,
        ByteSpan library,
        const tag0::SourceDocument &reflection,
        asset::ModelPhysics &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::string digest;
        if (!crypto::sha256(std::as_bytes(library), digest, failure, stop)) {
            return false;
        }
        // 该源库注册所得 TYPE 与 TCRF 0x3b16a18389821f1a 使用的 TYPE 逐字节相同。
        if (digest != verified_reflection_sha256) {
            failure = {"unsupported_content", "FF24 collision reflection library has an unverified type table"};
            return false;
        }
        tag0::SourceDocument document;
        if (!tag0::read_referenced_physics(payload, reflection, document, failure, stop)) {
            return false;
        }
        if (document.items.size() < 2 || document.items[1].count != 1 ||
            document.types[document.items[1].type].name != "HavokPhysicsAsset") {
            return invalid(failure, "root type");
        }
        std::uint32_t system, bodies;
        if (!reference(document, 1, 0, "physicsSystemData", system, failure)) {
            return false;
        }
        if (!system || document.items[system].count != 1 ||
            document.types[document.items[system].type].name != "hknpPhysicsSystemData") {
            return invalid(failure, "system type");
        }
        if (!reference(document, system, 0, "bodyCinfos", bodies, failure)) {
            return false;
        }
        asset::ModelPhysics result;
        for (std::uint32_t i = 0; bodies && i < document.items[bodies].count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::uint32_t type, name, shape;
            ByteSpan position, orientation;
            if (!reference(document, bodies, i, "shape", shape, failure) ||
                !reference(document, bodies, i, "name", name, failure) ||
                !tag0::member(document, bodies, i, "position", position, type, failure) ||
                !tag0::member(document, bodies, i, "orientation", orientation, type, failure)) {
                return false;
            }
            if (position.size() != 16 || orientation.size() != 16 || (shape && document.items[shape].count != 1)) {
                return invalid(failure, "body layout");
            }
            asset::CollisionBody body;
            body.position = {scalar(position, 0), scalar(position, 4), scalar(position, 8)};
            body.orientation = {
                scalar(orientation, 0), scalar(orientation, 4), scalar(orientation, 8), scalar(orientation, 12)};
            const auto &q = body.orientation;
            const auto norm = std::inner_product(q.begin(), q.end(), q.begin(), 0.f);
            if (!std::ranges::all_of(body.position,
                    [](float x) {
                return std::isfinite(x);
            }) ||
                !std::isfinite(norm) || std::abs(norm - 1.f) > .002f) {
                return invalid(failure, "reference pose");
            }
            if (name) {
                const auto &item = document.items[name];
                const auto text = document.data.subspan(item.offset, item.count);
                if (document.types[item.type].name != "char" || text.empty() ||
                    std::ranges::find(text, 0) != text.end() - 1) {
                    return invalid(failure, "body name");
                }
                body.name.assign(reinterpret_cast<const char *>(text.data()), text.size() - 1);
            }
            if (shape) {
                body.shape = document.types[document.items[shape].type].name;
                if (body.shape == "hknpConvexShape" && !convex(document, shape, body, failure)) {
                    return false;
                }
            }
            result.bodies.push_back(std::move(body));
        }
        output = std::move(result);
        return true;
    }
}
