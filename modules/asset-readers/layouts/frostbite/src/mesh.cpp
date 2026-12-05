#include "ebx.hpp"
#include "cloth.hpp"
#include "depot.hpp"

#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <tuple>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr std::uint64_t pointer_base = 16;
        constexpr std::uint64_t section_size = 368;

        struct Lod {
            std::uint64_t sections = 0;
            std::uint64_t source_offset = 0;
            std::uint32_t count = 0, index_width = 0, index_bytes = 0, vertex_bytes = 0, inline_offset = 0;
            View chunk;
        };

        bool read_lod(View bytes, std::uint64_t relative, Lod &lod, diagnostics::Failure &failure) {
            if (!contains(bytes, pointer_base, relative) || !contains(bytes, pointer_base + relative, 136)) {
                return invalid_content(failure, "MeshSet LOD pointer exceeds the resource body");
            }
            const auto at = pointer_base + relative;
            lod.source_offset = at;
            const auto sections = little<std::uint64_t>(bytes, at + 12);
            lod.count = little<std::uint32_t>(bytes, at + 8);
            if (!sections || !contains(bytes, pointer_base, sections) ||
                !contains(bytes, pointer_base + sections, lod.count * section_size)) {
                return invalid_content(failure, "MeshSet section array exceeds the resource body");
            }
            lod.sections = pointer_base + sections;
            const auto format = little<std::uint32_t>(bytes, at + 84);
            if (format != 33 && format != 46) {
                return unavailable_content(failure, "MeshSet index format has no verified preview decoder");
            }
            lod.index_width = format == 33 ? 2 : 4;
            lod.index_bytes = little<std::uint32_t>(bytes, at + 88);
            lod.vertex_bytes = little<std::uint32_t>(bytes, at + 92);
            lod.inline_offset = little<std::uint32_t>(bytes, at + 132);
            lod.chunk = bytes.subspan(at + 116, 16);
            return true;
        }

        bool string_at(
            View bytes, std::uint64_t raw, std::optional<std::string> &output, diagnostics::Failure &failure) {
            if (!raw) {
                output.reset();
                return true;
            }
            if (!contains(bytes, pointer_base, raw) || !contains(bytes, pointer_base + raw, 1)) {
                return invalid_content(failure, "MeshSet string pointer exceeds the resource body");
            }
            const auto start = bytes.begin() + pointer_base + raw;
            const auto end = std::find(start, bytes.end(), 0);
            if (end == bytes.end()) {
                return invalid_content(failure, "MeshSet string has no terminator in its source body");
            }
            output.emplace(start, end);
            return true;
        }

        struct AttributeStream {
            std::uint64_t start = 0;
            std::uint8_t stride = 0, component_bytes = 0;

            float component(View vertices, std::size_t index, std::size_t lane) const {
                const auto at = start + index * stride + lane * component_bytes;
                if (component_bytes == 4) {
                    return std::bit_cast<float>(little<std::uint32_t>(vertices, at));
                }
                return model::half_float(little<std::uint16_t>(vertices, at));
            }
        };

        struct ReferenceUse {
            bool bound = false;
            bool unresolved = false;
            bool render_bones = false;
        };

        /** @brief 通过原始权重和编号应用参考矩阵，同时保留未绑定的源空间贡献。
         *  @param[in,out] directions 可选的参考表面 T、B、N 列。使用同一矩阵的线性部分并在调用方归一化。
         */
        bool reference_position(View section,
            View vertices,
            const std::array<AttributeStream, 2> &joints,
            const std::array<AttributeStream, 2> &weights,
            const MeshSkinPose &reference,
            View joint_table,
            std::size_t vertex,
            asset::Vec3 &position,
            ReferenceUse &usage,
            diagnostics::Failure &failure,
            std::array<asset::Vec3, 3> *directions,
            std::uint8_t *inactive_weight) {
            auto adjusted = position;
            std::array<asset::Vec3, 3> posed_directions{};
            unsigned weight_sum = 0;
            unsigned inactive_sum = 0;
            unsigned influences = 0;
            for (std::size_t group = 0; group < joints.size() && joints[group].stride; ++group) {
                const auto joint_at = joints[group].start + vertex * joints[group].stride;
                const auto weight_at = weights[group].start + vertex * weights[group].stride;
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    const auto weight = vertices[weight_at + lane];
                    if (!weight) {
                        continue;
                    }
                    ++influences;
                    weight_sum += weight;
                    const auto index = little<std::uint16_t>(vertices, joint_at + lane * 2);
                    if (inactive_weight && std::ranges::binary_search(reference.inactive_joints, index)) {
                        inactive_sum += weight;
                    }
                    const asset::SceneTransform *transform = nullptr;
                    if (index & 0x8000) {
                        const auto render_bone = index & 0x7fffu;
                        if (render_bone < reference.render_bones.size()) {
                            transform = &reference.render_bones[render_bone];
                            usage.render_bones = true;
                        }
                    } else if (index < joint_table.size() / 2 &&
                        little<std::uint16_t>(joint_table, index * 2) == index) {
                        const auto primary = reference.transforms.find(index);
                        if (primary != reference.transforms.end()) {
                            transform = &primary->second;
                        }
                    }
                    if (!transform) {
                        if (reference.source == MeshSkinSource::equipment_pose) {
                            return unavailable_content(
                                failure, "MeshSet vertex is outside the verified equipment reference palette");
                        }
                        usage.unresolved = true;
                        continue;
                    }
                    const auto &matrix = *transform;
                    const auto factor = static_cast<float>(weight) / 255.0f;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const auto item = matrix[axis] * position[0] + matrix[4 + axis] * position[1] +
                            matrix[8 + axis] * position[2] + matrix[12 + axis];
                        adjusted[axis] += (item - position[axis]) * factor;
                    }
                    if (directions) {
                        for (std::size_t column = 0; column < directions->size(); ++column) {
                            const auto &source = (*directions)[column];
                            for (std::size_t axis = 0; axis < source.size(); ++axis) {
                                const auto value = matrix[axis] * source[0] + matrix[4 + axis] * source[1] +
                                    matrix[8 + axis] * source[2];
                                posed_directions[column][axis] += value * factor;
                            }
                        }
                    }
                    usage.bound = true;
                }
            }
            if (weight_sum != 255 || influences > (section[318] & 15u)) {
                return invalid_content(
                    failure, "MeshSet reference vertex weights do not match their source declaration");
            }
            position = adjusted;
            if (inactive_weight) {
                *inactive_weight = static_cast<std::uint8_t>(inactive_sum);
            }
            if (directions) {
                *directions = posed_directions;
            }
            return true;
        }

        /** @brief 标记类别 0 至 2 的表面区段和类别 3 的深度区段。 */
        bool section_categories(
            View bytes, const Lod &lod, std::vector<MeshSectionSource> &output, diagnostics::Failure &failure) {
            output.resize(lod.count);
            for (std::size_t category = 0; category < 4; ++category) {
                const auto field = lod.source_offset + 20 + 12 * category;
                const auto count = little<std::uint32_t>(bytes, field);
                const auto pointer = little<std::uint64_t>(bytes, field + 4);
                if (!count) {
                    continue;
                }
                if (!pointer || !contains(bytes, pointer_base, pointer) ||
                    !contains(bytes, pointer_base + pointer, count)) {
                    return invalid_content(failure, "MeshSet surface category exceeds its resource");
                }
                for (std::uint8_t section : bytes.subspan(pointer_base + pointer, count)) {
                    if (section >= lod.count) {
                        return invalid_content(failure, "MeshSet surface category references an absent section");
                    }
                    if (category == 3) {
                        output[section].depth = true;
                    } else {
                        output[section].surface = true;
                    }
                }
            }
            return true;
        }

        /** @brief 核对原始包裹顶点顺序与 MeshSet 的连续表面顶点流。 */
        bool check_cloth_sections(View bytes,
            const Lod &lod,
            std::span<const MeshSectionSource> sections,
            std::uint32_t wrapped_vertices,
            diagnostics::Failure &failure) {
            std::uint64_t position = 0, vertices = 0;
            for (std::size_t index = 0; index < sections.size(); ++index) {
                if (!sections[index].surface) {
                    continue;
                }
                const auto section = bytes.subspan(lod.sections + index * section_size, section_size);
                const auto start = little<std::uint32_t>(section, 40);
                const auto count = little<std::uint32_t>(section, 44);
                const auto streams = section[197];
                if (position != start || !count || !streams || streams > 16) {
                    return unavailable_content(
                        failure, "Frostbite cloth mesh does not have consecutive surface vertex streams");
                }
                for (unsigned stream = 0; stream < streams; ++stream) {
                    position += std::uint64_t{count} * section[164 + stream * 2];
                }
                vertices += count;
            }
            if (position > lod.vertex_bytes) {
                return invalid_content(failure, "Frostbite cloth vertex streams exceed the source LOD");
            }
            return vertices == wrapped_vertices ||
                unavailable_content(failure, "Frostbite cloth wrapping and mesh surfaces have different vertex counts");
        }

        /** @brief 将已核对索引域的布料参考矩阵应用到源位置和实际存在的方向通道。 */
        void apply_cloth(
            asset::MeshData &geometry, MeshSectionSource *source, std::span<const asset::SceneTransform> matrices) {
            for (std::size_t index = 0; index < matrices.size(); ++index) {
                const auto &matrix = matrices[index];
                const auto apply = [&matrix](auto &vertex, float point) {
                    const auto original = vertex;
                    for (std::size_t row = 0; row < 3; ++row) {
                        vertex[row] = matrix[row] * original[0] + matrix[4 + row] * original[1] +
                            matrix[8 + row] * original[2] + matrix[12 + row] * point;
                    }
                };
                const auto direction = [&apply](auto &vertex) {
                    apply(vertex, 0.0f);
                    const auto length = std::hypot(vertex[0], vertex[1], vertex[2]);
                    if (length > 0.0f && std::isfinite(length)) {
                        for (std::size_t row = 0; row < 3; ++row) {
                            vertex[row] /= length;
                        }
                    }
                };
                apply(geometry.positions[index], 1.0f);
                if (geometry.normals) {
                    direction((*geometry.normals)[index]);
                }
                if (geometry.tangents) {
                    direction((*geometry.tangents)[index]);
                }
                if (source) {
                    for (auto &column : source->tangent_frame) {
                        if (!column.empty()) {
                            direction(column[index]);
                        }
                    }
                    for (auto &column : source->posed_surface_basis) {
                        if (!column.empty()) {
                            direction(column[index]);
                        }
                    }
                }
            }
        }

        void section_materials(
            View bytes, const Lod &lod, std::uint32_t level, std::vector<MeshSectionSource> &output) {
            for (std::uint32_t n = 0; n < lod.count; ++n) {
                const auto section = bytes.subspan(lod.sections + n * section_size, section_size);
                auto &source = output[n];
                source.original_material = little<std::uint16_t>(section, 28);
                source.lod = level;
                source.additive_variation = (section[26] & 0x10) != 0;
                source.compiled_key = little<std::uint64_t>(section, 304);
            }
        }

        using DepthVertex = std::array<std::uint32_t, 8>;
        using DepthTriangle = std::array<DepthVertex, 3>;

        std::vector<DepthTriangle> depth_triangles(const asset::MeshData &mesh) {
            std::vector<DepthVertex> vertices(mesh.positions.size());
            for (std::size_t n = 0; n < vertices.size(); ++n) {
                const auto &position = mesh.positions[n];
                const auto &uv = (*mesh.uvs)[n];
                const auto &normal = (*mesh.normals)[n];
                const std::array values{
                    position[0], position[1], position[2], uv[0], uv[1], normal[0], normal[1], normal[2]};
                std::ranges::transform(values, vertices[n].begin(), [](float value) {
                    return std::bit_cast<std::uint32_t>(value);
                });
            }
            std::vector<DepthTriangle> triangles;
            triangles.reserve(mesh.triangles.size());
            for (const auto &triangle : mesh.triangles) {
                const auto &a = vertices[triangle[0]];
                const auto &b = vertices[triangle[1]];
                const auto &c = vertices[triangle[2]];
                triangles.push_back(
                    (std::min)({DepthTriangle{a, b, c}, DepthTriangle{b, c, a}, DepthTriangle{c, a, b}}));
            }
            return triangles;
        }

        /** @brief 按三角面的原始位置、UV、法线和绕序核对深度输入。允许深度区段合并顶点或重排三角面。 */
        void match_depth_sections(std::span<const asset::MeshData> meshes, std::vector<MeshSectionSource> &sections) {
            using SectionShape = std::tuple<std::uint16_t, std::size_t, bool>;
            std::map<SectionShape, std::vector<std::size_t>> depth_sections;
            const auto shape = [&](std::size_t n) {
                return SectionShape{
                    sections[n].original_material, meshes[n].triangles.size(), sections[n].additive_variation};
            };
            for (std::size_t n = 0; n < meshes.size(); ++n) {
                if (sections[n].depth && sections[n].compiled_key && meshes[n].uvs && meshes[n].normals) {
                    depth_sections[shape(n)].push_back(n);
                }
            }
            for (std::size_t n = 0; n < meshes.size(); ++n) {
                auto &section = sections[n];
                const auto &mesh = meshes[n];
                if (!section.surface || !mesh.uvs || !mesh.normals) {
                    continue;
                }
                const auto candidates = depth_sections.find(shape(n));
                if (candidates == depth_sections.end()) {
                    continue;
                }
                auto surface = depth_triangles(mesh);
                std::ranges::sort(surface);
                for (const auto candidate : candidates->second) {
                    auto depth = depth_triangles(meshes[candidate]);
                    std::ranges::sort(depth);
                    if (surface != depth) {
                        continue;
                    }
                    const auto key = sections[candidate].compiled_key;
                    if (section.depth_key && section.depth_key != key) {
                        section.depth_key.reset();
                        break;
                    }
                    section.depth_key = key;
                }
            }
        }

        /** @brief 核对完整 192 位区段掩码与源文件有序 UInt16 部件表。 */
        bool section_parts(View body,
            const Lod &lod,
            View section,
            std::uint32_t ordinal,
            std::uint16_t count,
            View &output,
            diagnostics::Failure &failure) {
            if (!contains(body, lod.source_offset + 176, 8)) {
                return invalid_content(failure, "MeshSet LOD is missing its part mask pointer");
            }
            const auto mask = little<std::uint64_t>(body, lod.source_offset + 176);
            const auto part_table = little<std::uint64_t>(section, 16);
            const auto part_count = little<std::uint16_t>(section, 24);
            if (!mask || !part_table || !part_count || !contains(body, pointer_base, mask) ||
                !contains(body, pointer_base + mask, lod.count * 24ull) || !contains(body, pointer_base, part_table) ||
                !contains(body, pointer_base + part_table, part_count * 2ull)) {
                return invalid_content(failure, "MeshSet part mask or section table exceeds its declaration");
            }
            const auto flags = body.subspan(pointer_base + mask + ordinal * 24ull, 24);
            const auto parts = body.subspan(pointer_base + part_table, part_count * 2ull);
            std::size_t checked = 0;
            for (std::uint16_t part = 0; part < 192; ++part) {
                if (!(flags[part / 8] & (1u << (part % 8)))) {
                    continue;
                }
                if (part >= count || checked >= part_count || little<std::uint16_t>(parts, checked * 2) != part) {
                    return invalid_content(failure, "MeshSet part mask differs from its ordered section table");
                }
                ++checked;
            }
            if (checked != part_count) {
                return invalid_content(failure, "MeshSet section table contains unlisted part numbers");
            }
            output = flags;
            return true;
        }

        /** @brief 按软件 SRV 元素的位置、格式与物理地址核对其原始普通 UV 属性。 */
        template<std::size_t Count>
        std::optional<std::array<std::uint8_t, Count>> software_uv_routes(View section,
            const std::array<std::uint64_t, 16> &starts,
            std::array<const AttributeStream *, 4> attributes,
            std::uint8_t streams,
            std::size_t first,
            std::uint8_t format,
            std::uint8_t component_bytes) {
            if (section[296] < first + Count || section[296] > 16 || section[297] < streams || section[297] > 16) {
                return {};
            }
            // 软件声明可附加源流。仅当前部物理流完整匹配时复用普通 UV 地址。
            if (section[297] != streams &&
                !std::ranges::equal(section.subspan(264, 2 * streams), section.subspan(164, 2 * streams))) {
                return {};
            }
            std::array<std::uint8_t, Count> result{};
            for (std::size_t n = 0; n < result.size(); ++n) {
                const auto element = section.subspan(200 + (first + n) * 4, 4);
                const auto stream = element[3];
                if (element[0] != 0x21 + n || element[1] != format || stream >= streams) {
                    return {};
                }
                const auto stride = section[264 + stream * 2];
                if (stride != section[164 + stream * 2] || section[265 + stream * 2] ||
                    element[2] + 2 * component_bytes > stride) {
                    return {};
                }
                const auto position = starts[stream] + element[2];
                const auto found = std::ranges::find_if(attributes, [&](const auto *attribute) {
                    return attribute->start == position && attribute->stride == stride &&
                        attribute->component_bytes == component_bytes;
                });
                if (found == attributes.end()) {
                    return {};
                }
                result[n] = static_cast<std::uint8_t>(found - attributes.begin());
            }
            return result;
        }

        /** @brief 按区段原始声明读取位置、显式法线、切线和纹理坐标。 */
        bool vertex_attributes(View section,
            View vertices,
            asset::MeshData &mesh,
            const MeshSkinPose *reference,
            View joint_table,
            View part_mask,
            View part_bounds,
            MeshSectionSource *material_source,
            std::vector<std::uint8_t> *inactive_weights,
            bool cloth_reference,
            ReferenceUse &reference_use,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto vertex_start = little<std::uint32_t>(section, 40);
            const auto count = little<std::uint32_t>(section, 44);
            const auto element_count = section[196];
            const auto stream_count = section[197];
            if (!count || !element_count || element_count > 16 || !stream_count || stream_count > 16) {
                return invalid_content(failure, "MeshSet section has an invalid vertex or declaration count");
            }
            std::array<std::uint64_t, 16> starts{};
            std::uint64_t end = vertex_start;
            for (std::size_t n = 0; n < stream_count; ++n) {
                const auto stride = section[164 + n * 2];
                if (!stride || section[165 + n * 2]) {
                    return unavailable_content(failure, "MeshSet vertex stream has an unsupported classification");
                }
                starts[n] = end;
                end += std::uint64_t{count} * stride;
            }
            if (end > vertices.size()) {
                return invalid_content(failure, "MeshSet vertex streams exceed the LOD vertex buffer");
            }
            if (inactive_weights) {
                inactive_weights->resize(count);
            }
            // VS 451875 将声明中唯一的 0x1E/0x0D 列按四个无符号字节归一化后写入 TEXCOORD0。
            constexpr std::array<std::uint8_t, 24> palette_elements{
                1, 8, 0, 0, 9, 8, 0, 1, 0x1e, 0x0d, 0, 2, 6, 8, 0, 3, 0x21, 6, 0, 4, 0x33, 0x0c, 0, 5};
            constexpr std::array<std::uint8_t, 12> palette_streams{8, 0, 8, 0, 4, 0, 8, 0, 4, 0, 4, 0};
            const bool read_palette_colors = material_source && element_count == 6 && stream_count == 6 &&
                std::ranges::equal(section.subspan(100, palette_elements.size()), palette_elements) &&
                std::ranges::equal(section.subspan(164, palette_streams.size()), palette_streams);
            AttributeStream position, normal, tangent, uv, second_uv, parts, material_selector, coat_color,
                primary_color;
            std::array<AttributeStream, 2> joints, weights, tangent_frame, additional_uv;
            for (std::size_t n = 0; n < element_count; ++n) {
                const auto field = section.subspan(100 + n * 4, 4);
                AttributeStream *attribute = nullptr;
                const auto format = field[1];
                std::uint8_t width = 0;
                switch (field[0]) {
                case 1:
                    attribute = &position;
                    width = format == 3 ? 12 : format == 8 ? 8 : 0;
                    break;
                case 2:
                case 3:
                    if (!part_mask.empty() && field[0] == 2) {
                        attribute = &parts;
                        width = format == 22 ? 4 : 0;
                        break;
                    }
                    if (!reference) {
                        continue;
                    }
                    attribute = &joints[field[0] - 2];
                    width = format == 23 ? 8 : 0;
                    break;
                case 4:
                case 5:
                    if (!reference) {
                        continue;
                    }
                    attribute = &weights[field[0] - 4];
                    width = format == 13 ? 4 : 0;
                    break;
                case 6:
                    attribute = &normal;
                    width = format == 8 ? 8 : 0;
                    break;
                case 7:
                case 8:
                    if (!material_source || format != 8) {
                        continue;
                    }
                    attribute = &tangent_frame[field[0] - 7];
                    width = 8;
                    break;
                case 9:
                    if (format != 8) {
                        continue;
                    }
                    attribute = &tangent;
                    width = 8;
                    break;
                case 0x1e:
                    if (!material_source || format != 0x0d || section[296] <= 8 ||
                        !std::ranges::equal(field, section.subspan(200 + 8 * 4, 4))) {
                        continue;
                    }
                    attribute = &coat_color;
                    width = 4;
                    break;
                case 0x1f:
                    if (!material_source || format != 0x0d || section[296] <= 6 ||
                        !std::ranges::equal(field, section.subspan(200 + 6 * 4, 4))) {
                        continue;
                    }
                    attribute = &primary_color;
                    width = 4;
                    break;
                case 0x21:
                    attribute = &uv;
                    width = format == 2 ? 8 : format == 6 ? 4 : 0;
                    break;
                case 0x22:
                    if (!material_source || (format != 2 && format != 6)) {
                        continue;
                    }
                    attribute = &second_uv;
                    width = format == 2 ? 8 : 4;
                    break;
                case 0x23:
                case 0x24:
                    if (!material_source || format != 6) {
                        continue;
                    }
                    attribute = &additional_uv[field[0] - 0x23];
                    width = 4;
                    break;
                case 0x33:
                    if (!material_source || format != 0x0c) {
                        continue;
                    }
                    attribute = &material_selector;
                    width = 4;
                    break;
                default:
                    continue;
                }
                const auto offset = field[2];
                const auto stream = field[3];
                if (stream >= stream_count || attribute->stride) {
                    return invalid_content(failure, "MeshSet attribute does not declare a unique vertex stream");
                }
                if (!width) {
                    return unavailable_content(failure, "MeshSet vertex attribute encoding is unsupported");
                }
                const auto stride = section[164 + stream * 2];
                if (offset + width > stride) {
                    return invalid_content(failure, "MeshSet attribute does not fit in its vertex stride");
                }
                *attribute = {starts[stream] + offset, stride, static_cast<std::uint8_t>(format <= 4 ? 4 : 2)};
            }
            if (!position.stride) {
                return invalid_content(failure, "MeshSet section has no position declaration");
            }
            if (!part_mask.empty() && !parts.stride) {
                return unavailable_content(failure, "MeshSet section has no verified native part number stream");
            }
            if (reference && (!joints[0].stride || !weights[0].stride || !joints[1].stride != !weights[1].stride)) {
                return unavailable_content(failure, "MeshSet section lacks paired reference skin streams");
            }
            AttributeStream software_color;
            if (material_source) {
                const std::array<const AttributeStream *, 4> source_uv{
                    &uv, &second_uv, &additional_uv[0], &additional_uv[1]};
                material_source->software_uv_routes =
                    software_uv_routes<2>(section, starts, source_uv, stream_count, 3, 6, 2);
                if (material_source->software_uv_routes) {
                    material_source->software_layered_uv_routes =
                        software_uv_routes<4>(section, starts, source_uv, stream_count, 3, 6, 2);
                }
                material_source->software_float_uv_routes =
                    software_uv_routes<2>(section, starts, source_uv, stream_count, 4, 2, 4);
                // t5[16] 的索引 5 和 8 分别用于 Half2 UV2 和 RGBA8 原字。
                const auto decal_uv = section.subspan(200 + 5 * 4, 4);
                const auto color = section.subspan(200 + 8 * 4, 4);
                const auto uv_stream = decal_uv[3];
                const auto color_stream = color[3];
                if (section[296] >= 9 && section[296] <= 16 && section[297] == stream_count &&
                    uv_stream < stream_count && decal_uv[0] == 0x23 && decal_uv[1] == 6 && additional_uv[0].stride &&
                    section[264 + 2 * uv_stream] == additional_uv[0].stride && !section[265 + 2 * uv_stream] &&
                    decal_uv[2] + 4 <= additional_uv[0].stride &&
                    starts[uv_stream] + decal_uv[2] == additional_uv[0].start && color_stream < stream_count &&
                    color[0] == 0x1e && color[1] == 0x0d) {
                    const auto stride = section[164 + 2 * color_stream];
                    const auto matching_color = [&] {
                        for (std::size_t n = 0; n < element_count; ++n) {
                            if (std::ranges::equal(section.subspan(100 + n * 4, 4), color)) {
                                return true;
                            }
                        }
                        return false;
                    };
                    if (stride == section[264 + 2 * color_stream] && !section[265 + 2 * color_stream] &&
                        color[2] + 4 <= stride && matching_color()) {
                        software_color = {starts[color_stream] + color[2], stride, 1};
                        material_source->software_uv2_color_blue.reserve(count);
                    }
                }
                // 软件顶点声明索引 14 保存原始逐面调色选择字。负流序号请求类型化默认缓冲。
                constexpr std::array<std::uint8_t, 4> default_selector{0x33, 0x0c, 0, 0xff};
                const auto selector = section.subspan(200 + 14 * 4, 4);
                const auto selector_stream = selector[3];
                const bool software_selector = section[296] >= 15 && section[296] <= 16 && section[297] <= 16;
                material_source->software_material_selector_default =
                    !material_selector.stride && software_selector && std::ranges::equal(selector, default_selector);
                material_source->software_material_selector_bound = material_selector.stride && software_selector &&
                    selector[0] == 0x33 && selector[1] == 0x0c && selector_stream < stream_count &&
                    selector_stream < section[297] && section[264 + selector_stream * 2] == material_selector.stride &&
                    !section[265 + selector_stream * 2] && selector[2] + 4 <= material_selector.stride &&
                    starts[selector_stream] + selector[2] == material_selector.start;
            }
            mesh.positions.reserve(count);
            if (normal.stride) {
                mesh.normals.emplace().reserve(count);
                if (tangent.stride) {
                    mesh.tangents.emplace().reserve(count);
                }
            }
            if (uv.stride) {
                mesh.uvs.emplace().reserve(count);
            }
            if (second_uv.stride) {
                material_source->second_uv.reserve(count);
            }
            for (std::size_t layer = 0; layer < additional_uv.size(); ++layer) {
                if (additional_uv[layer].stride) {
                    material_source->additional_uv[layer].reserve(count);
                }
            }
            const auto matches_software_stream = [&](std::size_t index,
                                                     std::uint8_t semantic,
                                                     std::uint8_t format,
                                                     std::uint8_t bytes,
                                                     const AttributeStream &attribute) {
                if (!attribute.stride || section[296] <= index || section[296] > 16 || section[297] > 16) {
                    return false;
                }
                const auto field = section.subspan(200 + index * 4, 4);
                const auto stream = field[3];
                return field[0] == semantic && field[1] == format && stream < stream_count && stream < section[297] &&
                    section[264 + 2 * stream] == attribute.stride && !section[265 + 2 * stream] &&
                    field[2] + bytes <= attribute.stride && starts[stream] + field[2] == attribute.start;
            };
            const auto half_position = position.component_bytes == 2 && matches_software_stream(0, 1, 8, 8, position);
            const auto float_position = position.component_bytes == 4 && matches_software_stream(0, 1, 3, 12, position);
            const auto half_normal = matches_software_stream(1, 6, 8, 8, normal);
            const auto half_basis = half_normal && matches_software_stream(2, 9, 8, 8, tangent);
            const auto half_position_basis = half_position && half_basis;
            if (material_source) {
                material_source->software_half_position = half_position;
                material_source->software_float_position = float_position;
            }
            if (material_source && material_source->surface) {
                const auto half_uv0 = matches_software_stream(3, 0x21, 6, 4, uv);
                material_source->software_half_position_uv0 = half_position && half_uv0;
                material_source->software_primary_tangent_uv0 = half_position_basis && half_uv0;
                if (!part_mask.empty()) {
                    for (std::size_t slot = 0; slot < material_source->software_part_streams.size(); ++slot) {
                        material_source->software_part_streams[slot] = matches_software_stream(slot, 2, 22, 4, parts);
                    }
                }
                material_source->software_float_position_tangent_uv0 = float_position && half_basis && half_uv0;
                material_source->software_float_position_normal = float_position && half_normal;
                material_source->software_float_position_normal_uv0 =
                    material_source->software_float_position_normal && matches_software_stream(4, 0x21, 2, 8, uv);
                material_source->software_coat_uvs = matches_software_stream(5, 0x23, 6, 4, additional_uv[0]) &&
                    matches_software_stream(6, 0x24, 6, 4, additional_uv[1]);
                if (material_source->software_uv_routes && (half_position || float_position)) {
                    material_source->software_position_y.resize(count);
                }
            }
            const bool valid_color0 = material_source && matches_software_stream(8, 0x1e, 0x0d, 4, coat_color);
            const bool read_patch_color = reference && valid_color0 && material_source->software_uv_routes.has_value();
            if (read_patch_color) {
                material_source->software_patch_color_blue.reserve(count);
            }
            const bool read_coat_color =
                valid_color0 && (material_source->software_coat_uvs || material_source->software_layered_uv_routes);
            if (read_coat_color) {
                material_source->software_coat_color.reserve(count);
            }
            const bool read_primary_color = material_source && material_source->software_primary_tangent_uv0 &&
                matches_software_stream(6, 0x1f, 0x0d, 4, primary_color);
            if (read_primary_color) {
                material_source->software_primary_color_alpha.reserve(count);
            }
            // 已核验的装备和履带排列从这一组软件槽读取位置、切线架及单组关节权重。
            const bool read_posed_basis = material_source && material_source->surface && reference &&
                (reference->source == MeshSkinSource::equipment_pose ||
                    reference->source == MeshSkinSource::vehicle_bind) &&
                !joints[1].stride && half_position_basis && matches_software_stream(9, 2, 23, 8, joints[0]) &&
                matches_software_stream(11, 4, 13, 4, weights[0]);
            // 7627a63b 只读取 t19 和 t21。单组蒙皮的软件声明仍在索引 10 和 12 保留类型，流序号为 0xff。
            constexpr std::array<std::uint8_t, 4> absent_second_joints{3, 23, 0, 0xff};
            constexpr std::array<std::uint8_t, 4> absent_second_weights{5, 13, 0, 0xff};
            const auto read_secondary_character_weights =
                matches_software_stream(10, 3, 23, 8, joints[1]) && matches_software_stream(12, 5, 13, 4, weights[1]);
            const auto single_character_weight_group = !joints[1].stride && !weights[1].stride && section[296] > 12 &&
                section[296] <= 16 && std::ranges::equal(section.subspan(200 + 10 * 4, 4), absent_second_joints) &&
                std::ranges::equal(section.subspan(200 + 12 * 4, 4), absent_second_weights);
            // 原生角色的 Half4、Float3 位置排列共用 Half4 方向架。
            const bool read_character_surface_basis = material_source && material_source->surface && reference &&
                reference->source == MeshSkinSource::character_bind && (half_position || float_position) &&
                half_basis && matches_software_stream(9, 2, 23, 8, joints[0]) &&
                matches_software_stream(11, 4, 13, 4, weights[0]) &&
                (read_secondary_character_weights || single_character_weight_group);
            // 布料使用同样的 -T、cross(N,T)*w、N，但方向随各点的原始包裹矩阵变换。
            const bool read_cloth_surface_basis = cloth_reference && material_source && material_source->surface &&
                material_source->software_uv_routes && float_position && half_basis;
            // 已核验的面部顶点排列从 t2 至 t4 读取 N、-T、B，蒙皮排列另用 t7 至 t10。
            const bool explicit_float_frame = material_source && material_source->surface &&
                material_source->software_float_position_normal_uv0 &&
                matches_software_stream(2, 7, 8, 8, tangent_frame[0]) &&
                matches_software_stream(3, 8, 8, 8, tangent_frame[1]) &&
                (!reference ||
                    (reference->source == MeshSkinSource::character_bind &&
                        matches_software_stream(6, 2, 23, 8, joints[0]) &&
                        matches_software_stream(7, 3, 23, 8, joints[1]) &&
                        matches_software_stream(8, 4, 13, 4, weights[0]) &&
                        matches_software_stream(9, 5, 13, 4, weights[1])));
            const bool read_surface_basis =
                read_posed_basis || read_character_surface_basis || read_cloth_surface_basis || explicit_float_frame;
            bool basis_valid = read_surface_basis;
            if (basis_valid) {
                for (auto &column : material_source->posed_surface_basis) {
                    column.reserve(count);
                }
            }
            const bool read_tangent_frame = normal.stride && tangent_frame[0].stride && tangent_frame[1].stride;
            if (read_tangent_frame) {
                for (auto &column : material_source->tangent_frame) {
                    column.reserve(count);
                }
            }
            if (material_selector.stride) {
                material_source->material_selector = vertices[material_selector.start];
                material_source->vertex_material_selectors.reserve(count);
            }
            if (read_palette_colors) {
                material_source->palette_vertex_colors.reserve(count);
            }
            ReferenceUse section_use;
            for (std::size_t n = 0; n < count; ++n) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (material_selector.stride) {
                    const auto selector = vertices[material_selector.start + n * material_selector.stride];
                    material_source->vertex_material_selectors.push_back(selector);
                    if (material_source->material_selector && selector != *material_source->material_selector) {
                        material_source->material_selector.reset();
                    }
                }
                if (software_color.stride) {
                    material_source->software_uv2_color_blue.push_back(
                        vertices[software_color.start + n * software_color.stride + 2]);
                }
                if (read_palette_colors) {
                    material_source->palette_vertex_colors.push_back(
                        little<std::uint32_t>(vertices, starts[2] + n * 4));
                }
                if (read_patch_color) {
                    material_source->software_patch_color_blue.push_back(
                        vertices[coat_color.start + n * coat_color.stride + 2]);
                }
                if (read_coat_color) {
                    const auto at = coat_color.start + n * coat_color.stride;
                    material_source->software_coat_color.push_back({vertices[at], vertices[at + 3]});
                }
                if (read_primary_color) {
                    material_source->software_primary_color_alpha.push_back(
                        vertices[primary_color.start + n * primary_color.stride + 3]);
                }
                asset::Vec3 point{position.component(vertices, n, 0),
                    position.component(vertices, n, 1),
                    position.component(vertices, n, 2)};
                if (material_source && !material_source->software_position_y.empty()) {
                    material_source->software_position_y[n] = point[1];
                }
                if (parts.stride) {
                    const auto at = parts.start + n * parts.stride;
                    const auto part = little<std::uint16_t>(vertices, at);
                    if (part != little<std::uint16_t>(vertices, at + 2) || part >= 192 ||
                        !(part_mask[part / 8] & (1u << (part % 8)))) {
                        return unavailable_content(failure, "MeshSet vertex part lanes differ or have no section bit");
                    }
                    if (!part_bounds.empty()) {
                        const auto bounds = part_bounds.subspan(std::size_t{part} * 32, 32);
                        for (std::size_t axis = 0; axis < 3; ++axis) {
                            const auto low = std::bit_cast<float>(little<std::uint32_t>(bounds, axis * 4));
                            const auto high = std::bit_cast<float>(little<std::uint32_t>(bounds, 16 + axis * 4));
                            const auto step = position.component_bytes == 2 ? 0x1p-10f : 0x1p-23f;
                            const auto quantization = step * (std::max)({std::abs(low), std::abs(high), 0x1p-14f});
                            if (!std::isfinite(low) || !std::isfinite(high) || low > high ||
                                point[axis] < low - quantization || point[axis] > high + quantization) {
                                return unavailable_content(
                                    failure, "MeshSet source positions do not match the original part bounds");
                            }
                        }
                    }
                }
                std::array<asset::Vec3, 3> basis{};
                if (basis_valid) {
                    auto &[surface_tangent, bitangent, surface_normal] = basis;
                    for (std::size_t axis = 0; axis < surface_tangent.size(); ++axis) {
                        surface_tangent[axis] = explicit_float_frame ? -tangent_frame[0].component(vertices, n, axis)
                                                                     : -tangent.component(vertices, n, axis);
                        surface_normal[axis] = normal.component(vertices, n, axis);
                    }
                    if (explicit_float_frame) {
                        for (std::size_t axis = 0; axis < bitangent.size(); ++axis) {
                            bitangent[axis] = tangent_frame[1].component(vertices, n, axis);
                        }
                    } else {
                        const auto sign = tangent.component(vertices, n, 3);
                        bitangent = {
                            sign * (surface_normal[1] * surface_tangent[2] - surface_normal[2] * surface_tangent[1]),
                            sign * (surface_normal[2] * surface_tangent[0] - surface_normal[0] * surface_tangent[2]),
                            sign * (surface_normal[0] * surface_tangent[1] - surface_normal[1] * surface_tangent[0])};
                    }
                }
                if (reference &&
                    !reference_position(section,
                        vertices,
                        joints,
                        weights,
                        *reference,
                        joint_table,
                        n,
                        point,
                        section_use,
                        failure,
                        basis_valid ? &basis : nullptr,
                        inactive_weights ? &(*inactive_weights)[n] : nullptr)) {
                    return false;
                }
                if (basis_valid) {
                    for (std::size_t column = 0; column < basis.size(); ++column) {
                        const auto &v = basis[column];
                        const auto length = std::hypot(v[0], v[1], v[2]);
                        if (!(length > 0.0f && std::isfinite(length))) {
                            basis_valid = false;
                            break;
                        }
                        material_source->posed_surface_basis[column].push_back(
                            {v[0] / length, v[1] / length, v[2] / length, 0.0f});
                    }
                }
                mesh.positions.push_back(point);
                if (mesh.normals) {
                    mesh.normals->push_back({normal.component(vertices, n, 0),
                        normal.component(vertices, n, 1),
                        normal.component(vertices, n, 2)});
                }
                if (mesh.tangents) {
                    // 原始 449576 从 0x09 解出 T=-xyz，B=cross(N,T)*w。
                    mesh.tangents->push_back({-tangent.component(vertices, n, 0),
                        -tangent.component(vertices, n, 1),
                        -tangent.component(vertices, n, 2),
                        tangent.component(vertices, n, 3)});
                }
                if (mesh.uvs) {
                    mesh.uvs->push_back({uv.component(vertices, n, 0), uv.component(vertices, n, 1)});
                }
                if (second_uv.stride) {
                    material_source->second_uv.push_back(
                        {second_uv.component(vertices, n, 0), second_uv.component(vertices, n, 1)});
                }
                for (std::size_t layer = 0; layer < additional_uv.size(); ++layer) {
                    const auto &uv_layer = additional_uv[layer];
                    if (uv_layer.stride) {
                        material_source->additional_uv[layer].push_back(
                            {uv_layer.component(vertices, n, 0), uv_layer.component(vertices, n, 1)});
                    }
                }
                if (read_tangent_frame) {
                    for (std::size_t i = 0; i < tangent_frame.size(); ++i) {
                        const auto &column = tangent_frame[i];
                        material_source->tangent_frame[i].push_back({column.component(vertices, n, 0),
                            column.component(vertices, n, 1),
                            column.component(vertices, n, 2),
                            0.0f});
                    }
                }
            }
            basis_valid = basis_valid && !section_use.unresolved;
            if (explicit_float_frame) {
                material_source->software_explicit_tangent_frame = basis_valid;
            }
            if (read_surface_basis && !basis_valid) {
                for (auto &column : material_source->posed_surface_basis) {
                    column.clear();
                }
            }
            if (section_use.bound && reference->source != MeshSkinSource::character_bind &&
                reference->source != MeshSkinSource::vehicle_bind) {
                // 当前只核验该模型组的位置通道，显示方向由本次几何重新构建。
                mesh.normals.reset();
                mesh.tangents.reset();
            }
            reference_use.bound |= section_use.bound;
            reference_use.unresolved |= section_use.unresolved;
            reference_use.render_bones |= section_use.render_bones;
            return true;
        }

        bool triangles(View section,
            View indices,
            std::uint32_t width,
            asset::MeshData &mesh,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto count = little<std::uint32_t>(section, 32);
            const auto at = std::uint64_t{little<std::uint32_t>(section, 36)} * width;
            if (section[31] != 3 || !contains(indices, at, std::uint64_t{count} * 3 * width)) {
                return invalid_content(failure, "MeshSet triangle list exceeds its LOD index buffer");
            }
            mesh.triangles.reserve(count);
            for (std::size_t n = 0; n < count; ++n) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::array<std::uint32_t, 3> triangle;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const auto index_at = at + (n * 3 + corner) * width;
                    const auto index = width == 2 ? little<std::uint16_t>(indices, index_at)
                                                  : little<std::uint32_t>(indices, index_at);
                    if (index >= mesh.positions.size()) {
                        return invalid_content(failure, "MeshSet triangle is outside its section vertex domain");
                    }
                    triangle[corner] = index;
                }
                // 重复索引没有可绘制面积，公共 MeshData 仅接收三点不同的投影三角形。
                if (triangle[0] != triangle[1] && triangle[0] != triangle[2] && triangle[1] != triangle[2]) {
                    mesh.triangles.push_back(triangle);
                }
            }
            return true;
        }

    }

    bool mesh_geometry(ContentRead &read,
        const Body &body,
        std::uint32_t requested,
        asset::ModelGeometry &output,
        diagnostics::Failure &failure,
        bool allow_reference_geometry,
        const MeshSkinPose *reference,
        std::vector<MeshSectionSource> *section_sources,
        bool read_material_vertices,
        const ClothReference *cloth) {
        const View bytes(body.bytes);
        Bytes metadata;
        if (!decode_resmeta(body.location.metadata, metadata, failure)) {
            return false;
        }
        if (metadata.size() != 16 || !contains(bytes, 0, 128) || little<std::uint32_t>(bytes, 8) != section_size) {
            return unavailable_content(failure, "MeshSet body and ResMeta layout are unsupported");
        }
        const auto body_size = little<std::uint32_t>(metadata, 0);
        const auto relocations = little<std::uint32_t>(metadata, 4);
        const auto inline_size = little<std::uint32_t>(metadata, 8);
        const auto inline_start = (std::uint64_t{body_size} + relocations + 15) & ~15ull;
        if (body_size < 128 || inline_start + inline_size != bytes.size() || relocations % 4) {
            return invalid_content(failure, "MeshSet ResMeta sizes do not match the decoded body");
        }
        const auto type = bytes[124];
        if (cloth &&
            (type != 1 || requested != 0 || !section_sources || cloth->lod_vertices.empty() ||
                cloth->lod_vertices.size() > 6 || cloth->first_lod.size() != cloth->lod_vertices.front())) {
            return unavailable_content(failure, "Frostbite cloth reference cannot be bound to this mesh request");
        }
        if (type == 1 && !allow_reference_geometry) {
            return unavailable_content(failure, "MeshSet skin palette is unresolved for this placement");
        }
        if (type == 2 && !allow_reference_geometry) {
            return unavailable_content(
                failure, "MeshSet part selection and transforms are unresolved for this placement");
        }
        if (type > 2) {
            return unavailable_content(failure, "MeshSet geometry type is unsupported");
        }
        const auto fields = bytes.first(body_size);
        std::uint16_t part_count = 0;
        View part_bounds;
        if (type == 2) {
            if (!contains(fields, 188, 20)) {
                return invalid_content(failure, "MeshSet part header is truncated");
            }
            part_count = little<std::uint16_t>(fields, 188);
            if (!part_count || part_count > 192) {
                return unavailable_content(failure, "MeshSet has no verified source part range");
            }
            const auto transforms_at = little<std::uint64_t>(fields, 192);
            if (transforms_at) {
                const auto bounds_at = little<std::uint64_t>(fields, 200);
                if (!bounds_at || !contains(fields, pointer_base, transforms_at) ||
                    !contains(fields, pointer_base + transforms_at, part_count * 64ull) ||
                    !contains(fields, pointer_base, bounds_at) ||
                    !contains(fields, pointer_base + bounds_at, part_count * 32ull)) {
                    return invalid_content(failure, "MeshSet original part matrix or bounds table exceeds its source");
                }
                // 参考几何以原始部件包围盒核对，同一表的矩阵用于另外的放置路径。
                part_bounds = fields.subspan(pointer_base + bounds_at, part_count * 32ull);
            }
        }
        asset::ModelGeometry result;
        const auto *skin = type == 1 && !cloth && reference && !reference->transforms.empty() ? reference : nullptr;
        ReferenceUse reference_use;
        std::vector<MeshSectionSource> source_sections;
        if (type == 1) {
            result.skeleton_diagnostic = asset::DataDiagnostic{"skin_palette_unresolved",
                "The native vertex positions are shown in source space. The skin palette is unresolved."};
        }
        if (type == 2) {
            result.skeleton_diagnostic = asset::DataDiagnostic{"part_selection_unresolved",
                "The authored part geometry is available. Active part selection is unresolved."};
        }
        result.source_units_per_meter = source_units_per_meter;
        result.source_up_axis = asset::SourceUpAxis::positive_y;
        result.logical_key = body.ref.native_key.value_or(body.ref.asset_id);
        if (!string_at(fields, little<std::uint64_t>(fields, 104), result.name, failure)) {
            return false;
        }
        result.selected_lod = requested;
        std::size_t wrapped_offset = 0;
        for (std::uint32_t level = 0; level < 6; ++level) {
            const auto raw = little<std::uint64_t>(fields, 48 + level * 8);
            if (cloth && (raw != 0) != (level < cloth->lod_vertices.size())) {
                return unavailable_content(failure, "Frostbite cloth wrapping and mesh have different original LODs");
            }
            if (!raw) {
                result.lods.push_back({level, 0, 0, "no_geometry_declared"});
                continue;
            }
            Lod lod;
            if (!read_lod(fields, raw, lod, failure)) {
                return false;
            }
            if (cloth) {
                std::vector<MeshSectionSource> other_sections;
                auto &cloth_sections = level == requested ? source_sections : other_sections;
                if (!section_categories(fields, lod, cloth_sections, failure) ||
                    !check_cloth_sections(fields, lod, cloth_sections, cloth->lod_vertices[level], failure)) {
                    return false;
                }
            }
            const auto start = static_cast<std::uint32_t>(result.material_keys.size());
            result.lods.push_back({level, start, lod.count});
            Bytes chunk;
            View mesh_data;
            if (level == requested) {
                if (section_sources && !cloth && !section_categories(fields, lod, source_sections, failure)) {
                    return false;
                }
                if (section_sources) {
                    section_materials(fields, lod, level, source_sections);
                }
                const auto required = std::uint64_t{lod.vertex_bytes} + lod.index_bytes;
                if (lod.inline_offset != UINT32_MAX) {
                    if (!contains(bytes, inline_start + lod.inline_offset, required)) {
                        return invalid_content(failure, "MeshSet inline LOD exceeds ResMeta inline storage");
                    }
                    mesh_data = bytes.subspan(inline_start + lod.inline_offset, required);
                } else {
                    Body data;
                    if (!read.body(
                            body.ref, chunk_type, hex_bytes(lod.chunk), data, failure, (required + 15) & ~15ull)) {
                        return false;
                    }
                    chunk = std::move(data.bytes);
                    mesh_data = chunk;
                }
            }
            for (std::uint32_t n = 0; n < lod.count; ++n) {
                const auto section = fields.subspan(lod.sections + n * section_size, section_size);
                std::optional<std::string> label;
                if (!string_at(fields, little<std::uint64_t>(section, 8), label, failure)) {
                    return false;
                }
                result.material_keys.push_back(std::move(label));
                if (level == requested) {
                    asset::MeshData mesh;
                    mesh.surface_index = n;
                    mesh.material_slot = start + n;
                    View joint_table, part_mask;
                    if (skin) {
                        const auto joint_count = little<std::uint16_t>(section, 24);
                        const auto joint_offset = little<std::uint64_t>(section, 16);
                        if (!joint_offset || !contains(fields, pointer_base, joint_offset) ||
                            !contains(fields, pointer_base + joint_offset, joint_count * 2ull)) {
                            return unavailable_content(failure, "MeshSet has no bounded reference joint number table");
                        }
                        joint_table = fields.subspan(pointer_base + joint_offset, joint_count * 2ull);
                    }
                    if (part_count && !section_parts(fields, lod, section, n, part_count, part_mask, failure)) {
                        return false;
                    }
                    std::vector<std::uint8_t> *inactive_weights = nullptr;
                    if (skin && !skin->inactive_joints.empty() && section_sources) {
                        inactive_weights = &source_sections[n].inactive_joint_weights;
                    }
                    if (!vertex_attributes(section,
                            mesh_data.first(lod.vertex_bytes),
                            mesh,
                            skin,
                            joint_table,
                            part_mask,
                            part_bounds,
                            section_sources && read_material_vertices ? &source_sections[n] : nullptr,
                            inactive_weights,
                            cloth != nullptr,
                            reference_use,
                            failure,
                            read.stop()) ||
                        !triangles(section,
                            mesh_data.subspan(lod.vertex_bytes),
                            lod.index_width,
                            mesh,
                            failure,
                            read.stop())) {
                        return false;
                    }
                    if (cloth && source_sections[n].surface) {
                        const auto matrices =
                            std::span{cloth->first_lod}.subspan(wrapped_offset, mesh.positions.size());
                        apply_cloth(mesh, &source_sections[n], matrices);
                        wrapped_offset += matrices.size();
                    }
                    result.meshes.push_back(std::move(mesh));
                }
            }
        }
        if (requested >= result.lods.size() || result.lods[requested].unavailable_reason) {
            return unavailable_content(failure, "MeshSet does not declare the requested LOD");
        }
        if (section_sources) {
            match_depth_sections(result.meshes, source_sections);
        }
        if (cloth) {
            result.skeleton_diagnostic = asset::DataDiagnostic{"cloth_reference_pose",
                "The original cloth point transforms and wrapping weights were applied in MeshSet vertex order."};
        } else if (reference_use.bound) {
            if (skin->source == MeshSkinSource::equipment_pose) {
                result.skeleton_diagnostic = asset::DataDiagnostic{"equipment_reference_pose",
                    "All weighted vertices use the original equipment reference pose and verified skeleton palette."};
            } else if (skin->source == MeshSkinSource::character_bind || skin->source == MeshSkinSource::vehicle_bind) {
                const auto vehicle = skin->source == MeshSkinSource::vehicle_bind;
                if (reference_use.unresolved) {
                    result.skeleton_diagnostic->message =
                        "The primary skeleton bind palette is applied. Additional source palette entries remain unresolved.";
                } else if (reference_use.render_bones) {
                    result.skeleton_diagnostic = asset::DataDiagnostic{
                        vehicle ? "vehicle_render_bones_reference_pose" : "character_render_bones_reference_pose",
                        std::format(
                            "The original primary and Renderbones bind palettes were applied, including {} authored supplemental matrices.",
                            skin->render_bones.size())};
                } else {
                    result.skeleton_diagnostic = asset::DataDiagnostic{
                        vehicle ? "vehicle_reference_pose" : "character_reference_pose",
                        vehicle ? "All weighted vertices use the original vehicle part's primary skeleton bind palette."
                                : "All weighted vertices use the actual character skeleton's primary bind palette."};
                }
            } else {
                result.skeleton_diagnostic->message =
                    "The model group's authored reference position matrices were applied. The active skin palette is unresolved.";
            }
        }
        if (!result.validate(failure)) {
            return false;
        }
        if (section_sources) {
            *section_sources = std::move(source_sections);
        }
        output = std::move(result);
        return true;
    }

    bool read_model(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::ModelReadOptions &options,
        asset::SourceModel &output,
        diagnostics::Failure &failure) {
        Body root;
        if (!read.root(ref, root, failure)) {
            return false;
        }
        Body mesh;
        if (ref.type_id == mesh_set_type) {
            mesh = std::move(root);
        } else if (!payload_resource(read, root, mesh_set_type, mesh, failure)) {
            return false;
        }

        asset::SourceModel result;
        result.asset = ref;
        const auto prepare_materials = !options.native_fields && options.materials && options.shaders && options.images;
        std::vector<MeshSectionSource> sections;
        if (!mesh_geometry(read,
                mesh,
                options.lod,
                result.model,
                failure,
                !options.native_fields,
                nullptr,
                prepare_materials ? &sections : nullptr,
                prepare_materials)) {
            return false;
        }
        if (prepare_materials && std::ranges::any_of(sections, &MeshSectionSource::surface)) {
            const auto &meshes = result.model.meshes;
            auto &appearance = result.appearance.emplace();
            BundleMaterials materials(read, options.image_options, ref);
            for (std::uint32_t index = 0; index < meshes.size(); ++index) {
                const auto &section = meshes[index];
                const auto &source = sections[section.surface_index];
                if (!source.surface) {
                    if (!bind_auxiliary_section(
                            read, ref, section, source, source.compiled_key, index, appearance, failure, true)) {
                        return false;
                    }
                    continue;
                }
                diagnostics::Failure issue;
                if (!materials.bind(ref, ref, source.compiled_key, source, index, section, appearance, issue) &&
                    !record_section_material_failure(section,
                        mesh.name.empty() ? ref.asset_id : mesh.name,
                        source.compiled_key,
                        {},
                        appearance,
                        std::move(issue),
                        failure)) {
                    return false;
                }
            }
        }
        if (result.model.skeleton_diagnostic && result.model.skeleton_diagnostic->code == "skin_palette_unresolved" &&
            model_type(ref.type_id) && !mesh_graph_skeleton(read, root, result.model, failure)) {
            return false;
        }
        if (!read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
