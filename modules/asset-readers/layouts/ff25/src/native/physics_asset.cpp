#include "physics_asset.hpp"
#include "physics_asset_layouts.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/asset_readers/iw_fastfile/tag0_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <iterator>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace iw_fastfile;
        using asset::DataValue;
        using asset::Vec3;
        using fastfile::ByteSpan;
        using iw_fastfile::data_word;

        /// @brief MP 0B33F010、SP 0BA79F90 确认原 u16 的 S1E8M7 编码，不转换源值。
        constexpr std::string_view half_encoding = "hkHalf16 bits LE (S1E8M7)";

        /// @brief MP 0B62F630、SP 0BD64830 使用原生 u16 查找表；原 u8 编码仍逐字节保留。
        constexpr std::string_view ufloat8_encoding = "hkUFloat8 code (u8 table index)";

        std::uint32_t word(ByteSpan bytes, std::size_t at) {
            return static_cast<std::uint32_t>(data_word(bytes.subspan(at, 4)));
        }
        float scalar(ByteSpan bytes, std::size_t at) {
            return std::bit_cast<float>(word(bytes, at));
        }
        bool contains(ByteSpan bytes, std::size_t at, std::size_t size) {
            return at <= bytes.size() && size <= bytes.size() - at;
        }
        std::optional<std::size_t> relative(ByteSpan bytes, std::size_t at, std::size_t size) {
            const auto raw = data_word(bytes.subspan(at, 8));
            if (!raw) {
                return {};
            }
            const auto negative = (raw >> 63) != 0;
            if ((negative && 0 - raw > at) || (!negative && raw > bytes.size() - at)) {
                return {};
            }
            const auto target = negative ? at - (0 - raw) : at + raw;
            return contains(bytes, target, size) ? std::optional<std::size_t>(target) : std::nullopt;
        }
        std::optional<ByteSpan> name_bytes(ByteSpan data, std::size_t slot) {
            const auto count = word(data, slot + 8);
            if (!count) {
                return data_word(data.subspan(slot, 8)) ? std::nullopt : std::optional<ByteSpan>{ByteSpan{}};
            }
            const auto at = relative(data, slot, count);
            if (!at || data[*at + count - 1]) {
                return {};
            }
            const auto text = data.subspan(*at, count);
            const auto content = text.first(count - 1);
            return std::ranges::find(content, 0) == content.end() ? std::optional{text} : std::nullopt;
        }
        bool name(ByteSpan data, std::size_t slot, std::string &output) {
            const auto text = name_bytes(data, slot);
            if (!text) {
                return false;
            }
            if (!text->empty()) {
                output.assign(reinterpret_cast<const char *>(text->data()), text->size() - 1);
            }
            return true;
        }

        constexpr std::size_t system_width = 56, body_stride = 112, constraint_stride = 40;

        /// @brief 已核验的相对布局固定范围。位置以 TAG0 起点为基准。
        struct RelativeRecords {
            ByteSpan data;
            std::size_t system;
            std::optional<std::size_t> bodies, constraints;
        };

        bool relative_records(ByteSpan bytes,
            std::uint32_t bodies,
            std::uint32_t constraints,
            RelativeRecords &output,
            diagnostics::Failure &failure) {
            const auto extent = [&](std::size_t at) {
                return std::byteswap(word(bytes, at)) & 0x3fffffffu;
            };
            const auto text = [&](std::size_t at, std::size_t size) {
                return std::string_view(reinterpret_cast<const char *>(bytes.data() + at), size);
            };
            if (bytes.size() < 48 || text(4, 4) != "TAG0" || text(12, 12) != "SDKV20240200" ||
                extent(0) != bytes.size() || extent(8) != 16 || text(28, 4) != "DATA") {
                failure = {"unsupported_content", "FF25 collision payload has no qualified relative TAG0 layout"};
                return false;
            }
            const auto invalid = [&]() {
                failure = {"invalid_content", "FF25 collision TAG0 has invalid relative records"};
                return false;
            };
            const auto size = extent(24);
            if (size < 24 || !contains(bytes, 24, size)) {
                return invalid();
            }
            const auto data = bytes.first(24 + size);
            const auto system = relative(data, 40, system_width);
            if (!system || *system < 48 || word(data, *system + 32) != bodies ||
                word(data, *system + 48) != constraints || bodies > 4096 || constraints > 8192) {
                return invalid();
            }
            const auto primary = relative(data, *system + 24, bodies * body_stride);
            const auto secondary = relative(data, *system + 40, constraints * constraint_stride);
            if ((bodies && (!primary || *primary < 48)) || (constraints && (!secondary || *secondary < 48))) {
                return invalid();
            }
            output = {data, *system, primary, secondary};
            return true;
        }
        template<std::size_t N> std::array<float, N> vector(ByteSpan data, std::size_t at) {
            std::array<float, N> value{};
            for (std::size_t i = 0; i < N; ++i) {
                value[i] = scalar(data, at + 4 * i);
            }
            return value;
        }
        bool finite(std::span<const float> values) {
            return std::ranges::all_of(values, [](float v) {
                return std::isfinite(v);
            });
        }
        Vec3 add(Vec3 a, Vec3 b) {
            return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
        }
        Vec3 scale(Vec3 a, float s) {
            return {a[0] * s, a[1] * s, a[2] * s};
        }
        Vec3 subtract(Vec3 a, Vec3 b) {
            return add(a, scale(b, -1));
        }
        float dot(Vec3 a, Vec3 b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }
        Vec3 cross(Vec3 a, Vec3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        Vec3 unit(Vec3 a) {
            return scale(a, 1.f / std::sqrt(dot(a, a)));
        }
        Vec3 perpendicular(Vec3 a) {
            return unit(cross(std::abs(a[2]) < .9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0}, a));
        }
        Vec3 place(const asset::CollisionBody &body, Vec3 v) {
            const auto &q = body.orientation;
            const Vec3 xyz{q[0], q[1], q[2]};
            const auto twice = scale(cross(xyz, v), 2.f);
            return add(body.position, add(v, add(scale(twice, q[3]), cross(xyz, twice))));
        }
        /** @brief 三角化已核验端点与半径；相同端点表示球。 */
        void round_shape(asset::CollisionBody &body, Vec3 a, Vec3 b, float radius) {
            const auto delta = subtract(b, a);
            const auto z = dot(delta, delta) > 0 ? unit(delta) : Vec3{0, 0, 1};
            const auto x = perpendicular(z), y = cross(z, x);
            constexpr unsigned rings = 6, sides = 16;
            constexpr auto pi = std::numbers::pi_v<float>;
            for (unsigned row = 0; row < 2 * (rings + 1); ++row) {
                const auto phi = (float(row) - float(row > rings) - float(rings)) * pi / (2.f * rings);
                const auto middle = add(row <= rings ? a : b, scale(z, radius * std::sin(phi)));
                for (unsigned i = 0; i < sides; ++i) {
                    const auto theta = float(i) * 2.f * pi / sides;
                    const auto radial = add(scale(x, std::cos(theta)), scale(y, std::sin(theta)));
                    body.vertices.push_back(place(body, add(middle, scale(radial, radius * std::cos(phi)))));
                    if (row) {
                        const auto first = (row - 1) * sides, next = (i + 1) % sides;
                        body.triangles.push_back({first + i, first + next, first + sides + i});
                        body.triangles.push_back({first + next, first + sides + next, first + sides + i});
                    }
                }
            }
        }
        ByteSpan view(ByteSpan data, std::size_t at, std::size_t stride) {
            const auto offset = std::bit_cast<std::int32_t>(word(data, at));
            const auto count = std::bit_cast<std::int32_t>(word(data, at + 4));
            const auto magnitude = offset < 0 ? std::uint64_t(-std::int64_t(offset)) : std::uint64_t(offset);
            if (!offset || count < 0 || (offset < 0 ? magnitude > at : magnitude > data.size() - at)) {
                return {};
            }
            const auto target = offset < 0 ? at - magnitude : at + magnitude;
            if (std::size_t(count) > (data.size() - target) / stride) {
                return {};
            }
            return data.subspan(target, std::size_t(count) * stride);
        }
        /** @brief 源顶点与邻接源平面互相约束，据此生成凸体检查网格。 */
        void convex_shape(ByteSpan data, std::size_t at, asset::CollisionBody &body) {
            const auto points = view(data, at + 56, 12), planes = view(data, at + 64, 16);
            if (points.size() < 48 || planes.size() < 64 || points.size() > 12 * 1024 || planes.size() > 16 * 2048 ||
                points.data() < data.data() + at + 120 || planes.data() < points.data() + points.size() ||
                planes.data() - (points.data() + points.size()) >= 16) {
                return;
            }
            std::vector<Vec3> vertices;
            for (std::size_t i = 0; i < points.size(); i += 12) {
                const auto v = vector<3>(points, i);
                if (!finite(v)) {
                    return;
                }
                vertices.push_back(v);
            }
            std::vector<std::array<std::uint32_t, 3>> triangles;
            std::vector<unsigned> incidence(vertices.size());
            for (std::size_t i = 0; i < planes.size(); i += 16) {
                const auto plane = vector<4>(planes, i);
                const Vec3 normal{plane[0], plane[1], plane[2]};
                if (!finite(plane) || std::abs(dot(normal, normal) - 1.f) > .02f) {
                    return;
                }
                std::vector<std::uint32_t> winding;
                Vec3 sum{};
                for (std::uint32_t j = 0; j < vertices.size(); ++j) {
                    const auto distance = dot(vertices[j], normal) + plane[3];
                    if (distance > .00015f) {
                        return;
                    }
                    if (distance >= -.00015f) {
                        winding.push_back(j);
                        sum = add(sum, vertices[j]);
                        ++incidence[j];
                    }
                }
                if (winding.size() < 3) {
                    return;
                }
                const auto center = scale(sum, 1.f / float(winding.size()));
                const auto x = perpendicular(normal), y = cross(normal, x);
                std::ranges::sort(winding, {}, [&](std::uint32_t j) {
                    const auto r = subtract(vertices[j], center);
                    return std::atan2(dot(r, y), dot(r, x));
                });
                for (std::size_t j = 1; j + 1 < winding.size(); ++j) {
                    triangles.push_back({winding[0], winding[j], winding[j + 1]});
                }
            }
            if (std::ranges::any_of(incidence, [](unsigned count) {
                return count == 0;
            })) {
                return;
            }
            for (auto &point : vertices) {
                point = place(body, point);
            }
            body.vertices = std::move(vertices);
            body.triangles = std::move(triangles);
        }
        void shape(ByteSpan data, std::size_t at, asset::CollisionBody &body) {
            const auto type = data[at + 24];
            body.shape = type == 0 ? "CONVEX"
                : type == 1        ? "SPHERE"
                : type == 2        ? "CAPSULE"
                                   : std::format("type {}", type);
            if (type > 2 || !contains(data, at, 120)) {
                return;
            }
            if (type == 0) {
                if (scalar(data, at + 104) == 0) {
                    convex_shape(data, at, body);
                }
                return;
            }
            const auto radius = scalar(data, at + 104);
            const auto points = view(data, at + 56, 12);
            const auto size = type == 1 ? 12u : 24u;
            // 已核 SP 球／胶囊实例的视图紧随声明形状和原始局部头。
            const auto offset = word(data, at + 56);
            if (points.size() != size || (offset != 80 && offset != 88) || !std::isfinite(radius) || radius <= 0) {
                return;
            }
            const auto a = vector<3>(points, 0), b = vector<3>(points, size - 12);
            if (finite(a) && finite(b)) {
                body.radius = radius;
                round_shape(body, a, b, radius);
            }
        }

        using SourceTargets = std::vector<asset::DataLocalTarget>;

        void initialization_slot(DataValue::Object &fields, std::size_t at);
        DataValue motor_fields(ByteSpan data, std::size_t at);
        DataValue shape_property_fields(ByteSpan data, std::size_t at, SourceTargets &targets, std::stop_token stop);

        std::uint16_t declared_type(std::string_view name) {
            const auto found = std::ranges::find(physics_layout::types, name, &physics_layout::Type::name);
            return found == std::end(physics_layout::types)
                ? 0
                : static_cast<std::uint16_t>(found - std::begin(physics_layout::types));
        }

        /// @brief 只分类同一原生声明中已定位的间隙，不以全零值推断填充。
        void classify_ranges(DataValue::Object &fields, std::uint16_t id, std::size_t base) {
            for (auto &field : fields) {
                if (field.name != "Bytes" || !field.data.encoding || !field.data.encoding->offset ||
                    *field.data.encoding->offset < base) {
                    continue;
                }
                const auto at = *field.data.encoding->offset;
                const auto raw = field.data.encoding->bytes;
                const auto relative = at - base;
                const auto found = std::ranges::find_if(physics_layout::ranges, [&](const auto &range) {
                    return range.type == id && relative >= range.offset && relative - range.offset <= range.bytes &&
                        raw.size() <= range.bytes - (relative - range.offset);
                });
                if (found == std::end(physics_layout::ranges)) {
                    continue;
                }
                if (found->kind == physics_layout::RangeKind::padding) {
                    field = source_padding(at, raw);
                } else {
                    field.name = found->kind == physics_layout::RangeKind::initialization ? "Initialization slot"
                                                                                          : "Empty type storage";
                }
            }
        }

        /// @brief 形状按两侧原生类型 getter 注册绑定，约束按原枚举绑定；未知值继续保留原基类。
        std::uint16_t dynamic_type(std::string_view base, std::uint8_t value) {
            constexpr std::pair<unsigned, std::string_view> shapes[] = {{0, "hknpConvexShape"},
                {1, "hknpSphereShape"},
                {2, "hknpCapsuleShape"},
                {3, "hknpCylinderShape"},
                {4, "hknpTriangleShape"},
                {5, "hknpBoxShape"},
                {7, "hknpMeshShape"},
                {8, "hknpExternMeshShape"},
                {9, "hknpCompoundShape"},
                {11, "hknpHeightFieldShape"},
                {13, "hknpParticlesColliderShape"},
                {14, "hknpTransformedShape"},
                {15, "hknpMaskedShape"},
                {16, "hknpMaskedCompoundShape"},
                {17, "hknpBreakableCompoundShape"},
                {18, "hknpLodShape"},
                {19, "hknpDummyShape"},
                {20, "hknpLegacyCompressedMeshShape"}};
            constexpr std::pair<unsigned, std::string_view> constraints[] = {{0, "hknpBallAndSocketConstraintData"},
                {1, "hknpHingeConstraintData"},
                {2, "hknpLimitedHingeConstraintData"},
                {3, "hknp6DofConstraintData"},
                {4, "hknpRagdollConstraintData"},
                {5, "hknpFixedConstraintData"},
                {6, "hknpStiffSpringConstraintData"},
                {7, "hknpPrismaticConstraintData"},
                {8, "hknpPulleyConstraintData"},
                {9, "hknpRackAndPinionConstraintData"},
                {10, "hknpRotationalConstraintData"},
                {11, "hknpPointToPathConstraintData"},
                {12, "hknpPointToPlaneConstraintData"},
                {13, "hknpAngularFrictionConstraintData"},
                {14, "hknpCogWheelConstraintData"},
                {15, "hknpWheelConstraintData"},
                {16, "hknpWheelFrictionConstraintData"},
                {17, "hknpLinearClearanceConstraintData"},
                {18, "hknpDeformableFixedConstraintData"},
                {19, "hknpBreakableConstraintData"},
                {20, "hknpMalleableConstraintData"}};
            using Entry = std::pair<unsigned, std::string_view>;
            const auto entries =
                base == "hknpShape" ? std::span<const Entry>(shapes) : std::span<const Entry>(constraints);
            const auto found = std::ranges::find(entries, value, &std::pair<unsigned, std::string_view>::first);
            return found == entries.end() ? 0 : declared_type(found->second);
        }

        /** @brief 将共同原生声明投影为结构、定长数组及有界相对引用。
         * @note 仅 hkRelPtr/hkRelArray/hkRelArrayView 按已核验的相对编码跳转，普通指针不推测目标。
         */
        struct DeclaredFields {
            ByteSpan data;
            SourceTargets &targets;
            std::stop_token stop;
            std::map<std::tuple<std::size_t, std::uint16_t, std::int32_t, bool>, std::size_t> links;

            DataValue value(std::uint16_t id, std::size_t at, unsigned depth = 0) {
                const auto &type = physics_layout::types[id];
                if (!id || !contains(data, at, type.extent)) {
                    return {};
                }
                if (type.name == "hknpConstraintMotor" && contains(data, at, 32)) {
                    return motor_fields(data, at);
                }
                if (type.name == "hknpShapePropertyBase" && contains(data, at, 32)) {
                    return shape_property_fields(data, at, targets, stop);
                }
                if ((type.name == "hknpShape" || type.name == "hknpConstraintData") && contains(data, at, 32)) {
                    const auto concrete = dynamic_type(type.name, data[at + 24]);
                    if (concrete && contains(data, at, physics_layout::types[concrete].extent)) {
                        return value(concrete, at, depth);
                    }
                }
                const auto raw = data.subspan(at, type.extent);
                if (depth > 48 || stop.stop_requested()) {
                    return with_encoding({asset::DataRawRange{raw.size()}}, at, std::string(type.name), raw);
                }
                const auto kind = type.format & 31;
                auto relative_id = id;
                while (relative_id && physics_layout::types[relative_id].name != "hkRelPtr" &&
                    physics_layout::types[relative_id].name != "hkRelArray" &&
                    physics_layout::types[relative_id].name != "hkRelArrayView") {
                    const auto &base = physics_layout::types[relative_id];
                    relative_id =
                        !base.member_count && base.parent && physics_layout::types[base.parent].extent == type.extent
                        ? base.parent
                        : 0;
                }
                DataValue result;
                if ((kind == 2 || kind == 4 || kind == 5) && raw.size() <= 8) {
                    const auto bits = data_word(raw);
                    if (kind == 5 && raw.size() == 4) {
                        result.value = double(std::bit_cast<float>(static_cast<std::uint32_t>(bits)));
                    } else if (type.format == 0x74605 && raw.size() == 2) {
                        result.value = asset::DataSymbol{bits, {}};
                    } else if (kind == 4 && (type.format & 0x200)) {
                        const auto sign = std::uint64_t{1} << (raw.size() * 8 - 1);
                        result.value = std::bit_cast<std::int64_t>((bits ^ sign) - sign);
                    } else {
                        result.value = bits;
                    }
                } else if (kind == 6 && !relative_id && raw.size() <= 8) {
                    const auto bits = data_word(raw);
                    if (bits) {
                        result.value = asset::DataSymbol{bits, {}};
                    }
                } else if (kind == 8 && (type.format >> 8) && type.related) {
                    const auto count = (type.format >> 8) & 0xffffffffu;
                    const auto width = physics_layout::types[type.related].extent;
                    if (width && count <= raw.size() / width) {
                        DataValue::Array elements;
                        for (std::size_t index = 0; index < count; ++index) {
                            elements.push_back(value(type.related, at + index * width, depth + 1));
                        }
                        result.value = std::move(elements);
                    } else {
                        result.value = asset::DataRawRange{raw.size()};
                    }
                } else if (relative_id) {
                    const auto &layout = physics_layout::types[relative_id];
                    const bool pointer = layout.name == "hkRelPtr";
                    const bool view = layout.name == "hkRelArrayView";
                    const std::size_t offset_width = view ? 4 : 8;
                    DataValue::Object fields{{"offset",
                        with_encoding({asset::DataSymbol{data_word(raw.first(offset_width)), {}}},
                            at,
                            view ? "i32 LE relative" : "i64 LE relative",
                            raw.first(offset_width))}};
                    const auto count = pointer ? 1 : std::bit_cast<std::int32_t>(word(data, at + offset_width));
                    if (!pointer) {
                        fields.push_back({"size",
                            with_encoding(
                                {std::int64_t(count)}, at + offset_width, "i32 LE", raw.subspan(offset_width, 4))});
                        if (!view) {
                            fields.push_back({"capacityAndFlags",
                                with_encoding({asset::DataSymbol{word(data, at + 12), {}}},
                                    at + 12,
                                    "i32 LE",
                                    raw.subspan(12, 4))});
                        }
                    }
                    if (!data_word(raw.first(offset_width))) {
                        fields.front().data.value = std::monostate{};
                    } else if (layout.related && count >= 0) {
                        const auto width = physics_layout::types[layout.related].extent;
                        if (width && std::size_t(count) <= data.size() / width) {
                            const auto bytes = view ? native::view(data, at, width)
                                                    : relative(data, at, std::size_t(count) * width)
                                                          .transform([&](std::size_t target) {
                                return data.subspan(target, std::size_t(count) * width);
                            }).value_or(ByteSpan{});
                            if (!bytes.empty()) {
                                const auto target = std::size_t(bytes.data() - data.data());
                                const auto key = std::tuple{target, layout.related, count, pointer};
                                const auto [link, inserted] = links.try_emplace(key, targets.size());
                                const auto index = link->second;
                                if (inserted) {
                                    targets.push_back({});
                                    auto content = pointer
                                        ? value(layout.related, target, depth + 1)
                                        : source_records(bytes, target, width, [&](ByteSpan, std::size_t offset) {
                                        return value(layout.related, offset, depth + 1);
                                    });
                                    targets[index].view = std::move(content);
                                }
                                fields.front().data.value = asset::DataLocalLink{index,
                                    std::format("{} +0x{:x}", pointer ? "Object" : "Elements", target),
                                    data_word(raw.first(offset_width))};
                            }
                        }
                    }
                    result.value = std::move(fields);
                } else {
                    DataValue::Object fields;
                    for (auto scope = id; scope; scope = physics_layout::types[scope].parent) {
                        const auto &owner = physics_layout::types[scope];
                        for (std::size_t n = 0; n < owner.member_count; ++n) {
                            const auto &member = physics_layout::members[owner.first_member + n];
                            const auto width = physics_layout::types[member.type].extent;
                            if (member.offset <= raw.size() && width <= raw.size() - member.offset) {
                                auto original = value(member.type, at + member.offset, depth + 1);
                                fields.push_back({std::string(member.name), std::move(original)});
                            }
                        }
                    }
                    std::ranges::stable_sort(fields, {}, [](const asset::DataField &field) {
                        return field.data.encoding->offset.value_or(0);
                    });
                    DataValue::Object ordered;
                    std::size_t cursor = at;
                    for (auto &field : fields) {
                        const auto offset = *field.data.encoding->offset;
                        if (offset > cursor) {
                            ordered.push_back(source_range("Bytes", cursor, data.subspan(cursor, offset - cursor)));
                        }
                        cursor = (std::max)(cursor, offset + field.data.encoding->bytes.size());
                        ordered.push_back(std::move(field));
                    }
                    if (cursor < at + raw.size()) {
                        ordered.push_back(
                            source_range("Bytes", cursor, data.subspan(cursor, at + raw.size() - cursor)));
                    }
                    classify_ranges(ordered, id, at);
                    for (auto scope = id; scope; scope = physics_layout::types[scope].parent) {
                        if (physics_layout::types[scope].name == "hkReferencedObject") {
                            initialization_slot(ordered, at);
                            break;
                        }
                    }
                    result.value = std::move(ordered);
                }
                return with_encoding(std::move(result),
                    at,
                    type.format == 0x74605 && raw.size() == 2         ? std::format("{} bits LE (S1E8M7)", type.name)
                        : type.name == "hkUFloat8" && raw.size() == 1 ? std::string(ufloat8_encoding)
                                                                      : std::string(type.name),
                    raw);
            }
        };

        asset::DataField &field_at(DataValue::Object &fields, std::size_t offset) {
            return *std::ranges::find_if(fields, [offset](const asset::DataField &field) {
                return field.data.encoding->offset == offset;
            });
        }

        /// @brief 已核验的 hkReferencedObject 派生类首槽由构造器写入虚表，原始资产不填入运行时地址。
        void initialization_slot(DataValue::Object &fields, std::size_t at) {
            const auto field = std::ranges::find_if(fields, [at](const asset::DataField &entry) {
                return entry.name == "Bytes" && entry.data.encoding->offset == at &&
                    entry.data.encoding->bytes.size() == 8;
            });
            if (field != fields.end()) {
                field->name = "Initialization slot";
            }
        }

        /// @brief 保留声明中的定长字节数组及每个 u8 元素的源位置。
        DataValue byte_array(ByteSpan raw, std::size_t at) {
            DataValue::Array values;
            for (std::size_t index = 0; index < raw.size(); ++index) {
                values.push_back(with_encoding({std::uint64_t(raw[index])}, at + index, "u8", raw.subspan(index, 1)));
            }
            return with_encoding({std::move(values)}, at, std::format("hkUint8[{}]", raw.size()), raw);
        }

        /// @brief 已核验的相对数组元素编码，供 HavokPhysicsAsset 源声明使用。
        enum class RelativeElement {
            integer,
            word,
            real,
            boolean,
            character,
            string,
            sfx,
            vfx,
            shape_tag,
            property
        };

        /** @brief MP/SP 编译声明一致的 hkRelArray、hkRelString 及物理资产附加记录。
         * @note 两侧 HavokPhysicsAsset 分别为 TYPE 0x0D0C9EB0 / 0x0D5E6CD0，宽 536 B。
         */
        struct RelativeFields {
            ByteSpan data;
            SourceTargets &targets;
            std::stop_token stop;

            DataValue array(std::size_t at, RelativeElement element) const {
                constexpr SourceWord layout[] = {{"offset", 0, 8, "i64 LE relative", true},
                    {"size", 8, 4, "i32 LE"},
                    {"capacityAndFlags", 12, 4, "i32 LE", true}};
                const auto raw = data.subspan(at, 16);
                auto fields = source_words(raw, layout, at);
                const auto count = std::bit_cast<std::int32_t>(word(data, at + 8));
                const std::size_t width = element == RelativeElement::boolean || element == RelativeElement::character
                    ? 1
                    : element == RelativeElement::integer || element == RelativeElement::word ||
                        element == RelativeElement::real
                    ? 4
                    : element == RelativeElement::string   ? 16
                    : element == RelativeElement::sfx      ? 48
                    : element == RelativeElement::vfx      ? 32
                    : element == RelativeElement::property ? 8
                                                           : 24;
                if (count < 0 || std::size_t(count) > data.size() / width || stop.stop_requested()) {
                    return with_encoding({std::move(fields)}, at, "hkRelArray", raw);
                }
                const auto location = relative(data, at, std::size_t(count) * width);
                if (location) {
                    const auto bytes = data.subspan(*location, std::size_t(count) * width);
                    auto elements =
                        source_records(bytes, *location, width, [&](ByteSpan row, std::size_t offset) -> DataValue {
                        return record(row, offset, element);
                    });
                    if (element == RelativeElement::character && !bytes.empty() && bytes.back() == 0 &&
                        std::ranges::find(bytes.first(bytes.size() - 1), 0) == bytes.end() - 1) {
                        elements = with_encoding(
                            {DataValue::Object{
                                {"Text",
                                    with_encoding(
                                        {std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size() - 1)},
                                        *location,
                                        "CString",
                                        bytes)},
                                {"Elements", std::move(elements)}}},
                            *location,
                            "char[]",
                            bytes);
                    }
                    bind_source_slot(
                        fields.front(), targets, std::format("Elements +0x{:x}", *location), std::move(elements));
                } else if (!count && !data_word(raw.first(8))) {
                    fields.push_back(
                        {"Elements", source_records(ByteSpan{}, at, width, [](ByteSpan, std::size_t) -> DataValue {
                        return {};
                    })});
                }
                return with_encoding({std::move(fields)}, at, "hkRelArray", raw);
            }

            DataValue record(ByteSpan raw, std::size_t at, RelativeElement kind) const {
                if (kind == RelativeElement::property) {
                    constexpr SourceWord slot[] = {{"object", 0, 8, "i64 LE relative", true}};
                    auto fields = source_words(raw, slot, at);
                    if (const auto target = relative(data, at, 32)) {
                        bind_source_slot(
                            fields.front(), targets, std::format("Property +0x{:x}", *target), property(*target));
                    } else if (!data_word(raw)) {
                        fields.front().data.value = std::monostate{};
                    }
                    return {std::move(fields)};
                }
                if (kind == RelativeElement::string) {
                    return {DataValue::Object{{"data", array(at, RelativeElement::character)}}};
                }
                if (kind == RelativeElement::sfx || kind == RelativeElement::vfx) {
                    DataValue::Object fields{{"velocityLimit", array(at, RelativeElement::real)}};
                    if (kind == RelativeElement::sfx) {
                        fields.push_back({"dampeningLimit", array(at + 16, RelativeElement::real)});
                    }
                    fields.push_back(
                        {"assetName", array(at + (kind == RelativeElement::sfx ? 32 : 16), RelativeElement::string)});
                    return {std::move(fields)};
                }
                if (kind == RelativeElement::shape_tag) {
                    constexpr SourceWord layout[] = {{"collisionFilterInfo", 0, 4, "u32 LE", true},
                        {"materialCRC", 4, 4, "u32 LE", true},
                        {"materialId", 8, 2, "u16 LE"},
                        {"userData", 16, 8, "u64 LE", true}};
                    auto fields = source_words(raw, layout, at);
                    field_at(fields, at + 10) = {"_m_padding", byte_array(raw.subspan(10, 6), at + 10)};
                    return {std::move(fields)};
                }
                const SourceWord field{"value",
                    0,
                    raw.size(),
                    kind == RelativeElement::real          ? "f32 LE"
                        : kind == RelativeElement::integer ? "i32 LE"
                        : kind == RelativeElement::word    ? "u32 LE"
                                                           : "u8"};
                return {source_words(raw, std::span(&field, 1), at)};
            }

            /// @brief 依原生注册的 propertyKey 展开具体属性；原始成员、编码和字节保持不变。
            DataValue property(std::size_t at) const {
                constexpr SourceWord base[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                    {"refCount", 16, 8, "u64 LE"},
                    {"propertyKey", 24, 2, "u16 LE", true}};
                const auto key = data_word(data.subspan(at + 24, 2));
                // 两侧原生注册器将这些 key 绑定到具体 Type 回调；不以范围大小推断派生类。
                // MP 0B57B660 / SP 0BCAEE90；索引表只保存实际 Type 的源声明。
                constexpr std::pair<std::uint16_t, std::string_view> property_types[] = {
                    {0xf101, "hknpMaterialPalette"},
                    {0xf103, "hknpShapeMassConfigProperty"},
                    {0xf014, "hknpRefDragProperties"},
                    {0xf015, "hknpShapeConnectivityGraph"},
                    {0xf016, "hknpShapeMassPropertiesTree"}};
                for (const auto &[property_key, type_name] : property_types) {
                    if (key != property_key) {
                        continue;
                    }
                    const auto type = declared_type(type_name);
                    if (type && contains(data, at, physics_layout::types[type].extent)) {
                        return DeclaredFields{data, targets, stop, {}}.value(type, at);
                    }
                    break;
                }
                const auto width = key == 0xf100 && contains(data, at, 64) ? 64u : 32u;
                auto fields = source_words(data.subspan(at, 32), base, at);
                initialization_slot(fields, at);
                classify_ranges(fields, declared_type("hknpShapePropertyBase"), at);
                if (width == 64) {
                    constexpr SourceWord layout[] = {{"centerOfMass", 0, 8, "hkPackedVector3"},
                        {"inertia", 8, 8, "hkPackedVector3"},
                        {"majorAxisSpace", 16, 8, "hkInt16[4]"},
                        {"mass", 24, 4, "f32 LE"},
                        {"volume", 28, 4, "f32 LE"}};
                    constexpr SourceWord packed[] = {{"[0]", 0, 2, "i16 LE"},
                        {"[1]", 2, 2, "i16 LE"},
                        {"[2]", 4, 2, "i16 LE"},
                        {"[3]", 6, 2, "i16 LE"}};
                    auto members = source_words(data.subspan(at + 32, 32), layout, at + 32);
                    for (std::size_t i = 0; i < 3; ++i) {
                        auto value = source_words(data.subspan(at + 32 + i * 8, 8), packed, at + 32 + i * 8);
                        members[i].data.value = i < 2 ? DataValue{DataValue::Object{{"values",
                                                                      with_encoding({std::move(value)},
                                                                          at + 32 + i * 8,
                                                                          "hkInt16[4]",
                                                                          data.subspan(at + 32 + i * 8, 8))}}}
                                                            .value
                                                      : DataValue{std::move(value)}.value;
                    }
                    fields.push_back({"compressedMassProperties",
                        with_encoding(
                            {std::move(members)}, at + 32, "hkCompressedMassProperties", data.subspan(at + 32, 32))});
                }
                return with_encoding({std::move(fields)},
                    at,
                    width == 64 ? "hknpShapeMassProperties" : "hknpShapePropertyBase",
                    data.subspan(at, width));
            }

            DataValue constraint_group(std::size_t at) const {
                constexpr SourceWord layout[] = {{"microStepMultiplier", 0, 4, "i32 LE"},
                    {"enableDirectSolver", 4, 1, "u8"},
                    {"directSolverSettings", 8, 16, "hknpConstraintGroupDirectSolverSettings"},
                    {"desiredGroupId", 24, 4, "hknpConstraintGroupId LE", true},
                    {"userData", 32, 8, "u64 LE", true}};
                constexpr SourceWord solver[] = {{"matrixType", 0, 1, "u8"},
                    {"callFrequency", 1, 1, "u8"},
                    {"motorInclusion", 2, 1, "u8"},
                    {"regularizationMultiplier", 4, 4, "f32 LE"},
                    {"maxLinearAccelerationPerSubstep", 8, 4, "f32 LE"},
                    {"maxAngularAccelerationPerSubstep", 12, 4, "f32 LE"}};
                const auto raw = data.subspan(at, 40);
                auto fields = source_words(raw, layout, at);
                field_at(fields, at + 8).data.value = source_words(raw.subspan(8, 16), solver, at + 8);
                return with_encoding({std::move(fields)}, at, "hknpConstraintGroupCinfo", raw);
            }

            DataValue root(DataValue system) const {
                constexpr std::size_t base = 32;
                constexpr SourceWord prefix[] = {{"useCategory", 0, 4, "i32 LE"},
                    {"flags", 4, 4, "i32 LE", true},
                    {"physicsSystemData", 8, 8, "i64 LE relative", true},
                    {"constraintGroupCinfo", 16, 8, "i64 LE relative", true}};
                auto fields = source_words(data.subspan(base, 24), prefix, base);
                bind_source_slot(fields[2], targets, "System", std::move(system));
                if (const auto group = relative(data, base + 16, 40)) {
                    bind_source_slot(fields[3], targets, "Constraint group", constraint_group(*group));
                }
                const struct Array {
                    std::string_view name;
                    RelativeElement element;
                } arrays[] = {{"bodyQualityNameCRCLookup", RelativeElement::integer},
                    {"materialNameCRCLookup", RelativeElement::integer},
                    {"motionPropertiesNameCRCLookup", RelativeElement::integer},
                    {"shapeTagData", RelativeElement::shape_tag},
                    {"bodySFXAssetNames", RelativeElement::string},
                    {"bodyVFXAssetNames", RelativeElement::string},
                    {"bodyServerUsage", RelativeElement::integer},
                    {"constraintSFXAssetNames", RelativeElement::string},
                    {"constraintVFXAssetNames", RelativeElement::string},
                    {"constraintServerUsage", RelativeElement::integer},
                    {"hasCustomBuoyancySettings", RelativeElement::boolean},
                    {"customBuoyancyDensities", RelativeElement::real},
                    {"customBuoyancyWaterloggedDensities", RelativeElement::real},
                    {"customBuoyancyTimesToStartWaterlog", RelativeElement::real},
                    {"customBuoyancyTimesToWaterlog", RelativeElement::real},
                    {"customBuoyancyDragScalars", RelativeElement::real},
                    {"hasCustomSFXSettings", RelativeElement::boolean},
                    {"numEntrySFX", RelativeElement::integer},
                    {"customEntrySFX", RelativeElement::sfx},
                    {"customSubmergedSFXAssetName", RelativeElement::string},
                    {"customExitSFXAssetName", RelativeElement::string},
                    {"hasCustomVFXSettings", RelativeElement::boolean},
                    {"numEntryVFX", RelativeElement::integer},
                    {"customEntryVFX", RelativeElement::vfx},
                    {"customSubmergedVFXAssetName", RelativeElement::string},
                    {"customExitVFXAssetName", RelativeElement::string},
                    {"bodyDrivers", RelativeElement::integer},
                    {"simulationCategories", RelativeElement::integer},
                    {"mutable", RelativeElement::boolean}};
                for (std::size_t i = 0; i < std::size(arrays); ++i) {
                    fields.push_back({std::string(arrays[i].name), array(base + 24 + 16 * i, arrays[i].element)});
                }
                DataValue::Object table{{"names", array(base + 488, RelativeElement::string)},
                    {"keys", array(base + 504, RelativeElement::word)},
                    {"values", array(base + 520, RelativeElement::integer)}};
                fields.push_back({"mutableShapeLookup",
                    with_encoding({std::move(table)},
                        base + 488,
                        "HavokPhysicsAsset::MutableShapeTable",
                        data.subspan(base + 488, 48))});
                return with_encoding({std::move(fields)}, base, "HavokPhysicsAsset", data.subspan(base, 536));
            }
        };

        DataValue shape_property_fields(ByteSpan data, std::size_t at, SourceTargets &targets, std::stop_token stop) {
            return RelativeFields{data, targets, stop}.property(at);
        }

        void bind_name(ByteSpan data, std::size_t slot, DataValue::Object &fields, SourceTargets &targets) {
            const auto text = name_bytes(data, slot);
            if (text && !text->empty()) {
                const auto offset = static_cast<std::size_t>(text->data() - data.data());
                bind_source_slot(field_at(fields, slot),
                    targets,
                    std::format("Name +0x{:x}", offset),
                    {DataValue::Object{{"name",
                        with_encoding({std::string(reinterpret_cast<const char *>(text->data()), text->size() - 1)},
                            offset,
                            "CString",
                            *text)}}});
            }
        }

        constexpr SourceWord vector_fields[] = {
            {"x", 0, 4, "f32 LE"}, {"y", 4, 4, "f32 LE"}, {"z", 8, 4, "f32 LE"}, {"w", 12, 4, "f32 LE"}};

        /// @brief 按源偏移展开浮点存储向量，保留每个分量和容器的原始字节。
        void project_vectors(
            DataValue::Object &fields, ByteSpan bytes, std::size_t base, std::size_t offset, std::size_t count) {
            auto &field = field_at(fields, base + offset);
            if (count == 1) {
                field.data.value = source_words(bytes.subspan(offset, 16), vector_fields, base + offset);
                return;
            }
            DataValue::Array vectors;
            for (std::size_t i = 0; i < count; ++i) {
                const auto at = offset + i * 16;
                const auto raw = bytes.subspan(at, 16);
                vectors.push_back(
                    with_encoding({source_words(raw, vector_fields, base + at)}, base + at, "hkVector4", raw));
            }
            field.data.value = std::move(vectors);
        }

        /** @brief 两侧 0x70 hknpRelBodyCinfo 的已核验反射成员。
         * @note MP 0x0D0E9590 / 0x0B556ABD，SP 0x0D6063B0 / 0x0BC8A2ED。运动参数原样传递为 hkHalf16。
         */
        DataValue::Object body_fields(ByteSpan bytes, std::size_t at) {
            constexpr SourceWord layout[] = {{"shape_offset", 0, 8, "i64 LE relative", true},
                {"motionType", 8, 1, "u8"},
                {"qualityId", 9, 1, "u8", true},
                {"materialId", 0x0a, 2, "u16 LE", true},
                {"collisionFilterInfo", 0x0c, 4, "u32 LE", true},
                {"position", 0x10, 16, "hkVector4"},
                {"orientation", 0x20, 16, "hkQuaternion"},
                {"flags", 0x30, 4, "u32 LE", true},
                {"mass", 0x34, 4, "f32 LE"},
                {"userData", 0x38, 8, "u64 LE", true},
                {"name_offset", 0x40, 8, "i64 LE relative", true},
                {"name_bytes", 0x48, 4, "i32 LE"},
                {"name_capacityAndFlags", 0x4c, 4, "i32 LE", true},
                {"motionProperties", 0x50, 16, "hknpMotionProperties"},
                {"massDistribution", 0x60, 8, "i64 LE relative", true}};
            constexpr SourceWord motion_layout[] = {{"maxLinearSpeed", 0, 2, half_encoding, true},
                {"maxAngularSpeed", 2, 2, half_encoding, true},
                {"linearDamping", 4, 2, half_encoding, true},
                {"angularDamping", 6, 2, half_encoding, true},
                {"gravityFactor", 8, 2, half_encoding, true},
                {"sharedMotionPropertiesId", 10, 2, "u16 LE"},
                {"motionFlags", 12, 4, "u32 LE", true}};
            auto fields = source_words(bytes, layout, at);
            project_vectors(fields, bytes, at, 0x10, 1);
            project_vectors(fields, bytes, at, 0x20, 1);
            field_at(fields, at + 0x50).data.value = source_words(bytes.subspan(0x50, 16), motion_layout, at + 0x50);
            classify_ranges(fields, declared_type("hknpRelBodyCinfo"), at);
            return fields;
        }

        DataValue mass_distribution_fields(ByteSpan data, std::size_t at) {
            constexpr SourceWord layout[] = {{"centerOfMassAndVolume", 0, 16, "hkVector4"},
                {"majorAxisSpace", 0x10, 16, "hkQuaternion"},
                {"inertiaTensor", 0x20, 16, "hkVector4"}};
            const auto raw = data.subspan(at, 0x30);
            auto fields = source_words(raw, layout, at);
            for (const std::size_t offset : {0, 0x10, 0x20}) {
                project_vectors(fields, raw, at, offset, 1);
            }
            return with_encoding({std::move(fields)}, at, "hknpMassDistribution", raw);
        }

        /// @brief 三种马达的 type 值与原构造器写入一致，目标仍按原相对槽定位。
        DataValue motor_fields(ByteSpan data, std::size_t at) {
            constexpr SourceWord base[] = {
                {"sizeAndFlags", 8, 8, "u64 LE", true}, {"refCount", 16, 8, "u64 LE"}, {"type", 24, 1, "u8"}};
            const auto type = data[at + 24];
            const std::size_t extent = type == 1 || type == 2 ? 56 : type == 3 ? 48 : 32;
            auto fields = source_words(data.subspan(at, 32), base, at);
            initialization_slot(fields, at);
            field_at(fields, at + 25) = {"padding", byte_array(data.subspan(at + 25, 7), at + 25)};
            if (type >= 1 && type <= 3 && contains(data, at, extent)) {
                constexpr SourceWord force[] = {{"minForce", 0, 4, "f32 LE"}, {"maxForce", 4, 4, "f32 LE"}};
                auto limits = source_words(data.subspan(at + 32, 8), force, at + 32);
                fields.insert(
                    fields.end(), std::make_move_iterator(limits.begin()), std::make_move_iterator(limits.end()));
                constexpr SourceWord position[] = {{"tau", 0, 4, "f32 LE"},
                    {"damping", 4, 4, "f32 LE"},
                    {"proportionalRecoveryVelocity", 8, 4, "f32 LE"},
                    {"constantRecoveryVelocity", 12, 4, "f32 LE"}};
                constexpr SourceWord velocity[] = {{"tau", 0, 4, "f32 LE"},
                    {"damping", 4, 4, "f32 LE"},
                    {"velocityTarget", 8, 4, "f32 LE"},
                    {"useVelocityTargetFromConstraintTargets", 12, 1, "u8"}};
                constexpr SourceWord spring[] = {{"springConstant", 0, 4, "f32 LE"}, {"springDamping", 4, 4, "f32 LE"}};
                const auto layout = type == 1 ? std::span<const SourceWord>(position)
                    : type == 2               ? std::span<const SourceWord>(velocity)
                                              : std::span<const SourceWord>(spring);
                auto members = source_words(data.subspan(at + 40, extent - 40), layout, at + 40);
                fields.insert(
                    fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
            }
            const std::string_view type_name = type == 1 ? "hknpPositionConstraintMotor"
                : type == 2                              ? "hknpVelocityConstraintMotor"
                : type == 3                              ? "hknpSpringDamperConstraintMotor"
                                                         : "hknpConstraintMotor";
            classify_ranges(fields, declared_type(type_name), at);
            return with_encoding({std::move(fields)},
                at,
                std::string(type_name),
                data.subspan(at, contains(data, at, extent) ? extent : 32));
        }

        /** @brief 核验本凸包的 Face 切片和顶点索引，再按原始拓扑数组建立源内跳转。
         * @note MP TYPE 0x0D0E86B0 / 0x0D0E8710，SP TYPE 0x0D6054D0 / 0x0D605530。
         */
        void hull_topology(ByteSpan data,
            std::size_t hull,
            ByteSpan points,
            ByteSpan planes,
            const DataValue &point_records,
            DataValue::Object &fields,
            SourceTargets &targets) {
            const auto faces = view(data, hull + 16, 4);
            const auto indices = view(data, hull + 24, 1);
            const auto nvertices = points.size() / 12;
            if (faces.size() != planes.size() / 4 || indices.empty() ||
                std::ranges::any_of(indices, [nvertices](auto index) {
                return index >= nvertices;
            })) {
                return;
            }
            for (std::size_t at = 0; at < faces.size(); at += 4) {
                const auto first = data_word(faces.subspan(at, 2));
                const auto count = faces[at + 2];
                if (count < 3 || first > indices.size() || count > indices.size() - first) {
                    return;
                }
            }

            const auto rows = [&](const DataValue &value) {
                const auto first = targets.size();
                const auto &table = *std::get<std::shared_ptr<const asset::DataTable>>(value.value);
                for (std::size_t i = 0; i < table.rows; ++i) {
                    targets.push_back({std::nullopt, *table.cell(i, 2)});
                }
                return first;
            };
            const auto link =
                [](asset::DataField &field, std::size_t first, std::uint64_t index, std::string_view name) {
                field.data.value = asset::DataLocalLink{first + index, std::format("{} [{}]", name, index), index};
            };
            const auto bind = [&](std::size_t index, std::string_view name, DataValue records) {
                auto &descriptor = std::get<DataValue::Object>(fields[index].data.value);
                const auto offset = *records.encoding->offset;
                bind_source_slot(
                    descriptor.front(), targets, std::format("{} +0x{:x}", name, offset), std::move(records));
            };
            static constexpr SourceWord index_layout[] = {{"vertexIndex", 0, 1, "u8"}};
            static constexpr SourceWord face_layout[] = {
                {"firstIndex", 0, 2, "u16 LE"}, {"numIndices", 2, 1, "u8"}, {"minHalfAngle", 3, 1, "u8"}};
            static constexpr SourceWord edge_layout[] = {
                {"faceIndex", 0, 2, "u16 LE"}, {"edgeIndex", 2, 1, "u8"}, {"padding", 3, 1, "u8", true}};

            const auto vertex_rows = rows(point_records);
            auto index_records = source_records(
                indices, indices.data() - data.data(), 1, [&](ByteSpan raw, std::size_t at) -> DataValue {
                auto members = source_words(raw, index_layout, at);
                link(members.front(), vertex_rows, raw.front(), "vertices");
                return {std::move(members)};
            });
            const auto index_rows = rows(index_records);
            bind(3, "indices", std::move(index_records));
            auto face_records =
                source_records(faces, faces.data() - data.data(), 4, [&](ByteSpan raw, std::size_t at) -> DataValue {
                auto members = source_words(raw, face_layout, at);
                link(members.front(), index_rows, data_word(raw.first(2)), "indices");
                return {std::move(members)};
            });
            const auto face_rows = rows(face_records);
            bind(2, "faces", std::move(face_records));

            const auto nfaces = faces.size() / 4;
            for (const std::size_t index : {4, 5}) {
                const auto edges = view(data, hull + index * 8, 4);
                const auto count = index == 4 ? indices.size() : nvertices;
                if (edges.size() != count * 4) {
                    continue;
                }
                bool bounded = true;
                for (std::size_t offset = 0; offset < edges.size(); offset += 4) {
                    const auto face = data_word(edges.subspan(offset, 2));
                    if (face != 0xffff && (face >= nfaces || edges[offset + 2] >= faces[face * 4 + 2])) {
                        bounded = false;
                        break;
                    }
                }
                if (bounded) {
                    bind(index,
                        fields[index].name,
                        source_records(
                            edges, edges.data() - data.data(), 4, [&](ByteSpan raw, std::size_t at) -> DataValue {
                        auto members = source_words(raw, edge_layout, at);
                        const auto face = data_word(raw.first(2));
                        if (face != 0xffff) {
                            link(members.front(), face_rows, face, "faces");
                        }
                        return {std::move(members)};
                    }));
                }
            }
        }

        /// @brief 发布形状声明实际使用的源字段和数组；偏移槽保留原数值。
        DataValue shape_fields(ByteSpan data, std::size_t at, SourceTargets &targets, std::stop_token stop) {
            constexpr SourceWord prefix[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                {"refCount", 16, 8, "u64 LE"},
                {"type", 24, 1, "u8"},
                {"dispatchType", 25, 1, "u8"},
                {"flags", 26, 2, "u16 LE", true},
                {"numShapeKeyBits", 28, 1, "u8"},
                {"properties", 32, 16, "hknpShapeProperties"},
                {"userData", 48, 8, "u64 LE", true}};
            constexpr SourceWord convex[] = {{"hull", 0, 48, "hknpConvexHull"},
                {"convexRadius", 48, 4, "f32 LE"},
                {"convexRadiusFactorForAabb", 52, 2, half_encoding, true},
                {"maxAllowedPenetration", 54, 2, half_encoding, true},
                {"mutationSignals", 56, 8, "i64 LE relative", true}};
            auto fields = source_words(data.subspan(at, 56), prefix, at);
            initialization_slot(fields, at);
            auto property_array = RelativeFields{data, targets, stop}.array(at + 32, RelativeElement::property);
            field_at(fields, at + 32).data.value = DataValue::Object{{"properties", std::move(property_array)}};
            const auto type = data[at + 24];
            if (type > 5 || !contains(data, at, 120)) {
                const auto layout = dynamic_type("hknpShape", type);
                if (layout && contains(data, at, physics_layout::types[layout].extent)) {
                    return DeclaredFields{data, targets, stop, {}}.value(layout, at);
                }
                return {std::move(fields)};
            }
            auto convex_fields = source_words(data.subspan(at + 56, 64), convex, at + 56);
            constexpr std::string_view names[] = {"vertices", "planes", "faces", "indices", "faceLinks", "vertexEdges"};
            constexpr SourceWord layout[] = {{"offset", 0, 4, "i32 LE", true}, {"size", 4, 4, "i32 LE"}};
            DataValue::Object hull;
            for (std::size_t index = 0; index < std::size(names); ++index) {
                const auto slot = at + 56 + index * 8;
                const auto raw = data.subspan(slot, 8);
                hull.push_back({std::string(names[index]),
                    with_encoding({source_words(raw, layout, slot)}, slot, "hkRelArrayView", raw)});
            }
            const auto vectors = [&](ByteSpan bytes, std::size_t stride) {
                const auto offset = static_cast<std::size_t>(bytes.data() - data.data());
                return source_records(bytes, offset, stride, [&](ByteSpan row, std::size_t offset) -> DataValue {
                    return {source_words(row, std::span(vector_fields).first(stride / 4), offset)};
                });
            };
            const auto bind_array = [&](std::size_t index, DataValue array) {
                auto &descriptor = std::get<DataValue::Object>(hull[index].data.value);
                const auto offset = *array.encoding->offset;
                bind_source_slot(
                    descriptor.front(), targets, std::format("{} +0x{:x}", names[index], offset), std::move(array));
            };
            const auto points = view(data, at + 56, 12);
            if (!points.empty()) {
                auto point_records = vectors(points, 12);
                const auto planes = view(data, at + 64, 16);
                if (!planes.empty()) {
                    hull_topology(data, at + 56, points, planes, point_records, hull, targets);
                    bind_array(1, vectors(planes, 16));
                }
                bind_array(0, std::move(point_records));
            }
            convex_fields.front().data.value = std::move(hull);
            fields.insert(fields.end(),
                std::make_move_iterator(convex_fields.begin()),
                std::make_move_iterator(convex_fields.end()));
            if (type == 3 && contains(data, at, 160)) {
                constexpr SourceWord cylinder[] = {{"a", 8, 16, "hkVector4"}, {"b", 24, 16, "hkVector4"}};
                auto members = source_words(data.subspan(at + 120, 40), cylinder, at + 120);
                project_vectors(members, data.subspan(at + 120, 40), at + 120, 8, 1);
                project_vectors(members, data.subspan(at + 120, 40), at + 120, 24, 1);
                fields.insert(
                    fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
            } else if (type == 5 && contains(data, at, 192)) {
                constexpr SourceWord box[] = {{"obb", 8, 64, "hkTransform"}};
                auto members = source_words(data.subspan(at + 120, 72), box, at + 120);
                project_vectors(members, data.subspan(at + 120, 72), at + 120, 8, 4);
                fields.insert(
                    fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
            }
            const auto shape_layout = dynamic_type("hknpShape", type);
            classify_ranges(fields, shape_layout, at);
            if (shape_layout && contains(data, at, physics_layout::types[shape_layout].extent)) {
                return with_encoding({std::move(fields)},
                    at,
                    std::string(physics_layout::types[shape_layout].name),
                    data.subspan(at, physics_layout::types[shape_layout].extent));
            }
            return {std::move(fields)};
        }

        /// @brief 本地约束存储按已核验的 atom 类型及固定范围展开。
        struct ConstraintAtom {
            std::string_view name;
            std::size_t offset, size;
            std::uint16_t type;
        };

        DataValue atom_fields(const ConstraintAtom &atom, ByteSpan raw, std::size_t at) {
            constexpr SourceWord transforms[] = {{"type", 0, 2, "u16 LE"},
                {"transformA", 0x10, 64, "hkTransform"},
                {"transformB", 0x50, 64, "hkTransform"}};
            constexpr SourceWord ball_socket[] = {{"type", 0, 2, "u16 LE"},
                {"velocityStabilizationFactor", 2, 1, ufloat8_encoding, true},
                {"enableLinearImpulseLimit", 3, 1, "u8"},
                {"tauFactor", 4, 4, "f32 LE"},
                {"dampingFactor", 8, 4, "f32 LE"},
                {"inertiaStabilizationFactor", 12, 4, "f32 LE"}};
            constexpr SourceWord angular_2d[] = {{"type", 0, 2, "u16 LE"},
                {"freeRotationAxis", 2, 1, "u8"},
                {"bodySpaceIndex", 3, 1, "u8"},
                {"tauFactor", 4, 4, "f32 LE"},
                {"dampingFactor", 8, 4, "f32 LE"}};
            constexpr SourceWord angular[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"limitAxis", 3, 1, "u8"},
                {"cosineAxis", 4, 1, "u8"},
                {"bodySpaceIndex", 5, 1, "u8"},
                {"minAngle", 8, 4, "f32 LE"},
                {"maxAngle", 12, 4, "f32 LE"},
                {"stiffness", 16, 12, "hknpConstraintAtomStiffness"}};
            constexpr SourceWord twist[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"twistAxis", 3, 1, "u8"},
                {"refAxis", 4, 1, "u8"},
                {"bodySpaceIndex", 5, 1, "u8"},
                {"minAngle", 8, 4, "f32 LE"},
                {"maxAngle", 12, 4, "f32 LE"},
                {"stiffness", 16, 12, "hknpConstraintAtomStiffness"}};
            constexpr SourceWord cone[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"twistAxisInA", 3, 1, "u8"},
                {"refAxisInB", 4, 1, "u8"},
                {"padding", 5, 1, "u8"},
                {"stiffness", 8, 12, "hknpConstraintAtomStiffness"},
                {"minAngle", 20, 4, "f32 LE"},
                {"maxAngle", 24, 4, "f32 LE"},
                {"invCosMinAngle", 28, 4, "f32 LE"},
                {"invCosMaxAngle", 32, 4, "f32 LE"},
                {"tanMinAngle", 36, 4, "f32 LE"},
                {"tanMaxAngle", 40, 4, "f32 LE"}};
            constexpr SourceWord friction[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"firstFrictionAxis", 3, 1, "u8"},
                {"numFrictionAxes", 4, 1, "u8"},
                {"maxFrictionTorque", 8, 4, "f32 LE"}};
            constexpr SourceWord motor[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"motorAxis", 3, 1, "u8"},
                {"bodySpaceIndex", 4, 1, "u8"},
                {"initializedOffset", 6, 2, "i16 LE"},
                {"previousTargetAngleOffset", 8, 2, "i16 LE"},
                {"motor", 16, 8, "i64 LE relative", true},
                {"targetAngle", 32, 4, "f32 LE"},
                {"correspondingAngLimitSolverResultOffset", 36, 2, "i16 LE"}};
            constexpr SourceWord ragdoll_motors[] = {{"type", 0, 2, "u16 LE"},
                {"isEnabled", 2, 1, "u8"},
                {"bodySpaceIndex", 3, 1, "u8"},
                {"ragdollMotorMode", 4, 1, "u8"},
                {"initializedOffset", 6, 2, "i16 LE"},
                {"previousTargetAnglesOffset", 8, 2, "i16 LE"},
                {"target_bRca", 16, 48, "hkMatrix3"},
                {"motors", 64, 24, "hkRelPtr[3]"}};
            constexpr SourceWord stabilization[] = {{"type", 0, 2, "u16 LE"},
                {"maxLinImpulse", 4, 4, "f32 LE"},
                {"maxAngImpulse", 8, 4, "f32 LE"},
                {"maxAngle", 12, 4, "f32 LE"}};
            constexpr SourceWord stiffness[] = {
                {"strength", 0, 4, "f32 LE"}, {"damping", 4, 4, "f32 LE"}, {"type", 8, 1, "u8"}};
            std::span<const SourceWord> layout;
            std::string_view type_name = "constraint atom";
            switch (atom.type) {
            case 2:
                layout = transforms;
                type_name = "hknpSetLocalTransformsConstraintAtom";
                break;
            case 5:
                layout = ball_socket;
                type_name = "hknpBallSocketConstraintAtom";
                break;
            case 12:
                layout = angular_2d;
                type_name = "hknp2dAngConstraintAtom";
                break;
            case 14:
                layout = angular;
                type_name = "hknpAngLimitConstraintAtom";
                break;
            case 15:
                layout = twist;
                type_name = "hknpTwistLimitConstraintAtom";
                break;
            case 16:
                layout = cone;
                type_name = "hknpConeLimitConstraintAtom";
                break;
            case 17:
                layout = friction;
                type_name = "hknpAngFrictionConstraintAtom";
                break;
            case 18:
                layout = motor;
                type_name = "hknpAngMotorConstraintAtom";
                break;
            case 19:
                layout = ragdoll_motors;
                type_name = "hknpRagdollMotorConstraintAtom";
                break;
            case 23:
                layout = stabilization;
                type_name = "hknpSetupStabilizationAtom";
                break;
            }
            auto fields = source_words(raw, layout, at);
            if (atom.type == 2) {
                project_vectors(fields, raw, at, 0x10, 4);
                project_vectors(fields, raw, at, 0x50, 4);
            } else if (atom.type >= 14 && atom.type <= 16) {
                const std::size_t offset = atom.type == 16 ? 8 : 16;
                auto members = source_words(raw.subspan(offset, 12), stiffness, at + offset);
                field_at(members, at + offset + 9) = {
                    "paddings", byte_array(raw.subspan(offset + 9, 3), at + offset + 9)};
                field_at(fields, at + offset).data.value = std::move(members);
            } else if (atom.type == 19) {
                project_vectors(fields, raw, at, 0x10, 3);
                constexpr SourceWord slots[] = {{"[0]", 0, 8, "i64 LE relative", true},
                    {"[1]", 8, 8, "i64 LE relative", true},
                    {"[2]", 16, 8, "i64 LE relative", true}};
                field_at(fields, at + 0x40).data.value = source_words(raw.subspan(0x40, 24), slots, at + 0x40);
            }
            classify_ranges(fields, declared_type(type_name), at);
            return with_encoding({std::move(fields)}, at, std::string(type_name), raw);
        }

        /** @brief 两侧反射与构造写入一致；仅在完整原始 atom tag 序列吻合时展开派生结构。
         * @note MP 0x0B524AAC / 0x0B79548D，SP 0x0BC582DC / 0x0BEC65ED。
         */
        DataValue constraint_fields(ByteSpan data, std::size_t at, SourceTargets &targets, std::stop_token stop) {
            constexpr SourceWord base[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                {"refCount", 16, 8, "u64 LE"},
                {"type", 24, 1, "u8"},
                {"numNonDirectlySolvedAtoms", 25, 1, "u8"},
                {"violationAccelerationThreshold", 26, 2, half_encoding, true},
                {"bitfieldSolverResultsForComputingAcceleration", 28, 4, "u32 LE", true},
                {"userData", 32, 8, "u64 LE", true}};
            constexpr ConstraintAtom hinge[] = {{"transforms", 0x30, 0x90, 2},
                {"setupStabilization", 0xc0, 0x10, 23},
                {"angMotor", 0xd0, 0x30, 18},
                {"angFriction", 0x100, 0x10, 17},
                {"angLimit", 0x110, 0x20, 14},
                {"2dAng", 0x130, 0x10, 12},
                {"ballSocket", 0x140, 0x10, 5}};
            constexpr ConstraintAtom ordinary_hinge[] = {{"transforms", 0x30, 0x90, 2},
                {"setupStabilization", 0xc0, 0x10, 23},
                {"2dAng", 0xd0, 0x10, 12},
                {"ballSocket", 0xe0, 0x10, 5}};
            constexpr ConstraintAtom ragdoll[] = {{"transforms", 0x30, 0x90, 2},
                {"setupStabilization", 0xc0, 0x10, 23},
                {"ragdollMotors", 0xd0, 0x60, 19},
                {"angFriction", 0x130, 0x10, 17},
                {"twistLimit", 0x140, 0x20, 15},
                {"coneLimit", 0x160, 0x30, 16},
                {"planesLimit", 0x190, 0x30, 16},
                {"ballSocket", 0x1c0, 0x10, 5}};
            const auto type = data[at + 24];
            std::span<const ConstraintAtom> atoms;
            if (type == 1) {
                atoms = ordinary_hinge;
            } else if (type == 2) {
                atoms = hinge;
            } else if (type == 4) {
                atoms = ragdoll;
            }
            auto fields = source_words(data.subspan(at, 40), base, at);
            initialization_slot(fields, at);
            if (atoms.empty()) {
                const auto layout = dynamic_type("hknpConstraintData", type);
                if (layout && contains(data, at, physics_layout::types[layout].extent)) {
                    return DeclaredFields{data, targets, stop, {}}.value(layout, at);
                }
                return with_encoding({std::move(fields)}, at, "hknpConstraintData", data.subspan(at, 40));
            }
            const auto size = atoms.back().offset + atoms.back().size;
            if (!contains(data, at, size) || !std::ranges::all_of(atoms, [&](const ConstraintAtom &atom) {
                return data_word(data.subspan(at + atom.offset, 2)) == atom.type;
            })) {
                return with_encoding({std::move(fields)}, at, "hknpConstraintData", data.subspan(at, 40));
            }
            fields.push_back(source_range("Bytes", at + 40, data.subspan(at + 40, 8)));
            DataValue::Object atom_views;
            for (const auto &atom : atoms) {
                auto view = atom_fields(atom, data.subspan(at + atom.offset, atom.size), at + atom.offset);
                auto &members = std::get<DataValue::Object>(view.value);
                const auto motor_slot = [&](asset::DataField &field, std::size_t offset) {
                    if (const auto target = relative(data, offset, 32)) {
                        bind_source_slot(
                            field, targets, std::format("Motor +0x{:x}", *target), motor_fields(data, *target));
                    } else if (!data_word(field.data.encoding->bytes)) {
                        field.data.value = std::monostate{};
                    }
                };
                if (atom.type == 18) {
                    motor_slot(field_at(members, at + atom.offset + 16), at + atom.offset + 16);
                } else if (atom.type == 19) {
                    auto &motors = std::get<DataValue::Object>(field_at(members, at + atom.offset + 64).data.value);
                    for (std::size_t i = 0; i < motors.size(); ++i) {
                        motor_slot(motors[i], at + atom.offset + 64 + i * 8);
                    }
                }
                atom_views.push_back({std::string(atom.name), std::move(view)});
            }
            fields.push_back({"atoms",
                with_encoding({std::move(atom_views)}, at + 0x30, "atoms", data.subspan(at + 0x30, size - 0x30))});
            classify_ranges(fields, dynamic_type("hknpConstraintData", type), at);
            return with_encoding({std::move(fields)},
                at,
                type == 1       ? "hknpHingeConstraintData"
                    : type == 2 ? "hknpLimitedHingeConstraintData"
                                : "hknpRagdollConstraintData",
                data.subspan(at, size));
        }

        /** @brief 将 DATA 中已核验的记录范围按真实偏移插入，间隙及附加数据保留为源字节。 */
        bool relative_data_fields(const Tag0Block &block,
            const RelativeRecords &records,
            std::uint32_t bodies,
            std::uint32_t constraints,
            DataValue &output,
            SourceTargets &targets,
            std::stop_token stop) {
            constexpr SourceWord system_layout[] = {{"sizeAndFlags", 8, 8, "u64 LE", true},
                {"refCount", 16, 8, "u64 LE"},
                {"bodies_offset", 24, 8, "i64 LE relative", true},
                {"body_count", 32, 4, "i32 LE"},
                {"body_capacityAndFlags", 36, 4, "i32 LE", true},
                {"constraints_offset", 40, 8, "i64 LE relative", true},
                {"constraint_count", 48, 4, "i32 LE"},
                {"constraint_capacityAndFlags", 52, 4, "i32 LE", true}};
            static constexpr SourceWord constraint_layout[] = {{"bodyA", 0, 8, "hknpBodyId LE", true},
                {"bodyB", 8, 8, "hknpBodyId LE", true},
                {"settings_offset", 16, 8, "i64 LE relative", true},
                {"name_offset", 24, 8, "i64 LE relative", true},
                {"name_bytes", 32, 4, "i32 LE"},
                {"name_capacityAndFlags", 36, 4, "i32 LE", true}};
            struct Range {
                std::size_t offset, size;
                asset::DataField field;
            };
            const auto data = records.data;
            std::vector<Range> ranges;
            std::vector<std::size_t> body_links;
            auto system = source_words(data.subspan(records.system, system_width), system_layout, records.system);
            initialization_slot(system, records.system);
            const auto add_records = [&](std::size_t at,
                                         std::size_t size,
                                         std::size_t stride,
                                         std::size_t slot,
                                         std::string name,
                                         auto project) {
                auto table = source_records(data.subspan(at, size), at, stride, project);
                bind_source_slot(field_at(system, records.system + slot), targets, name, table);
                ranges.push_back({at, size, {std::move(name), std::move(table)}});
            };
            if (bodies) {
                add_records(*records.bodies,
                    bodies * body_stride,
                    body_stride,
                    24,
                    "body_records",
                    [&](ByteSpan bytes, std::size_t at) -> DataValue {
                    auto fields = body_fields(bytes, at);
                    if (const auto shape = relative(data, at, 56); shape && *shape >= 48) {
                        auto view = shape_fields(data, *shape, targets, stop);
                        bind_source_slot(
                            fields.front(), targets, std::format("Shape +0x{:x}", *shape), std::move(view));
                    }
                    bind_name(data, at + 64, fields, targets);
                    if (const auto mass = relative(data, at + 0x60, 0x30); mass && *mass >= 48) {
                        bind_source_slot(field_at(fields, at + 0x60),
                            targets,
                            std::format("Mass distribution +0x{:x}", *mass),
                            mass_distribution_fields(data, *mass));
                    }
                    body_links.push_back(targets.size());
                    targets.push_back({std::nullopt, {fields}});
                    return {std::move(fields)};
                });
            }
            if (constraints) {
                add_records(*records.constraints,
                    constraints * constraint_stride,
                    constraint_stride,
                    40,
                    "constraint_records",
                    [&](ByteSpan bytes, std::size_t at) -> DataValue {
                    auto fields = source_words(bytes, constraint_layout, at);
                    for (const auto slot : {at, at + 8}) {
                        const auto index = word(data, slot);
                        if (index < body_links.size()) {
                            field_at(fields, slot).data.value = asset::DataLocalLink{
                                body_links[index], std::format("Body [{}]", index), data_word(data.subspan(slot, 8))};
                        }
                    }
                    if (const auto settings = relative(data, at + 16, 40); settings && *settings >= 48) {
                        bind_source_slot(field_at(fields, at + 16),
                            targets,
                            std::format("Constraint +0x{:x}", *settings),
                            constraint_fields(data, *settings, targets, stop));
                    }
                    bind_name(data, at + 24, fields, targets);
                    return {std::move(fields)};
                });
            }
            if (!contains(data, 32, 536) || records.system < 568) {
                return false;
            }
            ranges.push_back({32, 536, {"HavokPhysicsAsset", RelativeFields{data, targets, stop}.root({system})}});
            ranges.push_back({records.system,
                system_width,
                {"system",
                    with_encoding(
                        {std::move(system)}, records.system, "bytes", data.subspan(records.system, system_width))}});
            std::ranges::sort(ranges, {}, &Range::offset);
            auto cursor = block.content_offset();
            DataValue::Object fields;
            for (auto &range : ranges) {
                if (range.offset < cursor || stop.stop_requested()) {
                    return false;
                }
                if (range.offset > cursor) {
                    fields.push_back(source_range("Bytes", cursor, data.subspan(cursor, range.offset - cursor)));
                }
                fields.push_back(std::move(range.field));
                cursor = range.offset + range.size;
            }
            if (cursor < data.size()) {
                fields.push_back(source_range("Bytes", cursor, data.subspan(cursor)));
            }
            output.value = std::move(fields);
            return true;
        }
    }

    asset::DataValue physics_payload_fields(ByteSpan bytes,
        std::uint32_t bodies,
        std::uint32_t constraints,
        diagnostics::Failure &issue,
        std::stop_token stop) {
        Tag0Block root;
        if (!read_tag0_block(bytes, 0, bytes.size(), root, stop)) {
            issue = {"unsupported_content", "FF25 physics payload has no verified TAG0 directory"};
            return source_range("Payload bytes", 0, bytes).data;
        }
        Tag0Views views;
        SourceTargets targets;
        if (const auto *sdk = root.child("SDKV"); sdk && sdk->size == 16) {
            const auto version = sdk->content(bytes);
            views.emplace(sdk->offset,
                DataValue{DataValue::Object{{"version",
                    with_encoding({std::string(reinterpret_cast<const char *>(version.data()), version.size())},
                        sdk->content_offset(),
                        "ASCII[8]",
                        version)}}});
        }
        RelativeRecords records;
        DataValue fields;
        if (const auto *data = root.child("DATA"); data &&
            relative_records(bytes, bodies, constraints, records, issue) &&
            relative_data_fields(*data, records, bodies, constraints, fields, targets, stop)) {
            views.emplace(data->offset, std::move(fields));
        } else {
            targets.clear();
            if (issue.code.empty()) {
                issue = {"invalid_content", "FF25 physics payload has no separable DATA record ranges"};
            }
        }
        return tag0_data(bytes, root, std::move(views), std::move(targets));
    }

    bool read_physics_asset(ByteSpan bytes,
        std::uint32_t bodies,
        std::uint32_t constraints,
        asset::ModelPhysics &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto invalid = [&]() {
            failure = {"invalid_content", "FF25 collision TAG0 has invalid relative records"};
            return false;
        };
        RelativeRecords records;
        if (!relative_records(bytes, bodies, constraints, records, failure)) {
            return false;
        }
        const auto data = records.data;
        asset::ModelPhysics result;
        for (std::uint32_t i = 0; i < bodies; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = *records.bodies + i * body_stride;
            auto &body = result.bodies.emplace_back();
            body.position = vector<3>(data, row + 16);
            body.orientation = vector<4>(data, row + 32);
            float norm = 0;
            for (float v : body.orientation) {
                norm += v * v;
            }
            if (!finite(body.position) || !finite(body.orientation) || std::abs(norm - 1) > .002f ||
                !name(data, row + 64, body.name)) {
                return invalid();
            }
            const auto target = relative(data, row, 56);
            if (target && *target >= 48) {
                shape(data, *target, body);
            } else if (data_word(data.subspan(row, 8))) {
                return invalid();
            }
        }
        for (std::uint32_t i = 0; i < constraints; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = *records.constraints + i * constraint_stride;
            auto &constraint = result.constraints.emplace_back();
            constraint.bodies = {word(data, row), word(data, row + 8)};
            const auto target = relative(data, row + 16, 40);
            if (constraint.bodies[0] >= bodies || constraint.bodies[1] >= bodies ||
                !name(data, row + 24, constraint.name) || !target || *target < 48) {
                return invalid();
            }
            const auto type = data[*target + 24];
            constraint.type = type == 2 ? "LimitedHinge" : type == 4 ? "Ragdoll" : std::format("type {}", type);
            if (type == 2 && contains(data, *target, 336) && data[*target + 0x110] == 14) {
                const auto limits = vector<2>(data, *target + 0x118);
                if (finite(limits)) {
                    constraint.angle_limits = limits;
                }
            }
        }
        output.bodies = std::move(result.bodies);
        output.constraints = std::move(result.constraints);
        return true;
    }

    bool align_physics(const asset::SkeletonData &skeleton, asset::ModelPhysics &physics) {
        // FF25 源名的 havok_ 前缀由原选择器剥离，后缀按骨骼命名空间计算原生键。
        // 参考点要共同支持同一个轴系、缩放和平移；只在本次实际配对内使用。
        std::vector<std::pair<Vec3, Vec3>> pairs;
        std::set<std::string> matched_keys;
        for (const auto &body : physics.bodies) {
            if (!body.name.starts_with("havok_") || body.name.size() <= 6) {
                continue;
            }
            const auto key = std::format("{:016x}", name_exchange::bone_hash(std::string_view(body.name).substr(6)));
            const auto bone = std::ranges::find(skeleton.bones, key, &asset::Bone::identifier);
            if (bone != skeleton.bones.end()) {
                if (!matched_keys.insert(key).second ||
                    std::ranges::find(bone + 1, skeleton.bones.end(), key, &asset::Bone::identifier) !=
                        skeleton.bones.end()) {
                    return false;
                }
                const auto &p = body.position;
                pairs.push_back({Vec3{-p[1], -p[2], p[0]}, bone->reference_world.translation});
            }
        }
        if (pairs.size() < 4 || pairs.size() * 2 < physics.bodies.size()) {
            return false;
        }
        if (!skeleton.bind_pose_verified) {
            return true;
        }
        Vec3 a{}, b{};
        for (const auto &[p, q] : pairs) {
            a = add(a, p);
            b = add(b, q);
        }
        a = scale(a, 1.f / float(pairs.size()));
        b = scale(b, 1.f / float(pairs.size()));
        float variance = 0, covariance = 0;
        Vec3 axes{}, low = pairs.front().second, high = low;
        for (const auto &[p, q] : pairs) {
            const auto u = subtract(p, a), v = subtract(q, b);
            for (std::size_t i = 0; i < 3; ++i) {
                axes[i] += u[i] * u[i];
                low[i] = (std::min)(low[i], q[i]);
                high[i] = (std::max)(high[i], q[i]);
            }
            variance += dot(u, u);
            covariance += dot(u, v);
        }
        if (variance <= 0 || std::ranges::min(axes) <= variance * .001f) {
            return true;
        }
        const auto ratio = covariance / variance;
        const auto translation = subtract(b, scale(a, ratio));
        if (!std::isfinite(ratio) || ratio <= 0 || !finite(translation)) {
            return true;
        }

        // 刚体原点与参考骨骼原点可有小偏移。用实际匹配骨骼的完整跨度核对最大和整体误差。
        const auto span = subtract(high, low);
        const auto spread = dot(span, span);
        float squared_error = 0;
        for (const auto &[p, q] : pairs) {
            const auto error = subtract(add(scale(p, ratio), translation), q);
            const auto squared = dot(error, error);
            if (squared > .000225f * spread) {
                return true;
            }
            squared_error += squared;
        }
        if (squared_error > .000025f * spread * static_cast<float>(pairs.size())) {
            return true;
        }
        physics.model_from_physics = std::array<float, 16>{
            0, 0, ratio, 0, -ratio, 0, 0, 0, 0, -ratio, 0, 0, translation[0], translation[1], translation[2], 1};
        return true;
    }
}
