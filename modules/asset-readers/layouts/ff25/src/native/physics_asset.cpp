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
        using PhysicsLayouts = physics_layout::Layouts;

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
        std::optional<ByteSpan> name_bytes(ByteSpan data, std::size_t slot, std::size_t count_at) {
            const auto count = word(data, count_at);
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
        bool name(ByteSpan data, std::size_t slot, std::size_t count_at, std::string &output) {
            const auto text = name_bytes(data, slot, count_at);
            if (!text) {
                return false;
            }
            if (!text->empty()) {
                output.assign(reinterpret_cast<const char *>(text->data()), text->size() - 1);
            }
            return true;
        }

        /// @brief 已核验的相对布局固定范围。位置以 TAG0 起点为基准。
        struct RelativeRecords {
            ByteSpan data;
            std::size_t system;
            std::optional<std::size_t> bodies, constraints;
        };

        bool relative_records(ByteSpan bytes,
            const PhysicsLayouts &declarations,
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
            if (bytes.size() < declarations.minimum_target || text(4, 4) != "TAG0" || text(12, 4) != "SDKV" ||
                text(16, 8) != declarations.sdk_version || extent(0) != bytes.size() || extent(8) != 16 ||
                text(28, 4) != "DATA") {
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
            const auto &root = declarations.record("Root");
            const auto &layout = declarations.record("System");
            if (!contains(data, declarations.root_offset, root.at("physicsSystemData") + sizeof(std::uint64_t))) {
                return invalid();
            }
            const auto system = relative(data, declarations.root_offset + root.at("physicsSystemData"), layout.size);
            if (!system || *system < declarations.minimum_target ||
                word(data, *system + layout.at("body_count")) != bodies ||
                word(data, *system + layout.at("constraint_count")) != constraints || bodies > 4096 ||
                constraints > 8192) {
                return invalid();
            }
            const auto primary =
                relative(data, *system + layout.at("bodies_offset"), bodies * declarations.record("Body").size);
            const auto secondary = relative(
                data, *system + layout.at("constraints_offset"), constraints * declarations.record("Constraint").size);
            if ((bodies && (!primary || *primary < declarations.minimum_target)) ||
                (constraints && (!secondary || *secondary < declarations.minimum_target))) {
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
        ByteSpan view(ByteSpan data, std::size_t at, std::size_t stride, const PhysicsLayouts &declarations) {
            const auto &record = declarations.record("RelArrayView");
            if (!contains(data, at, record.size)) {
                return {};
            }
            const auto offset_at = at + record.at("offset");
            const auto offset = std::bit_cast<std::int32_t>(word(data, offset_at));
            const auto count = std::bit_cast<std::int32_t>(word(data, at + record.at("size")));
            const auto magnitude = offset < 0 ? std::uint64_t(-std::int64_t(offset)) : std::uint64_t(offset);
            if (!offset || count < 0 || (offset < 0 ? magnitude > offset_at : magnitude > data.size() - offset_at)) {
                return {};
            }
            const auto target = offset < 0 ? offset_at - magnitude : offset_at + magnitude;
            if (std::size_t(count) > (data.size() - target) / stride) {
                return {};
            }
            return data.subspan(target, std::size_t(count) * stride);
        }
        /** @brief 源顶点与邻接源平面互相约束，据此生成凸体检查网格。 */
        void convex_shape(
            ByteSpan data, std::size_t at, asset::CollisionBody &body, const PhysicsLayouts &declarations) {
            const auto &convex = declarations.record("Convex");
            const auto &hull = declarations.record("Hull");
            const auto first = at + convex.at("hull");
            const auto vertex_stride = declarations.hull_strides.at("vertices");
            const auto plane_stride = declarations.hull_strides.at("planes");
            const auto points = view(data, first + hull.at("vertices"), vertex_stride, declarations);
            const auto planes = view(data, first + hull.at("planes"), plane_stride, declarations);
            if (points.size() < 4 * vertex_stride || planes.size() < 4 * plane_stride ||
                points.size() > vertex_stride * 1024 || planes.size() > plane_stride * 2048 ||
                points.data() < data.data() + at + convex.size || planes.data() < points.data() + points.size() ||
                planes.data() - (points.data() + points.size()) >= 16) {
                return;
            }
            std::vector<Vec3> vertices;
            for (std::size_t i = 0; i < points.size(); i += vertex_stride) {
                const auto v = vector<3>(points, i);
                if (!finite(v)) {
                    return;
                }
                vertices.push_back(v);
            }
            std::vector<std::array<std::uint32_t, 3>> triangles;
            std::vector<unsigned> incidence(vertices.size());
            for (std::size_t i = 0; i < planes.size(); i += plane_stride) {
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
        void shape(ByteSpan data, std::size_t at, asset::CollisionBody &body, const PhysicsLayouts &declarations) {
            const auto &convex = declarations.record("Convex");
            const auto &hull = declarations.record("Hull");
            const auto type = data[at + declarations.record("Shape").at("type")];
            body.shape = type == declarations.convex ? "CONVEX"
                : type == declarations.sphere        ? "SPHERE"
                : type == declarations.capsule       ? "CAPSULE"
                                                     : std::format("type {}", type);
            if (!contains(data, at, convex.size)) {
                return;
            }
            const auto radius = scalar(data, at + convex.at("convexRadius"));
            if (type == declarations.convex) {
                if (radius == 0) {
                    convex_shape(data, at, body, declarations);
                }
                return;
            }
            if (type != declarations.sphere && type != declarations.capsule) {
                return;
            }
            const auto vertex_stride = declarations.hull_strides.at("vertices");
            const auto vertex_slot = at + convex.at("hull") + hull.at("vertices");
            const auto points = view(data, vertex_slot, vertex_stride, declarations);
            const auto size = type == declarations.sphere ? vertex_stride : vertex_stride * 2;
            const auto offset =
                std::bit_cast<std::int32_t>(word(data, vertex_slot + declarations.record("RelArrayView").at("offset")));
            if (points.size() != size ||
                std::ranges::find(declarations.round_vertex_offsets, offset) ==
                    declarations.round_vertex_offsets.end() ||
                !std::isfinite(radius) || radius <= 0) {
                return;
            }
            const auto a = vector<3>(points, 0), b = vector<3>(points, size - vertex_stride);
            if (finite(a) && finite(b)) {
                body.radius = radius;
                round_shape(body, a, b, radius);
            }
        }

        using SourceTargets = std::vector<asset::DataLocalTarget>;

        void initialization_slot(DataValue::Object &fields, std::size_t at);
        DataValue motor_fields(const PhysicsLayouts &declarations, ByteSpan data, std::size_t at);
        DataValue shape_property_fields(const PhysicsLayouts &declarations,
            ByteSpan data,
            std::size_t at,
            SourceTargets &targets,
            std::stop_token stop);

        std::uint16_t declared_type(const PhysicsLayouts &declarations, std::string_view name) {
            const auto found = std::ranges::find(declarations.types, name, &physics_layout::Type::name);
            return found == std::end(declarations.types)
                ? 0
                : static_cast<std::uint16_t>(found - std::begin(declarations.types));
        }

        /// @brief 只分类同一原生声明中已定位的间隙，不以全零值推断填充。
        void classify_ranges(
            const PhysicsLayouts &declarations, DataValue::Object &fields, std::uint16_t id, std::size_t base) {
            const auto &ranges = declarations.types[id].ranges;
            for (auto &field : fields) {
                if (field.name != "Bytes" || !field.data.encoding || !field.data.encoding->offset ||
                    *field.data.encoding->offset < base) {
                    continue;
                }
                const auto at = *field.data.encoding->offset;
                const auto raw = field.data.encoding->bytes;
                const auto relative = at - base;
                const auto found = std::ranges::find_if(ranges, [&](const auto &range) {
                    return relative >= range.offset && relative - range.offset <= range.bytes &&
                        raw.size() <= range.bytes - (relative - range.offset);
                });
                if (found == std::end(ranges)) {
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
        std::uint16_t dynamic_type(const PhysicsLayouts &declarations, std::string_view base, std::uint8_t value) {
            const auto &types = base == "hknpShape" ? declarations.shape_types : declarations.constraint_types;
            const auto found = types.find(value);
            return found == types.end() ? 0 : declared_type(declarations, found->second);
        }

        /** @brief 将共同原生声明投影为结构、定长数组及有界相对引用。
         * @note 仅 hkRelPtr/hkRelArray/hkRelArrayView 按已核验的相对编码跳转，普通指针不推测目标。
         */
        struct DeclaredFields {
            const PhysicsLayouts &declarations;
            ByteSpan data;
            SourceTargets &targets;
            std::stop_token stop;
            std::map<std::tuple<std::size_t, std::uint16_t, std::int32_t, bool>, std::size_t> links;

            DataValue value(std::uint16_t id, std::size_t at, unsigned depth = 0) {
                const auto &type = declarations.types[id];
                if (!id || !contains(data, at, type.extent)) {
                    return {};
                }
                if (type.name == "hknpConstraintMotor" && contains(data, at, declarations.record("MotorBase").size)) {
                    return motor_fields(declarations, data, at);
                }
                if (type.name == "hknpShapePropertyBase" && contains(data, at, declarations.record("Property").size)) {
                    return shape_property_fields(declarations, data, at, targets, stop);
                }
                if ((type.name == "hknpShape" || type.name == "hknpConstraintData") && contains(data, at, 32)) {
                    const auto &record = declarations.record(type.name == "hknpShape" ? "Shape" : "ConstraintData");
                    const auto concrete = dynamic_type(declarations, type.name, data[at + record.at("type")]);
                    if (concrete && contains(data, at, declarations.types[concrete].extent)) {
                        return value(concrete, at, depth);
                    }
                }
                const auto raw = data.subspan(at, type.extent);
                if (depth > 48 || stop.stop_requested()) {
                    return with_encoding({asset::DataRawRange{raw.size()}}, at, std::string(type.name), raw);
                }
                const auto kind = type.format & 31;
                auto relative_id = id;
                while (relative_id && declarations.types[relative_id].name != "hkRelPtr" &&
                    declarations.types[relative_id].name != "hkRelArray" &&
                    declarations.types[relative_id].name != "hkRelArrayView") {
                    const auto &base = declarations.types[relative_id];
                    relative_id =
                        base.members.empty() && base.parent && declarations.types[base.parent].extent == type.extent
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
                    const auto width = declarations.types[type.related].extent;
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
                    const auto &layout = declarations.types[relative_id];
                    const bool pointer = layout.name == "hkRelPtr";
                    const bool view = layout.name == "hkRelArrayView";
                    const auto &encoding = declarations.record(pointer ? "RelPtr" : view ? "RelArrayView" : "RelArray");
                    if (encoding.size > raw.size()) {
                        return with_encoding({asset::DataRawRange{raw.size()}}, at, type.name, raw);
                    }
                    const auto &offset = encoding.fields.at("offset");
                    const auto offset_bytes = raw.subspan(offset.offset, offset.width);
                    const auto token = data_word(offset_bytes);
                    const auto slot = at + offset.offset;
                    DataValue::Object fields{
                        {"offset", with_encoding({asset::DataSymbol{token, {}}}, slot, offset.encoding, offset_bytes)}};
                    std::int32_t count = 1;
                    if (!pointer) {
                        const auto &size = encoding.fields.at("size");
                        const auto bytes = raw.subspan(size.offset, size.width);
                        count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(bytes)));
                        fields.push_back(
                            {"size", with_encoding({std::int64_t(count)}, at + size.offset, size.encoding, bytes)});
                        if (!view) {
                            const auto &capacity = encoding.fields.at("capacityAndFlags");
                            const auto flags = raw.subspan(capacity.offset, capacity.width);
                            fields.push_back({"capacityAndFlags",
                                with_encoding({asset::DataSymbol{data_word(flags), {}}},
                                    at + capacity.offset,
                                    capacity.encoding,
                                    flags)});
                        }
                    }
                    if (!token) {
                        fields.front().data.value = std::monostate{};
                    } else if (layout.related && count >= 0) {
                        const auto width = declarations.types[layout.related].extent;
                        if (width && std::size_t(count) <= data.size() / width) {
                            const auto bytes = view ? native::view(data, at, width, declarations)
                                                    : relative(data, slot, std::size_t(count) * width)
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
                                fields.front().data.value = asset::DataLocalLink{
                                    index, std::format("{} +0x{:x}", pointer ? "Object" : "Elements", target), token};
                            }
                        }
                    }
                    result.value = std::move(fields);
                } else {
                    DataValue::Object fields;
                    for (auto scope = id; scope; scope = declarations.types[scope].parent) {
                        const auto &owner = declarations.types[scope];
                        for (const auto &member : owner.members) {
                            const auto width = declarations.types[member.type].extent;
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
                    classify_ranges(declarations, ordered, id, at);
                    for (auto scope = id; scope; scope = declarations.types[scope].parent) {
                        if (declarations.types[scope].name == "hkReferencedObject") {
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

        using physics_layout::RelativeElement;

        /** @brief MP/SP 编译声明一致的 hkRelArray、hkRelString 及物理资产附加记录。
         * @note 两侧 HavokPhysicsAsset 分别为 TYPE 0x0D0C9EB0 / 0x0D5E6CD0，宽 536 B。
         */
        struct RelativeFields {
            const PhysicsLayouts &declarations;
            ByteSpan data;
            SourceTargets &targets;
            std::stop_token stop;

            DataValue array(std::size_t at, RelativeElement element) const {
                const auto &layout = declarations.record("RelArray");
                const auto raw = data.subspan(at, layout.size);
                auto fields = source_words(raw, layout.words, at);
                const auto slot = at + layout.at("offset");
                const auto count = std::bit_cast<std::int32_t>(word(data, at + layout.at("size")));
                const std::size_t width = element == RelativeElement::boolean || element == RelativeElement::character
                    ? 1
                    : element == RelativeElement::integer || element == RelativeElement::word ||
                        element == RelativeElement::real
                    ? 4
                    : element == RelativeElement::string   ? declarations.record("RelString").size
                    : element == RelativeElement::sfx      ? declarations.record("CustomEntrySFX").size
                    : element == RelativeElement::vfx      ? declarations.record("CustomEntryVFX").size
                    : element == RelativeElement::property ? declarations.record("PropertySlot").size
                                                           : declarations.record("ShapeTag").size;
                if (count < 0 || std::size_t(count) > data.size() / width || stop.stop_requested()) {
                    return with_encoding({std::move(fields)}, at, "hkRelArray", raw);
                }
                const auto location = relative(data, slot, std::size_t(count) * width);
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
                    bind_source_slot(field_at(fields, slot),
                        targets,
                        std::format("Elements +0x{:x}", *location),
                        std::move(elements));
                } else if (!count && !data_word(data.subspan(slot, 8))) {
                    fields.push_back(
                        {"Elements", source_records(ByteSpan{}, at, width, [](ByteSpan, std::size_t) -> DataValue {
                        return {};
                    })});
                }
                return with_encoding({std::move(fields)}, at, "hkRelArray", raw);
            }

            DataValue record(ByteSpan raw, std::size_t at, RelativeElement kind) const {
                if (kind == RelativeElement::property) {
                    const auto &layout = declarations.record("PropertySlot");
                    const auto slot = at + layout.at("object");
                    auto fields = source_words(raw, layout.words, at);
                    auto &field = field_at(fields, slot);
                    if (const auto target = relative(data, slot, declarations.record("Property").size)) {
                        bind_source_slot(field, targets, std::format("Property +0x{:x}", *target), property(*target));
                    } else if (!data_word(data.subspan(slot, 8))) {
                        field.data.value = std::monostate{};
                    }
                    return {std::move(fields)};
                }
                if (kind == RelativeElement::string) {
                    return {DataValue::Object{
                        {"data", array(at + declarations.record("RelString").at("data"), RelativeElement::character)}}};
                }
                if (kind == RelativeElement::sfx || kind == RelativeElement::vfx) {
                    const auto &layout =
                        declarations.record(kind == RelativeElement::sfx ? "CustomEntrySFX" : "CustomEntryVFX");
                    DataValue::Object fields{
                        {"velocityLimit", array(at + layout.at("velocityLimit"), RelativeElement::real)}};
                    if (kind == RelativeElement::sfx) {
                        fields.push_back(
                            {"dampeningLimit", array(at + layout.at("dampeningLimit"), RelativeElement::real)});
                    }
                    fields.push_back({"assetName", array(at + layout.at("assetName"), RelativeElement::string)});
                    return {std::move(fields)};
                }
                if (kind == RelativeElement::shape_tag) {
                    const auto &layout = declarations.record("ShapeTag");
                    auto fields = source_words(raw, layout.words, at);
                    const auto &padding = layout.fields.at("_m_padding");
                    field_at(fields, at + padding.offset) = {
                        "_m_padding", byte_array(raw.subspan(padding.offset, padding.width), at + padding.offset)};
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
                const auto &base = declarations.record("Property");
                const auto key = static_cast<std::uint16_t>(data_word(data.subspan(at + base.at("propertyKey"), 2)));
                if (const auto branch = declarations.property_types.find(key);
                    branch != declarations.property_types.end()) {
                    const auto type = declared_type(declarations, branch->second);
                    if (type && contains(data, at, declarations.types[type].extent)) {
                        return DeclaredFields{declarations, data, targets, stop, {}}.value(type, at);
                    }
                }
                const auto &shape_mass = declarations.record("ShapeMass");
                const auto compressed = key == declarations.compressed_mass && contains(data, at, shape_mass.size);
                auto fields = source_words(data.subspan(at, base.size), base.words, at);
                initialization_slot(fields, at);
                classify_ranges(declarations, fields, declared_type(declarations, "hknpShapePropertyBase"), at);
                if (compressed) {
                    const auto &mass = declarations.record("CompressedMass");
                    const auto start = at + shape_mass.at("compressedMassProperties");
                    const auto bytes = data.subspan(start, mass.size);
                    auto members = source_words(bytes, mass.words, start);
                    constexpr SourceWord packed[] = {{"[0]", 0, 2, "i16 LE"},
                        {"[1]", 2, 2, "i16 LE"},
                        {"[2]", 4, 2, "i16 LE"},
                        {"[3]", 6, 2, "i16 LE"}};
                    for (const auto name : {"centerOfMass", "inertia", "majorAxisSpace"}) {
                        const auto &field = mass.fields.at(name);
                        const auto source = bytes.subspan(field.offset, field.width);
                        const auto component_at = start + field.offset;
                        auto values = source_words(source, packed, component_at);
                        auto &view = field_at(members, component_at).data.value;
                        if (name == std::string_view{"majorAxisSpace"}) {
                            view = std::move(values);
                        } else {
                            view = DataValue::Object{
                                {"values", with_encoding({std::move(values)}, component_at, "hkInt16[4]", source)}};
                        }
                    }
                    if (start > at + base.size) {
                        fields.push_back(source_range(
                            "Bytes", at + base.size, data.subspan(at + base.size, start - at - base.size)));
                    }
                    fields.push_back({"compressedMassProperties",
                        with_encoding({std::move(members)}, start, "hkCompressedMassProperties", bytes)});
                }
                return with_encoding({std::move(fields)},
                    at,
                    compressed ? "hknpShapeMassProperties" : "hknpShapePropertyBase",
                    data.subspan(at, compressed ? shape_mass.size : base.size));
            }

            DataValue constraint_group(std::size_t at) const {
                const auto &layout = declarations.record("ConstraintGroup");
                const auto &solver = declarations.record("DirectSolverSettings");
                const auto raw = data.subspan(at, layout.size);
                auto fields = source_words(raw, layout.words, at);
                const auto offset = layout.at("directSolverSettings");
                field_at(fields, at + offset).data.value =
                    source_words(raw.subspan(offset, solver.size), solver.words, at + offset);
                return with_encoding({std::move(fields)}, at, "hknpConstraintGroupCinfo", raw);
            }

            DataValue root(DataValue system) const {
                const auto &layout = declarations.record("Root");
                const auto base = declarations.root_offset;
                const auto raw = data.subspan(base, layout.size);
                auto fields = source_words(raw, layout.words, base);
                bind_source_slot(
                    field_at(fields, base + layout.at("physicsSystemData")), targets, "System", std::move(system));
                const auto group_slot = base + layout.at("constraintGroupCinfo");
                if (const auto group = relative(data, group_slot, declarations.record("ConstraintGroup").size)) {
                    bind_source_slot(
                        field_at(fields, group_slot), targets, "Constraint group", constraint_group(*group));
                }
                for (const auto &word : layout.words) {
                    if (const auto element = declarations.root_arrays.find(word.name);
                        element != declarations.root_arrays.end()) {
                        const auto at = base + word.offset;
                        field_at(fields, at).data = array(at, element->second);
                    }
                }
                const auto &table = declarations.record("MutableShapeTable");
                const auto at = base + layout.at("mutableShapeLookup");
                DataValue::Object entries{{"names", array(at + table.at("names"), RelativeElement::string)},
                    {"keys", array(at + table.at("keys"), RelativeElement::word)},
                    {"values", array(at + table.at("values"), RelativeElement::integer)}};
                field_at(fields, at).data = with_encoding(
                    {std::move(entries)}, at, "HavokPhysicsAsset::MutableShapeTable", data.subspan(at, table.size));
                return with_encoding({std::move(fields)}, base, "HavokPhysicsAsset", raw);
            }
        };

        DataValue shape_property_fields(const PhysicsLayouts &declarations,
            ByteSpan data,
            std::size_t at,
            SourceTargets &targets,
            std::stop_token stop) {
            return RelativeFields{declarations, data, targets, stop}.property(at);
        }

        void bind_name(
            ByteSpan data, std::size_t slot, std::size_t count_at, DataValue::Object &fields, SourceTargets &targets) {
            const auto text = name_bytes(data, slot, count_at);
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

        /** @brief 两侧 hknpRelBodyCinfo 源值，布局与碰撞体准备通用。 */
        DataValue::Object body_fields(const PhysicsLayouts &declarations, ByteSpan bytes, std::size_t at) {
            const auto &layout = declarations.record("Body");
            const auto &motion = declarations.record("Motion");
            auto fields = source_words(bytes, layout.words, at);
            project_vectors(fields, bytes, at, layout.at("position"), 1);
            project_vectors(fields, bytes, at, layout.at("orientation"), 1);
            const auto offset = layout.at("motionProperties");
            field_at(fields, at + offset).data.value =
                source_words(bytes.subspan(offset, motion.size), motion.words, at + offset);
            classify_ranges(declarations, fields, declared_type(declarations, "hknpRelBodyCinfo"), at);
            return fields;
        }

        DataValue mass_distribution_fields(const PhysicsLayouts &declarations, ByteSpan data, std::size_t at) {
            const auto &layout = declarations.record("Mass");
            const auto raw = data.subspan(at, layout.size);
            auto fields = source_words(raw, layout.words, at);
            for (const auto field : {"centerOfMassAndVolume", "majorAxisSpace", "inertiaTensor"}) {
                project_vectors(fields, raw, at, layout.at(field), 1);
            }
            return with_encoding({std::move(fields)}, at, "hknpMassDistribution", raw);
        }

        DataValue::Object derived_fields(
            ByteSpan data, std::size_t at, std::size_t parent_size, const RecordLayout &layout);

        /// @brief 按源类型选择马达，原始相对槽的解析仍由约束字段负责。
        DataValue motor_fields(const PhysicsLayouts &declarations, ByteSpan data, std::size_t at) {
            const auto &base = declarations.record("MotorBase");
            const auto type = data[at + base.at("type")];
            const auto branch = declarations.motor_variants.find(type);
            const auto derived = branch != declarations.motor_variants.end();
            const std::string_view type_name = derived ? std::string_view{branch->second} : "hknpConstraintMotor";
            const auto &layout = derived ? declarations.record(type_name) : base;
            auto fields = source_words(data.subspan(at, base.size), base.words, at);
            initialization_slot(fields, at);
            const auto &padding = base.fields.at("padding");
            field_at(fields, at + padding.offset) = {
                "padding", byte_array(data.subspan(at + padding.offset, padding.width), at + padding.offset)};
            const bool present = contains(data, at, layout.size);
            if (derived && present) {
                auto members = derived_fields(data, at, base.size, layout);
                fields.insert(
                    fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
            }
            classify_ranges(declarations, fields, declared_type(declarations, type_name), at);
            return with_encoding(
                {std::move(fields)}, at, std::string(type_name), data.subspan(at, present ? layout.size : base.size));
        }

        /** @brief 核验本凸包的 Face 切片和顶点索引，再按原始拓扑数组建立源内跳转。
         * @note MP TYPE 0x0D0E86B0 / 0x0D0E8710，SP TYPE 0x0D6054D0 / 0x0D605530。
         */
        void hull_topology(const PhysicsLayouts &declarations,
            ByteSpan data,
            std::size_t hull,
            ByteSpan points,
            ByteSpan planes,
            const DataValue &point_records,
            DataValue::Object &fields,
            SourceTargets &targets) {
            const auto &layout = declarations.record("Hull");
            const auto &face = declarations.record("HullFace");
            const auto &edge = declarations.record("HullEdge");
            const auto faces = view(data, hull + layout.at("faces"), face.size, declarations);
            const auto indices = view(data, hull + layout.at("indices"), 1, declarations);
            const auto nvertices = points.size() / declarations.hull_strides.at("vertices");
            const auto nplanes = planes.size() / declarations.hull_strides.at("planes");
            if (faces.size() / face.size != nplanes || indices.empty() ||
                std::ranges::any_of(indices, [nvertices](auto index) {
                return index >= nvertices;
            })) {
                return;
            }
            const auto first_index = face.at("firstIndex");
            const auto num_indices = face.at("numIndices");
            for (std::size_t at = 0; at < faces.size(); at += face.size) {
                const auto first = data_word(faces.subspan(at + first_index, 2));
                const auto count = faces[at + num_indices];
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
            const auto bind = [&](std::string_view name, DataValue records) {
                auto &descriptor = std::get<DataValue::Object>(field_at(fields, hull + layout.at(name)).data.value);
                const auto offset = *records.encoding->offset;
                auto &slot =
                    field_at(descriptor, hull + layout.at(name) + declarations.record("RelArrayView").at("offset"));
                bind_source_slot(slot, targets, std::format("{} +0x{:x}", name, offset), std::move(records));
            };
            static constexpr SourceWord index_layout[] = {{"vertexIndex", 0, 1, "u8"}};

            const auto vertex_rows = rows(point_records);
            auto index_records = source_records(
                indices, indices.data() - data.data(), 1, [&](ByteSpan raw, std::size_t at) -> DataValue {
                auto members = source_words(raw, index_layout, at);
                link(members.front(), vertex_rows, raw.front(), "vertices");
                return {std::move(members)};
            });
            const auto index_rows = rows(index_records);
            bind("indices", std::move(index_records));
            auto face_records = source_records(
                faces, faces.data() - data.data(), face.size, [&](ByteSpan raw, std::size_t at) -> DataValue {
                auto members = source_words(raw, face.words, at);
                link(
                    field_at(members, at + first_index), index_rows, data_word(raw.subspan(first_index, 2)), "indices");
                return {std::move(members)};
            });
            const auto face_rows = rows(face_records);
            bind("faces", std::move(face_records));

            const auto nfaces = faces.size() / face.size;
            const auto face_index = edge.at("faceIndex");
            const auto edge_index = edge.at("edgeIndex");
            for (const auto name : {"faceLinks", "vertexEdges"}) {
                const auto edges = view(data, hull + layout.at(name), edge.size, declarations);
                const auto count = name == std::string_view{"faceLinks"} ? indices.size() : nvertices;
                if (edges.size() != count * edge.size) {
                    continue;
                }
                bool bounded = true;
                for (std::size_t offset = 0; offset < edges.size(); offset += edge.size) {
                    const auto face_id = data_word(edges.subspan(offset + face_index, 2));
                    if (face_id != 0xffff &&
                        (face_id >= nfaces || edges[offset + edge_index] >= faces[face_id * face.size + num_indices])) {
                        bounded = false;
                        break;
                    }
                }
                if (bounded) {
                    bind(name,
                        source_records(edges,
                            edges.data() - data.data(),
                            edge.size,
                            [&](ByteSpan raw, std::size_t at) -> DataValue {
                        auto members = source_words(raw, edge.words, at);
                        const auto face_id = data_word(raw.subspan(face_index, 2));
                        if (face_id != 0xffff) {
                            link(field_at(members, at + face_index), face_rows, face_id, "faces");
                        }
                        return {std::move(members)};
                    }));
                }
            }
        }

        /// @brief 投影已读父类之后的派生范围，保留父类终点与新成员之间的原始间隙。
        DataValue::Object derived_fields(
            ByteSpan data, std::size_t at, std::size_t parent_size, const RecordLayout &layout) {
            auto words = layout.words;
            for (auto &field : words) {
                field.offset -= parent_size;
            }
            return source_words(data.subspan(at + parent_size, layout.size - parent_size), words, at + parent_size);
        }

        /// @brief 发布形状声明实际使用的源字段和数组；偏移槽保留原数值。
        DataValue shape_fields(const PhysicsLayouts &declarations,
            ByteSpan data,
            std::size_t at,
            SourceTargets &targets,
            std::stop_token stop) {
            const auto &shape = declarations.record("Shape");
            const auto &convex = declarations.record("Convex");
            auto fields = source_words(data.subspan(at, shape.size), shape.words, at);
            initialization_slot(fields, at);
            const auto properties = at + shape.at("properties");
            auto property_array = RelativeFields{declarations, data, targets, stop}.array(
                properties + declarations.record("ShapeProperties").at("properties"), RelativeElement::property);
            field_at(fields, properties).data.value = DataValue::Object{{"properties", std::move(property_array)}};
            const auto type = data[at + shape.at("type")];
            if (std::ranges::find(declarations.convex_projection, type) == declarations.convex_projection.end() ||
                !contains(data, at, convex.size)) {
                const auto layout = dynamic_type(declarations, "hknpShape", type);
                if (layout && contains(data, at, declarations.types[layout].extent)) {
                    return DeclaredFields{declarations, data, targets, stop, {}}.value(layout, at);
                }
                return {std::move(fields)};
            }
            auto convex_fields = derived_fields(data, at, shape.size, convex);
            const auto &layout = declarations.record("Hull");
            const auto &array = declarations.record("RelArrayView");
            const auto hull_at = at + convex.at("hull");
            auto hull = source_words(data.subspan(hull_at, layout.size), layout.words, hull_at);
            for (const auto &member : layout.words) {
                const auto slot = hull_at + member.offset;
                const auto raw = data.subspan(slot, array.size);
                field_at(hull, slot).data =
                    with_encoding({source_words(raw, array.words, slot)}, slot, "hkRelArrayView", raw);
            }
            const auto vectors = [&](ByteSpan bytes, std::size_t stride, std::size_t components) {
                const auto offset = static_cast<std::size_t>(bytes.data() - data.data());
                return source_records(bytes, offset, stride, [&](ByteSpan row, std::size_t offset) -> DataValue {
                    return {source_words(row, std::span(vector_fields).first(components), offset)};
                });
            };
            const auto bind_array = [&](std::string_view name, DataValue elements) {
                const auto slot = hull_at + layout.at(name);
                auto &descriptor = std::get<DataValue::Object>(field_at(hull, slot).data.value);
                const auto offset = *elements.encoding->offset;
                bind_source_slot(field_at(descriptor, slot + array.at("offset")),
                    targets,
                    std::format("{} +0x{:x}", name, offset),
                    std::move(elements));
            };
            const auto vertex_stride = declarations.hull_strides.at("vertices");
            const auto plane_stride = declarations.hull_strides.at("planes");
            const auto points = view(data, hull_at + layout.at("vertices"), vertex_stride, declarations);
            if (!points.empty()) {
                auto point_records = vectors(points, vertex_stride, 3);
                const auto planes = view(data, hull_at + layout.at("planes"), plane_stride, declarations);
                if (!planes.empty()) {
                    hull_topology(declarations, data, hull_at, points, planes, point_records, hull, targets);
                    bind_array("planes", vectors(planes, plane_stride, 4));
                }
                bind_array("vertices", std::move(point_records));
            }
            field_at(convex_fields, hull_at).data.value = std::move(hull);
            fields.insert(fields.end(),
                std::make_move_iterator(convex_fields.begin()),
                std::make_move_iterator(convex_fields.end()));
            if (type == declarations.cylinder) {
                const auto &cylinder = declarations.record("Cylinder");
                if (contains(data, at, cylinder.size)) {
                    auto members = derived_fields(data, at, convex.size, cylinder);
                    const auto raw = data.subspan(at, cylinder.size);
                    project_vectors(members, raw, at, cylinder.at("a"), 1);
                    project_vectors(members, raw, at, cylinder.at("b"), 1);
                    fields.insert(
                        fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
                }
            } else if (type == declarations.box) {
                const auto &box = declarations.record("Box");
                if (contains(data, at, box.size)) {
                    auto members = derived_fields(data, at, convex.size, box);
                    project_vectors(members, data.subspan(at, box.size), at, box.at("obb"), 4);
                    fields.insert(
                        fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
                }
            }
            const auto shape_layout = dynamic_type(declarations, "hknpShape", type);
            classify_ranges(declarations, fields, shape_layout, at);
            if (shape_layout && contains(data, at, declarations.types[shape_layout].extent)) {
                return with_encoding({std::move(fields)},
                    at,
                    std::string(declarations.types[shape_layout].name),
                    data.subspan(at, declarations.types[shape_layout].extent));
            }
            return {std::move(fields)};
        }

        /// @brief 展开已匹配具体约束类型和声明的 atom。
        DataValue atom_fields(const PhysicsLayouts &declarations,
            const physics_layout::ConstraintAtom &atom,
            ByteSpan raw,
            std::size_t at) {
            const auto &type_name = declarations.types[atom.native_type].name;
            const auto &layout = declarations.record(type_name);
            auto fields = source_words(raw, layout.words, at);
            for (const auto name : {"transformA", "transformB", "target_bRca"}) {
                if (const auto field = layout.fields.find(name); field != layout.fields.end()) {
                    project_vectors(fields, raw, at, field->second.offset, field->second.width / 16);
                }
            }
            if (const auto field = layout.fields.find("stiffness"); field != layout.fields.end()) {
                const auto &stiffness = declarations.record("AtomStiffness");
                const auto offset = field->second.offset;
                auto members = source_words(raw.subspan(offset, stiffness.size), stiffness.words, at + offset);
                const auto &paddings = stiffness.fields.at("paddings");
                const auto start = offset + paddings.offset;
                field_at(members, at + start) = {
                    "paddings", byte_array(raw.subspan(start, paddings.width), at + start)};
                field_at(fields, at + offset).data.value = std::move(members);
            }
            if (const auto field = layout.fields.find("motors"); field != layout.fields.end()) {
                constexpr auto width = sizeof(std::uint64_t);
                asset::DataValue::Object slots;
                for (std::size_t index = 0; index < field->second.width / width; ++index) {
                    const auto offset = field->second.offset + index * width;
                    const auto source = raw.subspan(offset, width);
                    slots.push_back({std::format("[{}]", index),
                        with_encoding(
                            {asset::DataSymbol{data_word(source), {}}}, at + offset, "i64 LE relative", source)});
                }
                field_at(fields, at + field->second.offset).data.value = std::move(slots);
            }
            classify_ranges(declarations, fields, atom.native_type, at);
            return with_encoding({std::move(fields)}, at, type_name, raw);
        }

        /** @brief 两侧反射与构造写入一致；仅在完整原始 atom tag 序列吻合时展开派生结构。
         * @note MP 0x0B524AAC / 0x0B79548D，SP 0x0BC582DC / 0x0BEC65ED。
         */
        DataValue constraint_fields(const PhysicsLayouts &declarations,
            ByteSpan data,
            std::size_t at,
            SourceTargets &targets,
            std::stop_token stop) {
            const auto &base = declarations.record("ConstraintData");
            const auto type = data[at + base.at("type")];
            const auto variant = declarations.constraint_sequences.find(type);
            auto fields = source_words(data.subspan(at, base.size), base.words, at);
            initialization_slot(fields, at);
            if (variant == declarations.constraint_sequences.end()) {
                const auto layout = dynamic_type(declarations, "hknpConstraintData", type);
                if (layout && contains(data, at, declarations.types[layout].extent)) {
                    return DeclaredFields{declarations, data, targets, stop, {}}.value(layout, at);
                }
                return with_encoding({std::move(fields)}, at, "hknpConstraintData", data.subspan(at, base.size));
            }
            const auto &sequence = variant->second;
            const auto size = declarations.types[sequence.native_type].extent;
            if (!contains(data, at, size) ||
                !std::ranges::all_of(sequence.atoms, [&](const physics_layout::ConstraintAtom &atom) {
                return data_word(data.subspan(at + atom.offset + atom.tag_offset, 2)) == atom.tag;
            })) {
                return with_encoding({std::move(fields)}, at, "hknpConstraintData", data.subspan(at, base.size));
            }
            if (sequence.offset > base.size) {
                fields.push_back(
                    source_range("Bytes", at + base.size, data.subspan(at + base.size, sequence.offset - base.size)));
            }
            DataValue::Object atom_views;
            for (const auto &atom : sequence.atoms) {
                auto view =
                    atom_fields(declarations, atom, data.subspan(at + atom.offset, atom.size), at + atom.offset);
                auto &members = std::get<DataValue::Object>(view.value);
                const auto motor_slot = [&](asset::DataField &field) {
                    const auto offset = *field.data.encoding->offset;
                    if (const auto target = relative(data, offset, declarations.record("MotorBase").size)) {
                        bind_source_slot(field,
                            targets,
                            std::format("Motor +0x{:x}", *target),
                            motor_fields(declarations, data, *target));
                    } else if (!data_word(field.data.encoding->bytes)) {
                        field.data.value = std::monostate{};
                    }
                };
                if (const auto motor = std::ranges::find(members, "motor", &asset::DataField::name);
                    motor != members.end()) {
                    motor_slot(*motor);
                }
                if (const auto motors = std::ranges::find(members, "motors", &asset::DataField::name);
                    motors != members.end()) {
                    for (auto &field : std::get<DataValue::Object>(motors->data.value)) {
                        motor_slot(field);
                    }
                }
                atom_views.push_back({atom.name, std::move(view)});
            }
            fields.push_back({"atoms",
                with_encoding({std::move(atom_views)},
                    at + sequence.offset,
                    "atoms",
                    data.subspan(at + sequence.offset, sequence.size))});
            classify_ranges(declarations, fields, sequence.native_type, at);
            return with_encoding(
                {std::move(fields)}, at, declarations.types[sequence.native_type].name, data.subspan(at, size));
        }

        bool relative_data_fields(const PhysicsLayouts &declarations,
            const Tag0Block &block,
            const RelativeRecords &records,
            std::uint32_t bodies,
            std::uint32_t constraints,
            DataValue &output,
            SourceTargets &targets,
            std::stop_token stop) {
            const auto &root = declarations.record("Root");
            const auto &system_layout = declarations.record("System");
            const auto &body_layout = declarations.record("Body");
            const auto &constraint_layout = declarations.record("Constraint");
            struct Range {
                std::size_t offset, size;
                asset::DataField field;
            };
            const auto data = records.data;
            std::vector<Range> ranges;
            std::vector<std::size_t> body_links;
            auto system =
                source_words(data.subspan(records.system, system_layout.size), system_layout.words, records.system);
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
                    bodies * body_layout.size,
                    body_layout.size,
                    system_layout.at("bodies_offset"),
                    "body_records",
                    [&](ByteSpan bytes, std::size_t at) -> DataValue {
                    auto fields = body_fields(declarations, bytes, at);
                    const auto shape_slot = at + body_layout.at("shape_offset");
                    if (const auto shape = relative(data, shape_slot, declarations.record("Shape").size);
                        shape && *shape >= declarations.minimum_target) {
                        auto view = shape_fields(declarations, data, *shape, targets, stop);
                        bind_source_slot(field_at(fields, shape_slot),
                            targets,
                            std::format("Shape +0x{:x}", *shape),
                            std::move(view));
                    }
                    bind_name(
                        data, at + body_layout.at("name_offset"), at + body_layout.at("name_bytes"), fields, targets);
                    const auto mass_slot = at + body_layout.at("massDistribution");
                    if (const auto mass = relative(data, mass_slot, declarations.record("Mass").size);
                        mass && *mass >= declarations.minimum_target) {
                        bind_source_slot(field_at(fields, mass_slot),
                            targets,
                            std::format("Mass distribution +0x{:x}", *mass),
                            mass_distribution_fields(declarations, data, *mass));
                    }
                    body_links.push_back(targets.size());
                    targets.push_back({std::nullopt, {fields}});
                    return {std::move(fields)};
                });
            }
            if (constraints) {
                add_records(*records.constraints,
                    constraints * constraint_layout.size,
                    constraint_layout.size,
                    system_layout.at("constraints_offset"),
                    "constraint_records",
                    [&](ByteSpan bytes, std::size_t at) -> DataValue {
                    auto fields = source_words(bytes, constraint_layout.words, at);
                    for (const auto field : {"bodyA", "bodyB"}) {
                        const auto slot = at + constraint_layout.at(field);
                        const auto index = word(data, slot);
                        if (index < body_links.size()) {
                            field_at(fields, slot).data.value = asset::DataLocalLink{
                                body_links[index], std::format("Body [{}]", index), data_word(data.subspan(slot, 8))};
                        }
                    }
                    const auto settings_slot = at + constraint_layout.at("settings_offset");
                    if (const auto settings = relative(data, settings_slot, declarations.record("ConstraintData").size);
                        settings && *settings >= declarations.minimum_target) {
                        bind_source_slot(field_at(fields, settings_slot),
                            targets,
                            std::format("Constraint +0x{:x}", *settings),
                            constraint_fields(declarations, data, *settings, targets, stop));
                    }
                    bind_name(data,
                        at + constraint_layout.at("name_offset"),
                        at + constraint_layout.at("name_bytes"),
                        fields,
                        targets);
                    return {std::move(fields)};
                });
            }
            if (!contains(data, declarations.root_offset, root.size) ||
                records.system < declarations.root_offset + root.size) {
                return false;
            }
            ranges.push_back(
                {32, 536, {"HavokPhysicsAsset", RelativeFields{declarations, data, targets, stop}.root({system})}});
            ranges.push_back({records.system,
                system_layout.size,
                {"system",
                    with_encoding({std::move(system)},
                        records.system,
                        "bytes",
                        data.subspan(records.system, system_layout.size))}});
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
        const physics_layout::Layouts &declarations,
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
            relative_records(bytes, declarations, bodies, constraints, records, issue) &&
            relative_data_fields(declarations, *data, records, bodies, constraints, fields, targets, stop)) {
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
        const physics_layout::Layouts &declarations,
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
        if (!relative_records(bytes, declarations, bodies, constraints, records, failure)) {
            return false;
        }
        const auto data = records.data;
        const auto &body_layout = declarations.record("Body");
        const auto &constraint_layout = declarations.record("Constraint");
        asset::ModelPhysics result;
        for (std::uint32_t i = 0; i < bodies; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = *records.bodies + i * body_layout.size;
            auto &body = result.bodies.emplace_back();
            body.position = vector<3>(data, row + body_layout.at("position"));
            body.orientation = vector<4>(data, row + body_layout.at("orientation"));
            float norm = 0;
            for (float v : body.orientation) {
                norm += v * v;
            }
            if (!finite(body.position) || !finite(body.orientation) || std::abs(norm - 1) > .002f ||
                !name(data, row + body_layout.at("name_offset"), row + body_layout.at("name_bytes"), body.name)) {
                return invalid();
            }
            const auto shape_slot = row + body_layout.at("shape_offset");
            const auto target = relative(data, shape_slot, declarations.record("Shape").size);
            if (target && *target >= declarations.minimum_target) {
                shape(data, *target, body, declarations);
            } else if (data_word(data.subspan(shape_slot, 8))) {
                return invalid();
            }
        }
        for (std::uint32_t i = 0; i < constraints; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = *records.constraints + i * constraint_layout.size;
            auto &constraint = result.constraints.emplace_back();
            constraint.bodies = {
                word(data, row + constraint_layout.at("bodyA")), word(data, row + constraint_layout.at("bodyB"))};
            const auto target = relative(
                data, row + constraint_layout.at("settings_offset"), declarations.record("ConstraintData").size);
            if (constraint.bodies[0] >= bodies || constraint.bodies[1] >= bodies ||
                !name(data,
                    row + constraint_layout.at("name_offset"),
                    row + constraint_layout.at("name_bytes"),
                    constraint.name) ||
                !target || *target < declarations.minimum_target) {
                return invalid();
            }
            const auto type = data[*target + declarations.record("ConstraintData").at("type")];
            constraint.type = type == declarations.limited_hinge ? "LimitedHinge"
                : type == declarations.ragdoll                   ? "Ragdoll"
                                                                 : std::format("type {}", type);
            if (type == declarations.limited_hinge) {
                const auto &sequence = declarations.constraint_sequences.at(type);
                if (!contains(data, *target, declarations.types[sequence.native_type].extent)) {
                    continue;
                }
                const auto limit = std::ranges::find(sequence.atoms, "angLimit", &physics_layout::ConstraintAtom::name);
                const auto atom = *target + limit->offset;
                if (data[atom + limit->tag_offset] == static_cast<std::uint8_t>(limit->tag)) {
                    const auto &layout = declarations.record(declarations.types[limit->native_type].name);
                    const std::array limits{
                        scalar(data, atom + layout.at("minAngle")), scalar(data, atom + layout.at("maxAngle"))};
                    if (finite(limits)) {
                        constraint.angle_limits = limits;
                    }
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
