#pragma once

#include "physics_fx_layout.hpp"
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

    /// @brief 显示来源声明中的已置位标志，保留完整盘面掩码。
    inline asset::DataSymbol shape_flag_symbol(std::uint64_t mask, const std::array<std::string, 16> &names) {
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
        const PhysicsShapeVariant &variant;
        std::uint32_t index;
        std::size_t offset, extent, scale_offset;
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
        const PhysicsShapeLayouts &layouts,
        asset::SourceGeometryPreview &preview,
        asset::DataValue::Array &shapes,
        bool &partial,
        diagnostics::Failure &failure) {
        const auto &layout = layouts.object;
        const auto required_extent = object.variant.kind == PhysicsShapeKind::cylinder ? layouts.cylinder.size
            : object.variant.kind == PhysicsShapeKind::box                             ? layouts.box.size
                                                                                       : layout.size;
        if (object.offset > data.size() || object.extent > data.size() - object.offset ||
            object.extent < std::max(required_extent, layout.size) || object.scale_offset > data.size() ||
            layouts.scale.size > data.size() - object.scale_offset) {
            return invalid_shape(failure, "Physics shape header is outside its bounded DATA block");
        }
        const auto root = data.subspan(object.offset, object.extent);
        const auto scale_at = object.scale_offset + layouts.scale.at("value");
        const auto scale_bytes = data.subspan(scale_at, 4);
        const auto scale = shape_float(scale_bytes);
        const auto radius = shape_float(root.subspan(layout.at("convexRadius"), 4));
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
        const auto vptr_at = layout.at("vptr");
        const auto type_at = layout.at("type");
        const auto flags_at = layout.at("flags");
        const auto vptr = root.subspan(vptr_at, 8);
        const auto flag_bytes = root.subspan(flags_at, 2);
        asset::DataValue::Object fields{
            {"type",
                with_encoding({asset::DataSymbol{object.variant.code, object.variant.label}},
                    object.offset + type_at,
                    "u8 · DATA",
                    root.subspan(type_at, 1))},
            {"scale", with_encoding({double(scale)}, scale_at, "f32 LE · DATA", scale_bytes)},
            {"vptr",
                with_encoding(
                    {asset::DataSymbol{data_word(vptr), {}}}, object.offset + vptr_at, "u64 LE · DATA", vptr)},
            {"sizeAndFlags", source_value(layout.at("sizeAndFlags"), 8, "u64 LE · DATA")},
            {"refCount", source_value(layout.at("refCount"), 8, "u64 LE · DATA")},
            {"dispatchType", source_value(layout.at("dispatchType"), 1, "u8 · DATA")},
            {"flags",
                with_encoding({shape_flag_symbol(data_word(flag_bytes), layouts.flag_names)},
                    object.offset + flags_at,
                    "u16 LE · DATA",
                    flag_bytes)},
            {"numShapeKeyBits", source_value(layout.at("numShapeKeyBits"), 1, "u8 · DATA")}};
        const auto padding = [&](const RecordLayout &record, std::string_view name, asset::DataValue::Object &target) {
            if (const auto at = record.fields.find(name); at != record.fields.end() && at->second.padding) {
                const auto &range = at->second;
                target.push_back(
                    source_alignment_padding(object.offset + range.offset, root.subspan(range.offset, range.width)));
            }
        };
        padding(layout, "padding_1d", fields);
        fields.push_back(real("convexRadius", layout.at("convexRadius")));
        fields.push_back({"userData", source_value(layout.at("userData"), 8, "u64 LE · DATA")});
        if (layout.fields.contains("convexRadiusFactorForAabb")) {
            fields.push_back(half("convexRadiusFactorForAabb", layout.at("convexRadiusFactorForAabb")));
        } else {
            padding(layout, "padding_24", fields);
        }
        fields.push_back(half("maxAllowedPenetration", layout.at("maxAllowedPenetration")));
        if (layout.fields.contains("mutationSignals")) {
            fields.push_back({"mutationSignals", source_value(layout.at("mutationSignals"), 8, "pointer slot · DATA")});
        } else {
            padding(layout, "padding_72", fields);
        }
        if (object.variant.kind == PhysicsShapeKind::cylinder) {
            const auto &cylinder = layouts.cylinder;
            padding(cylinder, "padding_78", fields);
            fields.push_back(vector("a", cylinder.at("a")));
            fields.push_back(real("cylinderRadius", cylinder.at("cylinderRadius")));
            fields.push_back(vector("b", cylinder.at("b")));
            const auto segment_at = cylinder.at("radialSegmentCount");
            const auto segments = root.subspan(segment_at, 4);
            // FF24 0x05D7C4EE、MP 0x0BF8EDD5、SP 0x0BE0C055 从 b.w 取圆周分段数。
            fields.push_back({"radialSegmentCount",
                with_encoding({data_word(segments) & layouts.cylinder_segment_mask},
                    object.offset + segment_at,
                    "b.w · packed u32 LE · DATA",
                    segments)});
        } else if (object.variant.kind == PhysicsShapeKind::box) {
            const auto &box = layouts.box;
            padding(box, "padding_78", fields);
            asset::DataValue::Object obb;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto name = std::format("axis{}", axis);
                const auto extent = std::format("halfExtent{}", axis);
                obb.push_back(vector(name, box.at(name)));
                obb.push_back(real(extent, box.at(extent)));
            }
            obb.push_back(vector("center", box.at("center")));
            const auto translation_at = box.at("translation_w");
            const auto translation = root.subspan(translation_at, 4);
            const auto word = data_word(translation);
            asset::DataSymbol flags{word, {}};
            const char *format = "u32 LE · DATA";
            // 三侧写入点 0x08F315F7、0x0BCDB4E9 和 0x0BB5D4B9 使用相同打包规则。
            if ((word & ~std::uint64_t{layouts.box_translation_flags}) == layouts.box_translation_marker) {
                format = "OBB flags · packed u32 LE · DATA";
                flags.number = word & layouts.box_translation_flags;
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
            obb.push_back({"translation.w",
                with_encoding({std::move(flags)}, object.offset + translation_at, format, translation)});
            fields.push_back({"obb", {std::move(obb)}});
        }
        std::array<std::span<const std::uint8_t>, 6> arrays;
        asset::DataValue::Object hull_fields;
        const auto hull_at = object.offset + layout.at("hull");
        for (std::size_t i = 0; i < arrays.size(); ++i) {
            const auto name = physics_hull_fields[i];
            const auto owner = hull_at + layouts.hull.at(name);
            const auto displacement_at = owner + layouts.relative32.at("displacement");
            const auto displacement =
                std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(data.subspan(displacement_at, 4))));
            const auto count = data_word(data.subspan(owner + layouts.relative32.at("count"), 4));
            const auto &row = layouts.hull_row(i);
            const auto stride = row.size;
            std::size_t target = 0;
            if (count > data.size() / stride || (count && !displacement) ||
                !shape_relative(data, displacement_at, displacement, count * stride, target)) {
                return invalid_shape(failure, "Physics shape hull array exceeds the DATA block");
            }
            arrays[i] = data.subspan(target, count * stride);
            auto table = std::make_shared<asset::DataTable>();
            table->rows = count;
            for (const auto &word : row.words) {
                const bool angle = i == 2 && word.name == "minHalfAngle";
                asset::DataColumn column{angle ? "minHalfAngle (rad)" : std::string(word.name), {}, {}};
                if (word.alignment_padding) {
                    column.name = "padding";
                    column.label_id = "ui.DataPreview.alignment_padding";
                }
                column.values.reserve(count);
                for (std::size_t index = 0; index < count; ++index) {
                    const auto at = target + index * stride + word.offset;
                    const auto bytes = data.subspan(at, word.width);
                    asset::DataValue value;
                    if (word.alignment_padding) {
                        column.values.push_back(source_alignment_padding(at, bytes).data);
                        continue;
                    }
                    if (angle) {
                        // FF24 0x05D53883、FF25 MP 0x0BD00981、SP 0x0BB82951 先将角度字节左移 8 位。
                        constexpr auto radians_per_unit = std::numbers::pi_v<float> / 65535.0f;
                        value = {double(static_cast<float>(std::uint32_t(bytes.front()) << 8) * radians_per_unit)};
                    } else if (word.format.starts_with("f32 LE") && word.width == 4) {
                        value = {double(shape_float(bytes))};
                    } else if (word.width <= sizeof(std::uint64_t)) {
                        value = word.hexadecimal ? asset::DataValue{asset::DataSymbol{data_word(bytes), {}}}
                                                 : asset::DataValue{data_word(bytes)};
                    } else {
                        value = {asset::DataRawRange{word.width}};
                        value.state = asset::DataFieldState::unknown_bytes;
                    }
                    column.values.push_back(with_encoding(std::move(value), at, std::string(word.format), bytes));
                }
                table->columns.push_back(std::move(column));
            }
            hull_fields.push_back({std::string(name),
                with_encoding({std::shared_ptr<const asset::DataTable>(std::move(table))},
                    owner,
                    "rel32 + count · DATA",
                    data.subspan(owner, layouts.relative32.size))});
        }
        fields.push_back({"hull", {std::move(hull_fields)}});

        const auto property_at = layout.at("properties");
        const auto property_owner = object.offset + property_at;
        const auto property_pointer_at = property_owner + layouts.relative64.at("displacement");
        const auto property_pointer = std::bit_cast<std::int64_t>(data_word(data.subspan(property_pointer_at, 8)));
        const auto property_count = data_word(data.subspan(property_owner + layouts.relative64.at("count"), 4));
        std::size_t property_array = 0;
        const auto slot_stride = layouts.relative_slot.size;
        if (property_count > data.size() / slot_stride || (property_count && !property_pointer) ||
            !shape_relative(
                data, property_pointer_at, property_pointer, property_count * slot_stride, property_array)) {
            return invalid_shape(failure, "Physics shape property array exceeds its DATA block");
        }
        asset::DataValue::Array properties;
        for (std::size_t i = 0; i < property_count; ++i) {
            const auto slot = property_array + i * slot_stride + layouts.relative_slot.at("displacement");
            const auto displacement = std::bit_cast<std::int64_t>(data_word(data.subspan(slot, 8)));
            std::size_t at;
            if (!displacement || !shape_relative(data, slot, displacement, layouts.property.size, at)) {
                return invalid_shape(failure, "Physics shape property object is outside its DATA block");
            }
            const auto key_at = at + layouts.property.at("propertyKey");
            const auto key = data.subspan(key_at, 2);
            const auto key_value = data_word(key);
            asset::DataValue::Object property;
            if (key_value == layouts.mass_key) {
                const auto &mass = layouts.mass;
                if (data.size() - at < mass.size) {
                    return invalid_shape(failure, "Physics shape mass properties are truncated");
                }
                property = source_words(data.subspan(at, mass.size), mass.words, at);
                for (const auto name : {"centerOfMass", "inertia"}) {
                    const auto offset = at + mass.at(name);
                    const auto bytes = data.subspan(offset).first<8>();
                    const auto field = std::ranges::find(property, name, &asset::DataField::name);
                    *field = shape_mass_components(
                        name, offset, bytes, unpack_shape_vector(bytes), "hkPackedVector3 · DATA", "i16 LE · DATA");
                }
                const auto offset = at + mass.at("majorAxisSpace");
                const auto bytes = data.subspan(offset).first<8>();
                const auto axes = std::ranges::find(property, "majorAxisSpace", &asset::DataField::name);
                *axes = shape_mass_components(
                    "majorAxisSpace", offset, bytes, unpack_shape_major_axes(bytes), "u16[4] · DATA", "u16 LE · DATA");
            } else {
                partial = true;
                property.push_back(
                    {"propertyKey", with_encoding({asset::DataSymbol{key_value, {}}}, key_at, "u16 LE · DATA", key)});
            }
            properties.push_back({std::move(property)});
        }
        fields.push_back({"properties",
            with_encoding({std::move(properties)},
                property_owner,
                "rel64 + count + capacityAndFlags · DATA",
                data.subspan(property_owner, layouts.relative64.size))});
        fields.push_back({"capacityAndFlags",
            source_value(property_at + layouts.relative64.at("capacityAndFlags"), 4, "u32 LE · DATA")});
        shapes.push_back({std::move(fields)});

        asset::MeshData mesh;
        mesh.surface_index = object.index;
        const auto vertices = arrays[0], planes = arrays[1], faces = arrays[2], indices = arrays[3];
        const auto &vertex = layouts.hull_row(0);
        const auto &plane = layouts.hull_row(1);
        const auto &face = layouts.hull_row(2);
        const auto &index = layouts.hull_row(3);
        for (std::size_t at = 0; at < vertices.size(); at += vertex.size) {
            mesh.positions.push_back({shape_float(vertices.subspan(at + vertex.at("x"))),
                shape_float(vertices.subspan(at + vertex.at("y"))),
                shape_float(vertices.subspan(at + vertex.at("z")))});
        }
        const auto index_count = indices.size() / index.size;
        const auto index_at = index.at("vertexIndex");
        const auto read_index = [&](std::size_t row) {
            return indices[row * index.size + index_at];
        };
        for (std::size_t row = 0; row < index_count; ++row) {
            if (read_index(row) >= mesh.positions.size()) {
                return invalid_shape(failure, "Physics shape hull index is outside its vertex array");
            }
        }
        for (std::size_t at = 0, face_index = 0; at < faces.size(); at += face.size, ++face_index) {
            const auto first = static_cast<std::size_t>(data_word(faces.subspan(at + face.at("firstIndex"), 2)));
            const auto length = static_cast<std::size_t>(faces[at + face.at("numIndices")]);
            if (first > index_count || length > index_count - first) {
                return invalid_shape(failure, "Physics shape face is outside its index array");
            }
            for (std::size_t i = 1; i + 1 < length; ++i) {
                std::array<std::uint32_t, 3> triangle{
                    read_index(first), read_index(first + i), read_index(first + i + 1)};
                if (triangle[0] == triangle[1] || triangle[0] == triangle[2] || triangle[1] == triangle[2]) {
                    continue;
                }
                if (face_index < planes.size() / plane.size) {
                    const auto a = mesh.positions[triangle[0]], b = mesh.positions[triangle[1]],
                               c = mesh.positions[triangle[2]];
                    const auto row = planes.subspan(face_index * plane.size, plane.size);
                    const asset::Vec3 u{b[0] - a[0], b[1] - a[1], b[2] - a[2]},
                        v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
                    const float facing = (u[1] * v[2] - u[2] * v[1]) * shape_float(row.subspan(plane.at("x"))) +
                        (u[2] * v[0] - u[0] * v[2]) * shape_float(row.subspan(plane.at("y"))) +
                        (u[0] * v[1] - u[1] * v[0]) * shape_float(row.subspan(plane.at("z")));
                    if (facing < 0) {
                        std::swap(triangle[1], triangle[2]);
                    }
                }
                mesh.triangles.push_back(triangle);
            }
        }
        if (object.variant.kind == PhysicsShapeKind::sphere && mesh.positions.size() == 1 && faces.empty() &&
            radius > 0) {
            const auto center = mesh.positions.front();
            tessellate_shape_sphere(mesh, center, radius);
        }
        auto &scene = preview.scene;
        scene.partitions.push_back({std::format("{} · {} · {:.7g}", object.index, object.variant.label, scale), {}});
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
