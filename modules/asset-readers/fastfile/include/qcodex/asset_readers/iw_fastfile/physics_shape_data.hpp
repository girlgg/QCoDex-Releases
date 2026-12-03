#pragma once

#include "structured_data.hpp"
#include <qcodex/asset/source.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 以槽本身为基点核验有符号的序列化相对位移和目标范围。
    inline bool shape_relative(std::span<const std::uint8_t> data,
        std::size_t owner,
        std::int64_t displacement,
        std::size_t length,
        std::size_t &target) {
        const auto magnitude = displacement < 0 ? std::uint64_t(-(displacement + 1)) + 1 : std::uint64_t(displacement);
        if (owner > data.size() || (displacement < 0 ? magnitude > owner : magnitude > data.size() - owner)) {
            return false;
        }
        target = displacement < 0 ? owner - magnitude : owner + magnitude;
        return length <= data.size() - target;
    }

    inline float shape_float(std::span<const std::uint8_t> bytes) {
        return std::bit_cast<float>(static_cast<std::uint32_t>(data_word(bytes.first(4))));
    }

    /// @brief 将 8 B hkPackedVector3 解出三个分量，第四个字提供共享倍率的 binary32 高位。
    inline std::array<float, 3> unpack_shape_vector(std::span<const std::uint8_t, 8> bytes) {
        const auto scale = std::bit_cast<float>(static_cast<std::uint32_t>(data_word(bytes.last<2>())) << 16);
        std::array<float, 3> result;
        for (std::size_t index = 0; index < result.size(); ++index) {
            const auto word = static_cast<std::uint16_t>(data_word(bytes.subspan(index * 2, 2)));
            const auto mantissa = std::bit_cast<std::int16_t>(word);
            result[index] = static_cast<float>(std::int32_t(mantissa) * 65536) * scale;
        }
        return result;
    }

    /// @brief 解包存储的 XYZW 主轴四元数，保留原生零范数分支。
    inline std::array<float, 4> unpack_shape_major_axes(std::span<const std::uint8_t, 8> bytes) {
        // FF24 0x05CB73E9 的常量，由 MP 0x0BBBD3F1 / SP 0x0BA41531 独立写入相同位模式。
        constexpr auto scale = std::bit_cast<float>(0x300bcf65u);
        std::array<float, 4> result;
        std::array<float, 4> squares;
        for (std::size_t index = 0; index < result.size(); ++index) {
            const auto word = static_cast<std::int32_t>(data_word(bytes.subspan(index * 2, 2)));
            const auto biased = (word - 32768) * 65536;
            result[index] = static_cast<float>(biased) * scale;
            squares[index] = result[index] * result[index];
        }
        const float norm_squared = (squares[0] + squares[1]) + (squares[2] + squares[3]);
        if (norm_squared == 0.0f) {
            return {};
        }
        const auto norm = std::sqrt(norm_squared);
        for (auto &component : result) {
            component /= norm;
        }
        return result;
    }

    /// @brief 展示解包后的分量，父字段保留完整编码，分量携带其原生 16 位字。
    inline asset::DataField shape_mass_components(std::string name,
        std::size_t offset,
        std::span<const std::uint8_t, 8> bytes,
        std::span<const float> components,
        const char *format,
        const char *component_format) {
        constexpr std::array names{"x", "y", "z", "w"};
        asset::DataValue::Object fields;
        for (std::size_t index = 0; index < components.size(); ++index) {
            const auto relative = index * 2;
            fields.push_back({names[index],
                with_encoding(
                    {double(components[index])}, offset + relative, component_format, bytes.subspan(relative, 2))});
        }
        return {std::move(name), with_encoding({std::move(fields)}, offset, format, bytes)};
    }

    inline bool invalid_shape(diagnostics::Failure &failure, const char *detail) {
        failure = {"invalid_content", detail};
        return false;
    }

    /// @brief 由来源格式选择 hknpShape 的原生标志枚举。
    enum class ShapeFlagLayout {
        ff24,
        ff25
    };

    /// @brief 按 hknpShape 的原生枚举命名置位项，保留完整的盘面掩码。
    inline asset::DataSymbol shape_flag_symbol(std::uint64_t mask, ShapeFlagLayout layout) {
        // FF24 0x0C5A1680，FF25 MP 0x0D947860，FF25 SP 0x0D760BC0。
        static constexpr std::array<std::string_view, 16> ff24{"IS_CONVEX_SHAPE",
            "IS_CONVEX_POLYTOPE_SHAPE",
            "IS_COMPOSITE_SHAPE",
            "IS_HEIGHT_FIELD_SHAPE",
            "USE_SINGLE_POINT_MANIFOLD",
            "IS_INTERIOR_TRIANGLE",
            "SUPPORTS_COLLISIONS_WITH_INTERIOR_TRIANGLES",
            "USE_NORMAL_TO_FIND_SUPPORT_PLANE",
            "",
            "IS_TRIANGLE_OR_QUAD_SHAPE",
            "IS_QUAD_SHAPE",
            "IS_SDF_EDGE_COLLISION_ENABLED",
            "USER_FLAG_0",
            "USER_FLAG_1",
            "USER_FLAG_2",
            "HAS_SURFACE_VELOCITY"};
        static constexpr auto ff25 = [] {
            auto names = ff24;
            names[2] = {};
            names[8] = "RAISE_QUERY_TRIGGER_EVENTS_FOR_LEAF_SHAPES";
            names[14] = "SUPPORTS_FLAT_QUADS";
            return names;
        }();
        const auto &names = layout == ShapeFlagLayout::ff24 ? ff24 : ff25;
        std::string label;
        for (std::size_t bit = 0; bit < names.size(); ++bit) {
            if ((mask & (std::uint64_t{1} << bit)) && !names[bit].empty()) {
                if (!label.empty()) {
                    label += ", ";
                }
                label += names[bit];
            }
        }
        return {mask, std::move(label)};
    }

    /// @brief 共有几何数组保持 DATA 坐标。根和动态类型声明由调用侧的格式读取器核验。
    struct ShapeObject {
        ShapeFlagLayout flag_layout;
        std::uint32_t kind, index;
        std::size_t offset, extent, hull, radius, properties, user_data;
        std::size_t penetration, expansion, mutation_signals;
        std::size_t scale_offset;
    };

    /// @brief 球体以实际中心与半径生成仅供视口提交的三角网格。
    inline void tessellate_shape_sphere(asset::MeshData &mesh, const asset::Vec3 &center, float radius) {
        mesh.positions = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        mesh.triangles = {{4, 0, 2}, {4, 2, 1}, {4, 1, 3}, {4, 3, 0}, {5, 2, 0}, {5, 1, 2}, {5, 3, 1}, {5, 0, 3}};
        const auto midpoint = [&](std::uint32_t a, std::uint32_t b) {
            const auto &p = mesh.positions[a];
            const auto &q = mesh.positions[b];
            const asset::Vec3 sum{p[0] + q[0], p[1] + q[1], p[2] + q[2]};
            const float length = std::hypot(sum[0], sum[1], sum[2]);
            const auto index = static_cast<std::uint32_t>(mesh.positions.size());
            mesh.positions.push_back({sum[0] / length, sum[1] / length, sum[2] / length});
            return index;
        };
        for (int level = 0; level < 3; ++level) {
            auto coarse = std::move(mesh.triangles);
            mesh.triangles.clear();
            for (const auto &[a, b, c] : coarse) {
                const auto ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
                mesh.triangles.insert(mesh.triangles.end(), {{a, ab, ca}, {b, bc, ab}, {c, ca, bc}, {ab, bc, ca}});
            }
        }
        for (auto &p : mesh.positions) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                p[axis] = center[axis] + radius * p[axis];
            }
        }
    }

    /// @brief 投影一项存储形状和自己的比例，比例只用于选择标签。
    /// @param[in,out] partial 当前资产是否遇到有界但尚未解释的载荷。
    inline bool append_physics_shape(std::span<const std::uint8_t> data,
        const ShapeObject &object,
        asset::SourceGeometryPreview &preview,
        asset::DataValue::Array &shapes,
        bool &partial,
        diagnostics::Failure &failure) {
        constexpr std::array names{"Convex", "Sphere", "Capsule", "Cylinder", "Triangle", "Box"};
        if (object.kind >= names.size() || object.offset > data.size() || object.extent > data.size() - object.offset ||
            object.extent < 120 || object.hull > object.extent || (object.kind == 3 && object.extent < 160) ||
            (object.kind == 5 && object.extent < 192) || object.extent - object.hull < 48 ||
            object.radius + 4 > object.extent || object.properties + 16 > object.extent ||
            object.user_data + 8 > object.extent || object.penetration + 2 > object.extent ||
            object.expansion + 2 > object.extent || object.mutation_signals + 8 > object.extent ||
            object.scale_offset > data.size() || data.size() - object.scale_offset < 4) {
            return invalid_shape(failure, "Physics shape header is outside its bounded DATA block");
        }
        const auto root = data.subspan(object.offset, object.extent);
        const auto scale_bytes = data.subspan(object.scale_offset, 4);
        const auto scale = shape_float(scale_bytes);
        const auto radius = shape_float(root.subspan(object.radius, 4));
        if (!std::isfinite(scale) || !std::isfinite(radius) || radius < 0) {
            return invalid_shape(failure, "Physics shape ratio or convex radius is invalid");
        }
        const auto source_value = [&](std::size_t offset, std::size_t width, const char *format) {
            const auto bytes = root.subspan(offset, width);
            return with_encoding({data_word(bytes)}, object.offset + offset, format, bytes);
        };
        const auto real = [&](std::string name, std::size_t at) {
            const auto bytes = root.subspan(at, 4);
            return asset::DataField{std::move(name),
                with_encoding({double(shape_float(bytes))}, object.offset + at, "f32 LE · DATA", bytes)};
        };
        const auto half = [&](std::string name, std::size_t at) {
            const auto bytes = root.subspan(at, 2);
            const auto bits = static_cast<std::uint32_t>(data_word(bytes)) << 16;
            return asset::DataField{std::move(name),
                with_encoding({double(std::bit_cast<float>(bits))}, object.offset + at, "hkHalf16 · DATA", bytes)};
        };
        const auto vector = [&](std::string name, std::size_t at) {
            return asset::DataField{
                std::move(name), {asset::DataValue::Object{real("x", at), real("y", at + 4), real("z", at + 8)}}};
        };
        const auto vptr = root.first<8>();
        const auto flag_bytes = root.subspan(0x1a, 2);
        asset::DataValue::Object fields{{"type",
                                            with_encoding({asset::DataSymbol{object.kind, names[object.kind]}},
                                                object.offset + 24,
                                                "u8 · DATA",
                                                root.subspan(24, 1))},
            {"scale", with_encoding({double(scale)}, object.scale_offset, "f32 LE · DATA", scale_bytes)},
            {"vptr", with_encoding({asset::DataSymbol{data_word(vptr), {}}}, object.offset, "u64 LE · DATA", vptr)},
            {"sizeAndFlags", source_value(8, 8, "u64 LE · DATA")},
            {"refCount", source_value(16, 8, "u64 LE · DATA")},
            {"dispatchType", source_value(25, 1, "u8 · DATA")},
            {"flags",
                with_encoding({shape_flag_symbol(data_word(flag_bytes), object.flag_layout)},
                    object.offset + 0x1a,
                    "u16 LE · DATA",
                    flag_bytes)},
            {"numShapeKeyBits", source_value(28, 1, "u8 · DATA")},
            source_alignment_padding(object.offset + 0x1d, root.subspan(0x1d, 3)),
            real("convexRadius", object.radius),
            {"userData", source_value(object.user_data, 8, "u64 LE · DATA")}};
        if (object.expansion) {
            fields.push_back(half("convexRadiusFactorForAabb", object.expansion));
        } else {
            fields.push_back(source_alignment_padding(object.offset + 0x24, root.subspan(0x24, 4)));
        }
        fields.push_back(half("maxAllowedPenetration", object.penetration));
        if (object.mutation_signals) {
            fields.push_back({"mutationSignals", source_value(object.mutation_signals, 8, "pointer slot · DATA")});
        } else {
            fields.push_back(source_alignment_padding(object.offset + 0x72, root.subspan(0x72, 6)));
        }
        if (object.kind == 3 || object.kind == 5) {
            fields.push_back(source_alignment_padding(object.offset + 0x78, root.subspan(0x78, 8)));
        }
        if (object.kind == 3) {
            fields.push_back(vector("a", 128));
            fields.push_back(real("cylinderRadius", 140));
            fields.push_back(vector("b", 144));
            const auto segments = root.subspan(0x9c, 4);
            // FF24 0x05D7C4EE、MP 0x0BF8EDD5、SP 0x0BE0C055 从 b.w 取圆周分段数。
            fields.push_back({"radialSegmentCount",
                with_encoding({data_word(segments) & 0xc0ffffffu},
                    object.offset + 0x9c,
                    "b.w · packed u32 LE · DATA",
                    segments)});
        } else if (object.kind == 5) {
            asset::DataValue::Object obb;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                obb.push_back(vector(std::format("axis{}", axis), 128 + 16 * axis));
                obb.push_back(real(std::format("halfExtent{}", axis), 140 + 16 * axis));
            }
            obb.push_back(vector("center", 176));
            const auto translation = root.subspan(0xbc, 4);
            const auto word = data_word(translation);
            asset::DataSymbol flags{word, {}};
            const char *format = "u32 LE · DATA";
            // 三侧写入点 0x08F315F7、0x0BCDB4E9 和 0x0BB5D4B9 使用相同打包规则。
            if ((word & ~std::uint64_t{0x1f}) == 0x3f000000u) {
                format = "OBB flags · packed u32 LE · DATA";
                flags.number = word & 0x1fu;
                constexpr std::array flag_names{"X half extent ≤ 2⁻²³",
                    "Y half extent ≤ 2⁻²³",
                    "Z half extent ≤ 2⁻²³",
                    "Basis near identity",
                    "Center near origin"};
                for (std::size_t bit = 0; bit < flag_names.size(); ++bit) {
                    if ((flags.number & (1u << bit)) == 0) {
                        continue;
                    }
                    if (!flags.name.empty()) {
                        flags.name += ", ";
                    }
                    flags.name += flag_names[bit];
                }
            } else {
                partial = true;
            }
            obb.push_back({"translation.w", with_encoding({std::move(flags)}, object.offset + 0xbc, format, translation)});
            fields.push_back({"obb", {std::move(obb)}});
        }
        std::array<std::span<const std::uint8_t>, 6> arrays;
        constexpr std::array<std::size_t, 6> strides{12, 16, 4, 1, 4, 4};
        constexpr std::array array_names{"vertices", "planes", "faces", "indices", "faceLinks", "vertexEdges"};
        enum class HullField {
            integer,
            real,
            angle,
            padding
        };
        asset::DataValue::Object hull_fields;
        for (std::size_t i = 0; i < arrays.size(); ++i) {
            const auto owner = object.offset + object.hull + i * 8;
            const auto displacement =
                std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(data.subspan(owner, 4))));
            const auto count = data_word(data.subspan(owner + 4, 4));
            const auto stride = strides[i];
            std::size_t target = 0;
            if (count > data.size() / stride || (count && !displacement) ||
                !shape_relative(data, owner, displacement, count * stride, target)) {
                return invalid_shape(failure, "Physics shape hull array exceeds the DATA block");
            }
            arrays[i] = data.subspan(target, count * stride);
            constexpr std::array coordinates{"x", "y", "z", "w"};
            auto table = std::make_shared<asset::DataTable>();
            table->rows = count;
            auto column =
                [&](const char *name, std::size_t offset, std::size_t width, HullField field = HullField::integer) {
                asset::DataColumn col{name, {}, {}};
                if (field == HullField::padding) {
                    col.label_id = "ui.DataPreview.alignment_padding";
                }
                col.values.reserve(count);
                for (std::size_t index = 0; index < count; ++index) {
                    const auto at = target + index * stride + offset;
                    const auto bytes = data.subspan(at, width);
                    if (field == HullField::padding) {
                        col.values.push_back(source_alignment_padding(at, bytes).data);
                        continue;
                    }
                    asset::DataValue value;
                    const char *format = width == 1 ? "u8 · DATA" : "u16 LE · DATA";
                    if (field == HullField::real) {
                        value = {double(shape_float(bytes))};
                        format = "f32 LE · DATA";
                    } else if (field == HullField::angle) {
                        // FF24 0x05D53883，FF25 MP 0x0BD00981、SP 0x0BB82951 均先将角度字节左移 8 位。
                        constexpr auto radians_per_unit = std::numbers::pi_v<float> / 65535.0f;
                        const auto angle = static_cast<float>(std::uint32_t(bytes.front()) << 8) * radians_per_unit;
                        value = {double(angle)};
                        format = "u8 → rad · DATA";
                    } else {
                        value = {data_word(bytes)};
                    }
                    col.values.push_back(with_encoding(std::move(value), at, format, bytes));
                }
                table->columns.push_back(std::move(col));
            };
            if (i < 2) {
                for (std::size_t axis = 0; axis < stride / 4; ++axis) {
                    column(coordinates[axis], axis * 4, 4, HullField::real);
                }
            } else if (i == 2) {
                column("firstIndex", 0, 2);
                column("numIndices", 2, 1);
                column("minHalfAngle (rad)", 3, 1, HullField::angle);
            } else if (i == 3) {
                column("vertexIndex", 0, 1);
            } else {
                column("faceIndex", 0, 2);
                column("edgeIndex", 2, 1);
                column("padding", 3, 1, HullField::padding);
            }
            hull_fields.push_back({array_names[i],
                with_encoding({std::shared_ptr<const asset::DataTable>(std::move(table))},
                    owner,
                    "rel32 + count · DATA",
                    data.subspan(owner, 8))});
        }
        fields.push_back({"hull", {std::move(hull_fields)}});
        const auto property_owner = object.offset + object.properties;
        const auto property_pointer = std::bit_cast<std::int64_t>(data_word(data.subspan(property_owner, 8)));
        const auto property_count = data_word(data.subspan(property_owner + 8, 4));
        std::size_t property_array = 0;
        if (property_count > data.size() / 8 || (property_count && !property_pointer) ||
            !shape_relative(data, property_owner, property_pointer, property_count * 8, property_array)) {
            return invalid_shape(failure, "Physics shape property array exceeds its DATA block");
        }
        asset::DataValue::Array properties;
        for (std::size_t i = 0; i < property_count; ++i) {
            const auto slot = property_array + i * 8;
            const auto displacement = std::bit_cast<std::int64_t>(data_word(data.subspan(slot, 8)));
            std::size_t at = 0;
            if (!displacement || !shape_relative(data, slot, displacement, 32, at)) {
                return invalid_shape(failure, "Physics shape property object is outside its DATA block");
            }
            const auto key = data.subspan(at + 24, 2);
            const auto key_value = data_word(key);
            constexpr std::array mass_header{SourceWord{"vptr", 0, 8, "u64 LE · DATA", true},
                SourceWord{"sizeAndFlags", 8, 8, "u64 LE · DATA"},
                SourceWord{"refCount", 16, 8, "u64 LE · DATA"}};
            auto property =
                key_value == 0xf100 ? source_words(data.subspan(at, 24), mass_header, at) : asset::DataValue::Object{};
            property.push_back(
                {"propertyKey", with_encoding({asset::DataSymbol{key_value, {}}}, at + 24, "u16 LE · DATA", key)});
            if (key_value == 0xf100) {
                if (data.size() - at < 64) {
                    return invalid_shape(failure, "Physics shape mass properties are truncated");
                }
                property.push_back(source_alignment_padding(at + 0x1a, data.subspan(at + 0x1a, 6)));
                const auto center = data.subspan(at + 0x20).first<8>();
                const auto inertia = data.subspan(at + 0x28).first<8>();
                const auto axes = data.subspan(at + 0x30).first<8>();
                property.push_back(shape_mass_components("centerOfMass",
                    at + 0x20,
                    center,
                    unpack_shape_vector(center),
                    "hkPackedVector3 · DATA",
                    "i16 LE · DATA"));
                property.push_back(shape_mass_components("inertia",
                    at + 0x28,
                    inertia,
                    unpack_shape_vector(inertia),
                    "hkPackedVector3 · DATA",
                    "i16 LE · DATA"));
                property.push_back(shape_mass_components("majorAxisSpace",
                    at + 0x30,
                    axes,
                    unpack_shape_major_axes(axes),
                    "u16[4] · DATA",
                    "u16 LE · DATA"));
                property.push_back(source_float("mass", data.subspan(at + 56, 4), at + 56));
                property.push_back(source_float("volume", data.subspan(at + 60, 4), at + 60));
            } else {
                partial = true;
            }
            properties.push_back({std::move(property)});
        }
        fields.push_back({"properties",
            with_encoding({std::move(properties)},
                property_owner,
                "rel64 + count + capacityAndFlags · DATA",
                data.subspan(property_owner, 16))});
        fields.push_back({"capacityAndFlags", source_value(object.properties + 12, 4, "u32 LE · DATA")});
        shapes.push_back({std::move(fields)});

        asset::MeshData mesh;
        mesh.surface_index = object.index;
        const auto vertices = arrays[0], planes = arrays[1], faces = arrays[2], indices = arrays[3];
        for (std::size_t at = 0; at < vertices.size(); at += 12) {
            mesh.positions.push_back({shape_float(vertices.subspan(at)),
                shape_float(vertices.subspan(at + 4)),
                shape_float(vertices.subspan(at + 8))});
        }
        if (std::ranges::any_of(indices, [&](auto index) {
            return index >= mesh.positions.size();
        })) {
            return invalid_shape(failure, "Physics shape hull index is outside its vertex array");
        }
        for (std::size_t at = 0, face_index = 0; at < faces.size(); at += 4, ++face_index) {
            const auto first = static_cast<std::size_t>(data_word(faces.subspan(at, 2)));
            const auto length = static_cast<std::size_t>(faces[at + 2]);
            if (first > indices.size() || length > indices.size() - first) {
                return invalid_shape(failure, "Physics shape face is outside its index array");
            }
            for (std::size_t i = 1; i + 1 < length; ++i) {
                std::array<std::uint32_t, 3> triangle{indices[first], indices[first + i], indices[first + i + 1]};
                if (triangle[0] == triangle[1] || triangle[0] == triangle[2] || triangle[1] == triangle[2]) {
                    continue;
                }
                if (face_index < planes.size() / 16) {
                    const auto a = mesh.positions[triangle[0]], b = mesh.positions[triangle[1]],
                               c = mesh.positions[triangle[2]];
                    const auto plane = planes.subspan(face_index * 16, 16);
                    const asset::Vec3 u{b[0] - a[0], b[1] - a[1], b[2] - a[2]},
                        v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
                    const float facing = (u[1] * v[2] - u[2] * v[1]) * shape_float(plane) +
                        (u[2] * v[0] - u[0] * v[2]) * shape_float(plane.subspan(4)) +
                        (u[0] * v[1] - u[1] * v[0]) * shape_float(plane.subspan(8));
                    if (facing < 0) {
                        std::swap(triangle[1], triangle[2]);
                    }
                }
                mesh.triangles.push_back(triangle);
            }
        }
        if (object.kind == 1 && mesh.positions.size() == 1 && faces.empty() && radius > 0) {
            const auto center = mesh.positions.front();
            tessellate_shape_sphere(mesh, center, radius);
        }
        auto &scene = preview.scene;
        scene.partitions.push_back({std::format("{} · {} · {:.7g}", object.index, names[object.kind], scale), {}});
        asset::GeometryUnit unit;
        unit.asset = preview.asset;
        unit.object = std::to_string(object.index);
        unit.surface = object.index;
        unit.capability = "geometry";
        if (mesh.triangles.empty()) {
            unit.diagnostic = asset::DataDiagnostic{"geometry_unavailable", "Shape has no drawable surface"};
        } else {
            if (!mesh.validate(failure)) {
                return false;
            }
            const auto mesh_index = static_cast<std::uint32_t>(scene.meshes.size());
            unit.mesh = mesh_index;
            unit.material_slot = 0;
            unit.instance = mesh_index;
            constexpr asset::SceneTransform identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            scene.instances.push_back({mesh_index, object.index, identity});
            scene.meshes.push_back(std::move(mesh));
        }
        preview.coverage.units.push_back(std::move(unit));
        return true;
    }

    inline asset::SourceGeometryPreview physics_shape_preview(const asset::SourceRecord &record) {
        asset::SourceGeometryPreview result;
        static_cast<asset::SourceReceipt &>(result) = static_cast<const asset::SourceReceipt &>(record);
        result.asset = record.asset;
        result.scene.logical_key = record.record.logical_key;
        result.scene.material_keys.emplace_back(std::nullopt);
        return result;
    }
} // namespace qcodex::asset_readers::iw_fastfile
