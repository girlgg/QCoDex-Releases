#include "ebx.hpp"
#include "cloth.hpp"
#include "depot.hpp"
#include "transform.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
#include <map>
#include <cstring>
#include <tuple>
#include <xmmintrin.h>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr std::uint64_t pointer_base = 16;
        constexpr std::uint64_t section_size = 368;

        /** @brief 核对 MeshSet 正文、重定位和内联区的共同边界。 */
        bool mesh_fields(const Body &body, View &fields, std::uint64_t &inline_start, diagnostics::Failure &failure) {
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
            inline_start = (std::uint64_t{body_size} + relocations + 15) & ~15ull;
            if (body_size < 128 || inline_start + inline_size != bytes.size() || relocations % 4) {
                return invalid_content(failure, "MeshSet ResMeta sizes do not match the decoded body");
            }
            fields = bytes.first(body_size);
            return true;
        }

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

        /// @brief CPU 几何与软件顶点流共用同一套主骨骼和 Renderbones 编号校验。
        const asset::SceneTransform *joint_pose(const MeshSkinPose &reference, View joint_table, std::uint16_t index) {
            if (index & 0x8000) {
                const auto id = index & 0x7fffu;
                return id < reference.render_bones.size() ? &reference.render_bones[id] : nullptr;
            }
            if (index >= joint_table.size() / 2 || little<std::uint16_t>(joint_table, index * 2) != index) {
                return nullptr;
            }
            const auto found = reference.transforms.find(index);
            return found == reference.transforms.end() ? nullptr : &found->second;
        }

        /** @brief 通过原始权重和编号应用参考矩阵，同时保留未绑定的源空间贡献。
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
            std::uint8_t *inactive_weight,
            asset::SkinWeights *animated) {
            if (animated) {
                animated->joints.emplace_back();
                animated->weights.emplace_back();
            }
            auto adjusted = position;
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
                    if (animated) {
                        const auto supplemental = index & 0x7fffu;
                        if ((index & 0x8000) && supplemental >= reference.primary_ancestors.size()) {
                            return unavailable_content(failure, "BF animation has no validated Renderbones parent");
                        }
                        animated->joints.back()[4 * group + lane] =
                            index & 0x8000 ? reference.primary_ancestors[supplemental] : index;
                        animated->weights.back()[4 * group + lane] = float(weight) / 255.f;
                    }
                    if (inactive_weight && std::ranges::binary_search(reference.inactive_joints, index)) {
                        inactive_sum += weight;
                    }
                    const auto *transform = joint_pose(reference, joint_table, index);
                    usage.render_bones |= transform && (index & 0x8000);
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
            return true;
        }

        /** @brief 标记类别 0 至 2 的表面区段和类别 3、4 的相机深度与投影区段。 */
        bool section_categories(
            View bytes, const Lod &lod, std::vector<MeshSectionSource> &output, diagnostics::Failure &failure) {
            output.resize(lod.count);
            for (std::size_t category = 0; category < 5; ++category) {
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
                    if (category == 4) {
                        output[section].shadow = true;
                    } else if (category == 3) {
                        output[section].depth = true;
                    } else {
                        output[section].surface = true;
                        output[section].category_one |= category == 1;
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

        /** @brief 按顶点应用已核对的参考矩阵，方向通道忽略平移。 */
        void apply_reference_pose(asset::MeshData &geometry, auto matrix_at) {
            for (std::size_t index = 0; index < geometry.positions.size(); ++index) {
                const auto &matrix = matrix_at(index);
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
            }
        }

        void section_materials(View bytes, const Lod &lod, std::vector<MeshSectionSource> &output) {
            for (std::uint32_t n = 0; n < lod.count; ++n) {
                const auto section = bytes.subspan(lod.sections + n * section_size, section_size);
                auto &source = output[n];
                source.original_material = little<std::uint16_t>(section, 28);
                source.additive_variation = (section[26] & 0x10) != 0;
                source.compiled_key = little<std::uint64_t>(section, 304);
                // 27309814 RVA 511346e..51134ed 将区段 +0x13e 低四位按单字节交给 Mesh:BonesPerVertex。
                source.conditions.bones_per_vertex = section[318] & 15u;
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

        /// @brief 895d4522、df8cf784 只取 t10 和 t12。两项次级声明均为 ff 时没有第二套权重。
        bool absent_secondary_skin(View section) {
            return section[296] >= 13 && (section[318] & 15) <= 4 &&
                little<std::uint32_t>(section, 240) == 0xff001703u &&
                little<std::uint32_t>(section, 248) == 0xff000d05u;
        }

        /**
         * @brief 按软件声明保留原始 Half4、Half2、部件、颜色与选择字。
         * @note 首 16 个字是软件声明槽的字节偏移，零表示无可用流，随后为可选的 24 字节部件位图。四或八权重蒙皮在物理流后附三行一组的骨骼矩阵和末尾的 32 位数量。
         *       仅支持原排列直接读取的紧密流；同一物理流允许映射到多个槽。
         */
        std::shared_ptr<const material::VertexMaterialInputs> software_streams(View section,
            View vertices,
            const std::array<std::uint64_t, 16> &starts,
            View part_mask,
            const MeshSkinPose *reference,
            View joint_table,
            bool &uses_secondary_weights,
            std::uint8_t &face_weights) {
            uses_secondary_weights = false;
            // 7688118e 的 t12 和 9e6a43b2 所属声明的 t16 为运行时历史位置。只读取物理流，
            // 不为尾部声明补造位置。9e6a43b2 从两个骨骼变换求历史，无需 t16。
            const auto runtime_position = [&](std::size_t offset) {
                return section[297] == section[197] + 1 && section[297] <= 16 && section[offset] == 0x15 &&
                    section[offset + 1] == 3 && !section[offset + 2] && section[offset + 3] == section[197] &&
                    section[264 + section[197] * 2] == 12 && !section[265 + section[197] * 2];
            };
            const bool character = section[296] == 16 && runtime_position(260) && section[200] == 1 &&
                section[201] == 3 && section[236] == 2 && section[244] == 4;
            const bool face = ((section[296] == 12 && runtime_position(244)) ||
                                  (section[296] == 11 && section[297] == section[197])) &&
                section[224] == 2 && section[225] == 23 && section[228] == 3 && section[229] == 23 &&
                section[232] == 4 && section[233] == 13 && section[236] == 5 && section[237] == 13;
            if ((!part_mask.empty() && part_mask.size() != 24) || !section[296] || section[296] > 16 ||
                (!face && !character && section[297] != section[197]) || section[297] > 16) {
                return {};
            }
            struct Field {
                std::uint8_t slot, semantic, format, width;
            };
            constexpr Field fields[]{{1, 1, 8, 8},
                {1, 1, 3, 12},
                {2, 6, 8, 8},
                {2, 0x1f, 13, 4},
                {2, 0x1e, 13, 4},
                {3, 6, 8, 8},
                {3, 7, 8, 8},
                {4, 8, 8, 8},
                {5, 0x21, 2, 8},
                {6, 0x22, 2, 8},
                {7, 2, 23, 8},
                {8, 3, 23, 8},
                {9, 4, 13, 4},
                {10, 5, 13, 4},
                {7, 0x1f, 13, 4},
                // 8ec159d7 的 t8 使用实例 +32，即 +8 流表中的第七项。
                {7, 2, 0x16, 4},
                {8, 2, 0x16, 4},
                {3, 0x1f, 13, 4},
                {3, 0x1e, 13, 4},
                {4, 6, 8, 8},
                {5, 0x21, 6, 4},
                {2, 0x21, 6, 4},
                {3, 0x21, 6, 4},
                {3, 0x22, 6, 4},
                {2, 2, 0x16, 4},
                {2, 2, 23, 8},
                {3, 4, 13, 4},
                {4, 0x1e, 13, 4},
                {5, 6, 8, 8},
                {3, 3, 23, 8},
                {4, 4, 13, 4},
                {5, 5, 13, 4},
                {6, 0x1e, 13, 4},
                {7, 6, 8, 8},
                // 2bd7d925、da91ed42 从风场颜色和法线后的第八槽读取遮罩坐标。
                {8, 0x21, 6, 4},
                {11, 3, 23, 8},
                {13, 5, 13, 4},
                {10, 2, 23, 8},
                {12, 4, 13, 4},
                {3, 9, 8, 8},
                {4, 0x21, 2, 8},
                {6, 0x21, 2, 8},
                {4, 0x21, 6, 4},
                {4, 0x22, 6, 4},
                {4, 0x23, 6, 4},
                {5, 0x22, 6, 4},
                {6, 0x22, 6, 4},
                // e46e17d1、209b2618 与 d104aab0 在保留两组影响流后读取 t6、t7。
                {6, 0x21, 6, 4},
                {4, 0x33, 0x0c, 4},
                {6, 0x33, 0x0c, 4},
                {7, 0x21, 6, 4},
                {8, 0x22, 6, 4},
                {7, 0x22, 6, 4},
                {6, 0x23, 6, 4},
                {7, 0x24, 6, 4},
                {8, 0x25, 6, 4},
                {9, 0x1e, 0x0d, 4},
                {10, 2, 0x16, 4},
                // a2667154 的 t18 和 8d0eb4f6 的 t21，按顶点保留 float2 UV 和原始子索引。
                {14, 0x2a, 3, 12},
                {15, 0x33, 0x0c, 4}};
            const auto count = little<std::uint32_t>(section, 44);
            std::array<std::uint32_t, 16> offsets{};
            std::array<std::uint32_t, 16> physical{};
            std::uint64_t size = sizeof(offsets) + part_mask.size();
            // 27309814：5087034..50870ed 对负流号取设备 +f8(2)，51cf6f0..51cf7b9 为它提供全零数据。
            // 仅接受已核对的颜色与选择字声明。Vulkan 合并流展开到顶点数，不依赖越界读取。
            std::uint32_t zero_stream = 0;
            for (const auto &field : fields) {
                const auto slot = field.slot - 1;
                const auto element = section.subspan(200 + 4 * slot, 4);
                const auto stream = element[3];
                if (slot >= section[296] || element[0] != field.semantic || element[1] != field.format ||
                    element[2] != 0) {
                    continue;
                }
                if ((field.slot == 9 || field.slot == 15 || (field.slot == 7 && field.semantic == 0x1f)) &&
                    stream == 0xff) {
                    if (!zero_stream) {
                        zero_stream = static_cast<std::uint32_t>(size);
                        size += std::uint64_t{count} * field.width;
                        if (size > UINT32_MAX) {
                            return {};
                        }
                    }
                    offsets[slot] = zero_stream;
                    continue;
                }
                if (stream >= section[197] || section[264 + stream * 2] != field.width || section[265 + stream * 2] ||
                    section[164 + stream * 2] != field.width) {
                    continue;
                }
                if (physical[stream] == 0) {
                    physical[stream] = static_cast<std::uint32_t>(size);
                    size += std::uint64_t{count} * field.width;
                    if (size > UINT32_MAX) {
                        return {};
                    }
                }
                offsets[slot] = physical[stream];
            }
            if (!offsets[0]) {
                return {};
            }
            material::VertexMaterialInputs inputs;
            auto &bytes = inputs.source_buffer;
            bytes.resize(size);
            std::ranges::copy(std::bit_cast<std::array<std::uint8_t, sizeof(offsets)>>(offsets), bytes.begin());
            std::ranges::copy(part_mask, bytes.begin() + sizeof(offsets));
            for (std::size_t stream = 0; stream < section[197]; ++stream) {
                if (physical[stream]) {
                    const auto length = std::size_t{count} * section[164 + stream * 2];
                    std::ranges::copy(vertices.subspan(starts[stream], length), bytes.begin() + physical[stream]);
                }
            }
            // 四或八权重蒙皮的紧密索引只在上传副本中重排。尾表每项三行，保留源空间或已核验的参考变换。
            const auto joints = face ? 6u : section[204] == 2 && section[205] == 23 ? 1u : 9u;
            // 眼表声明保留第二组索引和权重槽，但两者均无物理流。
            const bool single_face = face && section[231] == 0xff && section[239] == 0xff && (section[318] & 15) <= 4;
            const bool dual = !single_face && section[296] > joints + 1 && section[200 + 4 * (joints + 1)] == 3 &&
                !(joints == 9 && absent_secondary_skin(section));
            const auto weights = face ? 8u : joints == 1 ? (dual ? 3u : 2u) : 11u;
            if (face &&
                (!part_mask.empty() ||
                    !std::ranges::all_of(std::span{offsets}.first(7),
                        [](auto v) {
                return v != 0;
            }) || !offsets[8] ||
                    (!single_face && (!offsets[7] || !offsets[9])) || section[200] != 1 ||
                    (section[201] != 3 && section[201] != 8) || section[204] != 6 || section[208] != 7 ||
                    section[212] != 8 || section[216] != 0x21 || section[217] != 2 || section[220] != 0x22 ||
                    section[221] != 2)) {
                return {};
            }
            if (part_mask.empty() && offsets[joints] && offsets[weights] && section[200 + joints * 4] == 2 &&
                section[201 + joints * 4] == 23 && section[200 + weights * 4] == 4) {
                if ((section[318] & 15) > (dual ? 8 : 4) || (dual && (!offsets[joints + 1] || !offsets[weights + 1])) ||
                    size > UINT32_MAX - 4 - 52 * 65536 || count > UINT32_MAX / 8) {
                    return {};
                }
                const bool float_face = face && section[201] == 3 && section[296] == 12;
                face_weights = float_face ? 1 : 0;
                const bool animated = reference && reference->animation_skeleton;
                std::map<std::uint16_t, std::uint16_t> palette;
                for (std::size_t n = 0; n < count; ++n) {
                    unsigned sum = 0;
                    for (unsigned i = 0; i < (dual ? 8u : 4u); ++i) {
                        const auto group = i / 4;
                        const auto lane = i % 4;
                        const auto w = bytes[offsets[weights + group] + 4 * n + lane];
                        sum += w;
                        if (float_face && w && i != 3) {
                            // b113966c 取第二组的高两槽，1107ef81 取完整两组。
                            const std::uint8_t required = i < 4 ? 4 : i < 6 ? 8 : 6;
                            face_weights = std::max(face_weights, required);
                        }
                        if (group && w) {
                            uses_secondary_weights = true;
                        }
                        const auto at = offsets[joints + group] + 8 * n + 2 * lane;
                        const auto index = little<std::uint16_t>(bytes, at);
                        std::uint16_t slot = 0;
                        if (w) {
                            const auto [it, inserted] =
                                palette.try_emplace(index, static_cast<std::uint16_t>(palette.size()));
                            slot = it->second;
                            if (inserted) {
                                const auto *pose = reference ? joint_pose(*reference, joint_table, index) : nullptr;
                                if (reference && !pose) {
                                    return {};
                                }
                                if (animated) {
                                    // 记录紧密槽第一次出现的原顶点和影响槽，组合重映射后仍能取到相同的关节。
                                    const auto first = std::bit_cast<std::array<std::uint8_t, 4>>(
                                        static_cast<std::uint32_t>(n * 8 + i));
                                    bytes.insert(bytes.end(), first.begin(), first.end());
                                }
                                for (unsigned row = 0; row < 3; ++row) {
                                    for (unsigned col = 0; col < 4; ++col) {
                                        const auto value = pose ? (*pose)[4 * col + row] : float(row == col);
                                        const auto raw = std::bit_cast<std::array<std::uint8_t, 4>>(value);
                                        bytes.insert(bytes.end(), raw.begin(), raw.end());
                                    }
                                }
                            }
                        }
                        std::memcpy(bytes.data() + at, &slot, 2);
                    }
                    if (sum != 255) {
                        return {};
                    }
                }
                const auto count_bytes = std::bit_cast<std::array<std::uint8_t, 4>>(
                    static_cast<std::uint32_t>(palette.size()) | (animated ? 0x80000000u : 0u));
                bytes.insert(bytes.end(), count_bytes.begin(), count_bytes.end());
            }
            return material::retain_vertex_inputs(std::move(inputs));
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
            AttributeStream position, normal, tangent, uv, parts, material_selector;
            std::array<AttributeStream, 2> joints, weights;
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
                case 9:
                    if (format != 8) {
                        continue;
                    }
                    attribute = &tangent;
                    width = 8;
                    break;
                case 0x21:
                    attribute = &uv;
                    width = format == 2 ? 8 : format == 6 ? 4 : 0;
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
            // 先在副本中应用 PSD。下方 CPU 参考姿态和软件顶点流必须读取同一组浮点位置。
            Bytes deformed;
            if (reference && !reference->face_offsets.empty()) {
                if (position.stride != 12 || position.component_bytes != 4 || position.start != starts[0] ||
                    reference->face_offsets.size() != count || vertex_start != 0) {
                    return unavailable_content(failure, "Unverified Frostbite face PSD vertex layout");
                }
                deformed.assign(vertices.begin(), vertices.end());
                for (std::size_t i = 0; i < count; ++i) {
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const auto value = position.component(vertices, i, axis) + reference->face_offsets[i][axis];
                        const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(value);
                        std::ranges::copy(bytes, deformed.begin() + position.start + 12 * i + 4 * axis);
                    }
                }
                vertices = deformed;
            }
            if (!part_mask.empty() && !parts.stride) {
                return unavailable_content(failure, "MeshSet section has no verified native part number stream");
            }
            if (reference && (!joints[0].stride || !weights[0].stride || !joints[1].stride != !weights[1].stride)) {
                return unavailable_content(failure, "MeshSet section lacks paired reference skin streams");
            }
            if (reference && reference->animation_skeleton) {
                mesh.skin.emplace();
                mesh.skin->weights.reserve(count);
                mesh.skin->joints.reserve(count);
            }
            mesh.positions.reserve(count);
            if (normal.stride) {
                mesh.normals.emplace().reserve(count);
                if (tangent.stride) {
                    mesh.tangents.emplace().reserve(count);
                }
            }
            if (uv.stride) {
                mesh.uv_layers.emplace_back().reserve(count);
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
            if (material_source) {
                const bool depth_section = material_source->depth || material_source->shadow;
                material_source->software_plant_surface = material_source->surface && half_position &&
                    section[296] >= 7 && section[204] == 6 && section[208] == 9 && section[212] == 0x21 &&
                    section[220] == 0x1e && section[224] == 0x1f;
                material_source->software_static_leaf_depth = depth_section && half_position && section[296] == 3 &&
                    section[204] == 6 && section[205] == 8 && section[208] == 0x21 && section[209] == 6;
                material_source->software_wind_layer_depth =
                    depth_section && half_position && section[296] >= 2 && section[204] == 0x1e && section[205] == 13;
                material_source->software_shifted_uv = depth_section && half_position && part_mask.empty() &&
                    section[296] >= 3 && matches_software_stream(2, 0x21, 6, 4, uv);
                material_source->software_shifted_dual_uv = material_source->software_shifted_uv && section[296] >= 4 &&
                    section[212] == 0x22 && section[213] == 6;
                material_source->software_wind_layer_mask_depth = material_source->software_wind_layer_depth &&
                    section[296] >= 4 && section[208] == 0x21 && section[209] == 6 && section[212] == 0x22 &&
                    section[213] == 6;
                material_source->software_plant_depth = depth_section && half_position && section[296] >= 2 &&
                    (section[204] == 0x1f || ((section[296] == 3 || section[296] == 4) && section[204] == 0x1e)) &&
                    (section[296] == 2 || (section[296] == 3 && section[208] == 0x21) ||
                        (section[296] == 4 && section[208] == 6 && section[212] == 0x21));
                material_source->software_skin_surface = material_source->surface && part_mask.empty() &&
                    (half_position || float_position) && section[296] >= 12 && section[236] == 2 &&
                    section[237] == 23 && section[244] == 4 && section[245] == 13 && section[204] == 6 &&
                    section[212] == 0x21;
                material_source->software_eight_surface = material_source->software_skin_surface &&
                    !absent_secondary_skin(section) && section[296] >= 13 && section[240] == 3 && section[248] == 5 &&
                    section[208] == 9 && section[216] == 0x22;
                material_source->software_eight_depth = depth_section && part_mask.empty() &&
                    (half_position || float_position) && section[296] >= 5 && section[204] == 2 && section[208] == 3 &&
                    section[212] == 4 && section[216] == 5;
                material_source->software_skin_depth = depth_section && part_mask.empty() &&
                    (half_position || float_position) && section[296] >= 3 && section[204] == 2 && section[205] == 23 &&
                    section[208] == 4 && section[209] == 13;
                material_source->software_skin_wind_depth = material_source->software_skin_depth && section[296] >= 5 &&
                    little<std::uint16_t>(section, 212) == 0x0d1e && matches_software_stream(4, 6, 8, 8, normal);
                material_source->software_skin_shadow_uv =
                    material_source->software_skin_depth && matches_software_stream(3, 0x21, 6, 4, uv);
                material_source->software_card_float_uv =
                    (material_source->software_skin_depth && matches_software_stream(3, 0x21, 2, 8, uv)) ||
                    (material_source->software_eight_depth && matches_software_stream(5, 0x21, 2, 8, uv));
                material_source->software_arm_mask_uv =
                    material_source->software_eight_depth && matches_software_stream(5, 0x21, 6, 4, uv);
                material_source->software_arm_wind_mask_uv = material_source->software_eight_depth &&
                    little<std::uint16_t>(section, 220) == 0x0d1e && matches_software_stream(6, 6, 8, 8, normal) &&
                    matches_software_stream(7, 0x21, 6, 4, uv);
                const auto mask_uv = material_source->software_eight_depth ? 5u : 3u;
                material_source->software_character_mask_uv =
                    (material_source->software_eight_depth || material_source->software_skin_depth) &&
                    matches_software_stream(mask_uv, 0x21, 6, 4, uv) && section[296] > mask_uv + 1 &&
                    little<std::uint16_t>(section, 204 + mask_uv * 4) == 0x0622;
                // 1ffc32e7 的独立遮罩无权重流，位置后依次是颜色与两组 Half2。
                const bool static_patch = depth_section && part_mask.empty() && half_position && section[296] == 4 &&
                    little<std::uint16_t>(section, 204) == 0x0d1e && matches_software_stream(2, 0x21, 6, 4, uv) &&
                    little<std::uint16_t>(section, 212) == 0x0622;
                material_source->software_patch_depth = static_patch ||
                    ((material_source->software_eight_depth || material_source->software_skin_depth) &&
                        section[296] > mask_uv + 2 && little<std::uint16_t>(section, 200 + mask_uv * 4) == 0x0d1e &&
                        matches_software_stream(mask_uv + 1, 0x21, 6, 4, uv) &&
                        little<std::uint16_t>(section, 208 + mask_uv * 4) == 0x0622);
                material_source->software_character_selector_uv =
                    (material_source->software_eight_depth || material_source->software_skin_depth) &&
                    matches_software_stream(mask_uv, 0x33, 0x0c, 4, material_selector) &&
                    matches_software_stream(mask_uv + 1, 0x21, 6, 4, uv) && section[296] > mask_uv + 2 &&
                    little<std::uint16_t>(section, 208 + mask_uv * 4) == 0x0622;
                material_source->software_atlas_depth = depth_section && part_mask.empty() &&
                    matches_software_stream(1, 6, 8, 8, normal) && matches_software_stream(2, 0x21, 6, 4, uv) &&
                    section[212] == 0x23;
                material_source->software_depth_uv =
                    depth_section && matches_software_stream(part_mask.empty() ? 1 : 2, 0x21, 6, 4, uv);
                material_source->software_dual_depth_uv =
                    material_source->software_depth_uv && section[part_mask.empty() ? 208 : 212] == 0x22;
                material_source->software_part_uv4 =
                    depth_section && !part_mask.empty() && matches_software_stream(3, 0x21, 6, 4, uv);
                material_source->software_static_rotor_depth = depth_section && half_position && part_mask.empty() &&
                    section[296] == 2 && section[204] == 0x1e && section[205] == 13;
                material_source->software_depth_color =
                    depth_section && section[296] >= 3 && section[208] == 0x1e && section[209] == 13;
                material_source->software_vehicle_depth = material_source->software_depth_color &&
                    material_source->software_part_uv4 && section[296] >= 5 && section[216] == 0x22 &&
                    section[217] == 6;
                material_source->software_part_depth =
                    depth_section && !part_mask.empty() && matches_software_stream(1, 2, 22, 4, parts);
                if ((half_position || float_position) && (material_source->surface || depth_section) &&
                    (part_mask.empty() ||
                        (material_source->surface && float_position && matches_software_stream(6, 2, 22, 4, parts)) ||
                        (material_source->software_plant_surface && matches_software_stream(7, 2, 22, 4, parts)) ||
                        matches_software_stream(9, 2, 22, 4, parts) || material_source->software_part_depth)) {
                    bool uses_secondary_weights = false;
                    material_source->stream_inputs = software_streams(section,
                        vertices,
                        starts,
                        part_mask,
                        reference,
                        joint_table,
                        uses_secondary_weights,
                        material_source->conditions.face_weights);
                    material_source->software_padded_depth =
                        material_source->software_eight_depth && (section[318] & 15) <= 4 && !uses_secondary_weights;
                    // 02cbd58e 只取 t10/t12。八权重声明也可为单骨骼面罩保留整套物理流。
                    material_source->software_skin_surface = material_source->software_skin_surface &&
                        (section[240] != 3 || absent_secondary_skin(section) ||
                            (material_source->software_eight_surface && (section[318] & 15) <= 4 &&
                                !uses_secondary_weights));
                    material_source->software_face = material_source->stream_inputs && section[224] == 2 &&
                        section[225] == 23 &&
                        ((section[296] == 12 && section[297] == section[197] + 1) ||
                            (section[296] == 11 && section[297] == section[197]));
                }
                material_source->software_half_position = half_position;
                material_source->software_float_position = float_position;
            }
            ReferenceUse section_use;
            for (std::size_t n = 0; n < count; ++n) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                asset::Vec3 point{position.component(vertices, n, 0),
                    position.component(vertices, n, 1),
                    position.component(vertices, n, 2)};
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
                        inactive_weights ? &(*inactive_weights)[n] : nullptr,
                        mesh.skin ? &*mesh.skin : nullptr)) {
                    return false;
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
                if (uv.stride) {
                    mesh.uv_layers.front().push_back({uv.component(vertices, n, 0), uv.component(vertices, n, 1)});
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

    bool scatter_meshes(
        ContentRead &read, const Body &database, std::vector<ScatterMesh> &meshes, diagnostics::Failure &failure) {
        const View bytes(database.bytes);
        if (database.ref.type_id != scatter_database_type || bytes.size() < 40) {
            return unavailable_content(failure, "Unknown Frostbite scattering database header");
        }
        const auto count = little<std::uint32_t>(bytes, 0);
        if (count > (bytes.size() - 40) / 71) {
            return invalid_content(failure, "Scattering type count exceeds its database");
        }
        std::vector<ScatterMesh> result;
        result.reserve(count);
        std::size_t cursor = 40;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (read.stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto name = bytes.subspan(cursor);
            const auto length = static_cast<std::size_t>(std::ranges::find(name, 0) - name.begin());
            if (!length || length == name.size() || name.size() - length < 70) {
                return invalid_content(failure, "Scattering mesh name or fixed fields exceed the database");
            }
            auto &item = result.emplace_back();
            item.path.assign(reinterpret_cast<const char *>(name.data()), length);
            cursor += length + 1;
            item.guid = hex_bytes(bytes.subspan(cursor, 16));
            item.selector = little<std::uint32_t>(bytes, cursor + 16);
            item.sample_count = little<std::uint32_t>(bytes, cursor + 41);
            if (item.sample_count > (bytes.size() - cursor - 69) / 16) {
                return invalid_content(failure, "Scattering mesh sample table exceeds the database");
            }
            cursor += 69 + std::size_t{item.sample_count} * 16;
            // 27309814 RVA 041CED9D、041CF350..041CF403。N 个 16 字节项后读入行 +0x30，尾部另有 16 字节。
            item.material_offset = little<std::uint64_t>(bytes, cursor - 24);
            item.type_guid = hex_bytes(bytes.subspan(cursor - 16, 16));
            Body asset, mesh;
            Ebx ebx;
            if (!read.typed_body(database.ref, mesh_asset_types, item.guid, asset, failure) ||
                !ebx.parse(asset.bytes, failure)) {
                return false;
            }
            if (ebx.objects.empty() || !ebx.mesh_layout(ebx.object(0)) || hex_bytes(ebx.file_guid) != item.guid) {
                return unavailable_content(
                    failure, "Scattering mesh EBX identity or layout differs from its database entry");
            }
            if (!ebx.resource(ebx.object(0) + 56, item.resource, failure) ||
                !read.body(asset.ref, mesh_set_type, item.resource, mesh, failure)) {
                return false;
            }
            View fields;
            std::uint64_t inline_start;
            if (!mesh_fields(mesh, fields, inline_start, failure)) {
                return false;
            }
            for (std::uint32_t level = 0; level < 6; ++level) {
                const auto relative = little<std::uint64_t>(fields, 48 + 8 * level);
                if (!relative) {
                    continue;
                }
                Lod lod;
                if (!read_lod(fields, relative, lod, failure)) {
                    return false;
                }
                for (std::uint32_t index = 0; index < lod.count; ++index) {
                    const auto base = little<std::uint64_t>(fields, lod.sections + index * section_size + 304);
                    // 27309814 RVA 041C3360..041C338C。零键保持为零，64 位无符号加法自然回绕。
                    const auto key = base ? base + 3 * item.material_offset + 0x873092d876815491ull : 0;
                    item.sections.push_back({level, index, base, key});
                }
            }
        }
        if (cursor != bytes.size()) {
            return unavailable_content(failure, "Scattering database contains unverified trailing fields");
        }
        meshes = std::move(result);
        return true;
    }

    bool apply_part_pose(asset::MeshData &geometry, const MeshSectionSource &section, std::size_t part_slot) {
        const View packed = *section.part_transforms;
        const View streams = section.stream_inputs->source_buffer;
        if ((part_slot != 2 && part_slot != 8 && part_slot != 10) || streams.size() < 4 * part_slot) {
            return false;
        }
        const auto offset = little<std::uint32_t>(streams, 4 * (part_slot - 1));
        if (packed.size() < 4 || !offset || !contains(streams, offset, geometry.positions.size() * 4)) {
            return false;
        }
        const auto count = little<std::uint32_t>(packed, packed.size() - 4);
        if (!count || count > 192 || packed.size() != count * 48 + 4) {
            return false;
        }
        const auto part = [&](std::size_t i) {
            return little<std::uint16_t>(streams, offset + i * 4);
        };
        for (std::size_t i = 0; i < geometry.positions.size(); ++i) {
            if (part(i) >= count) {
                return false;
            }
        }
        std::vector<asset::SceneTransform> poses(count);
        for (std::size_t i = 0; i < count; ++i) {
            for (unsigned row = 0; row < 3; ++row) {
                for (unsigned col = 0; col < 4; ++col) {
                    poses[i][col * 4 + row] =
                        std::bit_cast<float>(little<std::uint32_t>(packed, i * 48 + row * 16 + col * 4));
                }
            }
            poses[i][15] = 1;
        }
        apply_reference_pose(geometry, [&](std::size_t i) -> const auto & {
            return poses[part(i)];
        });
        return true;
    }

    /** @brief 27309814 的模型组 +96 只跟随本地风场组件，核对其端点表与各软件顶点流的关系。 */
    bool wind_branch_sources(ContentRead &content,
        const asset::AssetRef &group,
        const Ebx &ebx,
        std::size_t object,
        const asset::ModelGeometry &geometry,
        std::vector<MeshSectionSource> &sections,
        diagnostics::Failure &failure) {
        if (sections.empty()) {
            return true;
        }
        View members;
        if (!ebx.array(object + 96, 8, members, failure)) {
            return false;
        }
        const auto data = ebx.bytes.first(ebx.data_end);
        std::optional<WindBranchSource> table;
        for (std::size_t i = 0; i < members.size(); i += 8) {
            const auto at = static_cast<std::size_t>(members.data() - data.data()) + i;
            if (!little<std::uint64_t>(members, i) || ebx.registered(ebx.import_offsets, at)) {
                continue;
            }
            std::size_t component;
            if (!ebx.internal(at, component, failure)) {
                return false;
            }
            if (ebx.type(component) != "6ada0d6339b30739771592ffce3e055e" || ebx.signature(component) != "adb5f36a") {
                continue;
            }
            View rows;
            if (!contains(data, component, 176)) {
                return invalid_content(failure, "BF wind component is truncated");
            }
            if (!ebx.array(component + 112, 16, rows, failure)) {
                return false;
            }
            if (rows.empty()) {
                continue;
            }
            if (table || rows.size() % 32 != 16) {
                return true;
            }
            // 27309814 RVA 5ced648..5ced80e 对成对行和尾行均截断尾数，小量连同符号清零。
            std::vector<std::uint16_t> packed(rows.size() / 4);
            for (std::size_t j = 0; j < rows.size(); j += 4) {
                const auto bits = little<std::uint32_t>(rows, j);
                if (!std::isfinite(std::bit_cast<float>(bits))) {
                    return invalid_content(failure, "BF wind branch table contains a non-finite coordinate");
                }
                const auto upper = bits >> 16;
                const auto magnitude = (bits >> 13) & 0x7fffu;
                packed[j / 4] = static_cast<std::uint16_t>(
                    (upper & 0x7fffu) < 0x3800u ? 0u : ((upper & 0x8000u) | (magnitude ^ 0x4000u)));
            }
            std::string digest;
            if (!crypto::sha256(std::as_bytes(std::span(packed)), digest, failure, content.stop())) {
                return false;
            }
            // 3c2c81a..3c2c8a6 和 5d079c1..5d07a61 注册同序字段，5cec6c5..5cec775 写 t0。
            // +148 是整数字，不能把 0xffffffff 作为无效浮点剔除。位置由每个放置单独提供。
            const auto word = [&](std::size_t field) {
                return little<std::uint32_t>(data, component + field);
            };
            const auto reciprocal = [&](std::size_t field) {
                return std::bit_cast<std::uint32_t>(1.0f / std::bit_cast<float>(word(field)));
            };
            const MeshWindParameters wind{{word(80), word(84), word(88)},
                word(148),
                word(168),
                {word(160), word(172), reciprocal(152), word(156)},
                {word(164), word(140), reciprocal(136), word(144)}};
            table.emplace(WindBranchSource{group.asset_id,
                hex_bytes(data.subspan(component + 120, 16)),
                component,
                static_cast<std::size_t>(rows.data() - data.data()),
                rows.size() / 16,
                std::move(digest),
                wind,
                std::move(packed)});
        }
        if (!table) {
            return true;
        }
        for (const auto &mesh : geometry.meshes) {
            auto &section = sections.at(mesh.surface_index);
            if (!section.stream_inputs) {
                continue;
            }
            // fa880689 %185..187、fe8316b5 %144..146。零索引不旋转，255 归一化后得到 256。
            const View streams = section.stream_inputs->source_buffer;
            const std::size_t field = section.surface ? 24 : 8;
            if (!contains(streams, field, 4)) {
                continue;
            }
            const auto offset = little<std::uint32_t>(streams, field);
            if (!offset || !contains(streams, offset, mesh.positions.size() * 4)) {
                continue;
            }
            auto &range = section.wind_branches.emplace(*table);
            for (std::size_t j = 0; j < mesh.positions.size(); ++j) {
                const auto index = streams[offset + j * 4] * 256u / 255u;
                if (index != 0) {
                    ++range.indexed_vertices;
                    range.max_index = std::max(range.max_index, index);
                    if (2 * index >= range.rows) {
                        ++range.outside;
                    }
                }
            }
        }
        return true;
    }

    /** @brief 仅接受由蓝图根直接选定、且文件和导出 GUID 同时指向当前 MeshAsset 的矩阵部件组。 */
    static bool read_wind_blueprint(ContentRead &read,
        const asset::AssetRef &ref,
        const Ebx &mesh,
        const asset::ModelGeometry &geometry,
        std::vector<MeshSectionSource> &sections,
        diagnostics::Failure &failure) {
        Body body;
        Ebx source;
        if (!read.root(ref, body, failure) || !source.parse(body.bytes, failure)) {
            return false;
        }
        if (!source.exported_count || hex_bytes(source.file_guid) != ref.native_key ||
            source.signature(source.object(0)) != "c16469d2" || !mesh.exported_count) {
            return unavailable_content(failure, "Expected a verified BF tree blueprint and an exported MeshAsset");
        }
        std::size_t group;
        if (!source.internal(source.object(0) + 104, group, failure)) {
            return false;
        }
        if (!matrix_part_group(source.type(group), source.signature(group))) {
            return unavailable_content(failure, "BF blueprint does not reference a verified matrix part group");
        }
        View mesh_export;
        if (!source.external(group + 136, mesh_export, failure)) {
            return false;
        }
        if (!std::ranges::equal(mesh_export.first(16), mesh.file_guid) ||
            !std::ranges::equal(mesh_export.last(16), mesh.bytes.subspan(mesh.object(0) - 16, 16))) {
            return unavailable_content(failure, "BF tree blueprint references a different MeshAsset");
        }
        if (!wind_branch_sources(read, ref, source, group, geometry, sections, failure)) {
            return false;
        }
        if (!std::ranges::any_of(sections, [](const auto &section) {
            return section.wind_branches.has_value();
        })) {
            return unavailable_content(failure, "BF tree blueprint lacks a unique wind table for this mesh");
        }
        return true;
    }

    bool eye_surface_offsets(const Ebx &psd,
        std::size_t object,
        View data,
        View mapping,
        const EyeSurfaceWeights &weights,
        std::vector<asset::Vec3> &output,
        diagnostics::Failure &failure) {
        View names;
        if (!psd.array(object + 40, 8, names, failure)) {
            return false;
        }
        const auto count = names.size() / 8;
        if (data.size() < 64 || mapping.size() < 32 || count == 0 || count > 32768 ||
            little<std::uint32_t>(data, 24) != count || little<std::uint32_t>(data, 20) != count * 2 ||
            little<std::uint32_t>(data, 40) != 0x3c23d70a || little<std::uint64_t>(data, 44) != 64 ||
            little<std::uint32_t>(mapping, 4) != 0 || little<std::uint32_t>(mapping, 12) != 32 ||
            mapping.size() != 36 + ((4ull * little<std::uint32_t>(mapping, 0) + 15) & ~15ull) ||
            little<std::uint32_t>(mapping, mapping.size() - 4) != 12) {
            return unavailable_content(failure, "Unverified Frostbite primary PSD or LOD0 mapping header");
        }
        // 1fc2a95b 的索引块按 16 字节对齐，其后是重定位字段 12，不参与顶点寻址。
        mapping = mapping.first(32 + 4ull * little<std::uint32_t>(mapping, 0));
        const auto rows = little<std::uint32_t>(data, 16);
        const auto points = little<std::uint32_t>(data, 12);
        const auto first = little<std::uint64_t>(data, 52);
        if (!points || points > (mapping.size() - 32) / 4 || rows > points || !contains(data, first, 12ull * rows) ||
            first < 64 + 108 * count) {
            return invalid_content(failure, "Invalid Frostbite PSD vertex ranges");
        }
        const auto start = ((first + 12ull * rows + 15) & ~15ull) + 8;
        if (start > data.size() || data.size() - start != little<std::uint32_t>(data, 8)) {
            return invalid_content(failure, "Invalid Frostbite PSD delta size");
        }
        // 只接受两个端点分别为 0、1 的单输入曲线。名称表和曲线输入序号按部件独立核对。
        std::array<bool, eye_pose_names.size()> found{};
        std::vector<float> channels(count * 2);
        for (std::size_t i = 0; i < count; ++i) {
            std::string_view name;
            if (!psd.string(names.data() - psd.bytes.data() + i * 8, name, failure)) {
                return false;
            }
            const auto selected = std::ranges::find(eye_pose_names, name);
            if (selected == eye_pose_names.end()) {
                continue;
            }
            const auto index = static_cast<std::size_t>(selected - eye_pose_names.begin());
            const auto row = data.subspan(64 + i * 108, 108);
            const std::array<std::uint32_t, 27> expected{108,
                2,
                2,
                1,
                1,
                0,
                0,
                0x10001,
                0x3f800000,
                static_cast<std::uint32_t>(i),
                0,
                static_cast<std::uint32_t>(i * 2),
                static_cast<std::uint32_t>(i * 2 + 1),
                0,
                0xbf800000,
                0,
                1,
                0,
                0,
                0x3f800000,
                0x3f800000,
                0xbf800000,
                0,
                1,
                0,
                0x3f800000,
                0};
            for (std::size_t j = 0; j < expected.size(); ++j) {
                // +68、+96 为相同端点记录中的非固定字，+28 仅取两个低位标志。
                if (j == 17 || j == 24) {
                    continue;
                }
                const auto mask = j == 7 ? 0x00ffffffu : 0xffffffffu;
                if (found[index] || (little<std::uint32_t>(row, j * 4) & mask) != expected[j]) {
                    return unavailable_content(failure, "Unverified Frostbite eye PSD curve");
                }
            }
            found[index] = true;
            channels[2 * i + 1] = weights[index];
        }
        if (std::ranges::find(found, false) != found.end()) {
            return unavailable_content(failure, "Incomplete Frostbite eye PSD channels");
        }
        // 3037 的 24aa2ac2，行偏移以 32 位字计，Half3 与通道号占两个字。
        std::vector<asset::Vec3> deltas(points);
        std::vector<bool> seen(points);
        auto cursor = start;
        for (std::size_t i = 0; i < rows; ++i) {
            const auto row = data.subspan(first + i * 12, 12);
            const auto vertex = little<std::uint32_t>(row, 0);
            if (vertex >= points || seen[vertex] || start + 4ull * little<std::uint32_t>(row, 4) != cursor ||
                little<std::uint32_t>(row, 8) != 0xffffffffu || !contains(data, cursor, 4)) {
                return unavailable_content(failure, "Unverified Frostbite PSD vertex mask or offset");
            }
            seen[vertex] = true;
            const auto n = little<std::uint32_t>(data, cursor);
            cursor += 4;
            if (!contains(data, cursor, n * 8ull)) {
                return invalid_content(failure, "Truncated Frostbite PSD delta list");
            }
            auto &sum = deltas[vertex];
            for (std::size_t j = 0; j < n; ++j, cursor += 8) {
                const auto id = little<std::uint16_t>(data, cursor + 6);
                if (id >= channels.size() || !(id & 1)) {
                    return unavailable_content(failure, "Unverified Frostbite PSD output channel");
                }
                if (channels[id] != 0.f) {
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        sum[axis] += model::half_float(little<std::uint16_t>(data, cursor + 2 * axis)) * channels[id];
                    }
                }
            }
            for (auto &component : sum) {
                component *= 0.01f;
                if (!std::isfinite(component)) {
                    return invalid_content(failure, "Non-finite Frostbite PSD displacement");
                }
            }
        }
        if (cursor != data.size()) {
            return invalid_content(failure, "Unexpected Frostbite PSD delta tail");
        }
        std::vector<asset::Vec3> expanded;
        expanded.reserve((mapping.size() - 32) / 4);
        for (std::size_t i = 32; i < mapping.size(); i += 4) {
            const auto index = little<std::uint32_t>(mapping, i);
            if (index >= points) {
                return invalid_content(failure, "Invalid Frostbite PSD point mapping");
            }
            expanded.push_back(deltas[index]);
        }
        output = std::move(expanded);
        return true;
    }

    /** @brief 从高清网格的 GPU 计算图读取当前 LOD 邻接资源。跨缝关系由原始记录指定，不能按变形后的位置重建。 */
    static bool face_neighbors(ContentRead &read,
        const Body &asset,
        std::uint32_t lod,
        const asset::MeshData &mesh,
        MeshSectionSource &section,
        diagnostics::Failure &failure) {
        Ebx source;
        if (!source.parse(asset.bytes, failure)) {
            return false;
        }
        if (!source.exported_count || source.signature(source.object(0)) != "2f99af0c" ||
            !source.registered(source.import_offsets, source.object(0) + 40)) {
            return true;
        }
        const auto imported =
            [&](const Body &owner, const Ebx &ebx, std::size_t at, Body &body, Ebx &target, std::size_t &object) {
            View ids;
            return ebx.external(at, ids, failure) &&
                read.body(owner.ref, {}, hex_bytes(ids.first(16)), body, failure) &&
                target.parse(body.bytes, failure) && target.export_object(ids.last(16), object, failure);
        };
        Ebx graph, node;
        Body graph_body, node_body;
        std::size_t root, op;
        if (!imported(asset, source, source.object(0) + 40, graph_body, graph, root)) {
            return false;
        }
        if (graph.signature(root) != "45f5f9da" || graph.type(root) != "22f7ac6ff0a330a1bccdaccc45cdc0ca") {
            return true;
        }
        View operators;
        if (!graph.array(root + 40, 8, operators, failure)) {
            return false;
        }
        if (operators.size() != 4 * 8) {
            return true;
        }
        if (!imported(graph_body, graph, operators.data() - graph.bytes.data() + 24, node_body, node, op)) {
            return false;
        }
        if (node.signature(op) != "31fbc5ed" || node.type(op) != "68dfbd4683805d32da429fe072ed472b") {
            return true;
        }
        View groups, resources;
        if (!node.array(op + 40, 32, groups, failure)) {
            return false;
        }
        // 单个 geo_head 组内再按 LOD 索引资源编号。只接受已与 3037 配对的组字段排列。
        if (groups.size() != 32 || little<std::uint32_t>(groups, 8) != 3 ||
            little<std::uint32_t>(groups, 12) != 0x5b1c625fu || little<std::uint32_t>(groups, 24) != 1) {
            return unavailable_content(failure, "Unverified Frostbite face adjacency group");
        }
        if (!node.array(groups.data() - node.bytes.data(), 8, resources, failure)) {
            return false;
        }
        if (lod >= resources.size() / 8) {
            return true;
        }
        std::string key;
        Body adjacency;
        if (!node.resource(resources.data() - node.bytes.data() + 8 * lod, key, failure) ||
            !read.body(node_body.ref, "native:frostbite:res:456ce4e6", key, adjacency, failure)) {
            return false;
        }
        const View data = adjacency.bytes;
        const auto count = mesh.positions.size();
        const auto length = count * 36;
        if (count > 65536 || data.size() != ((16 + length + 15) & ~15ull) + 4 ||
            little<std::uint32_t>(data, 0) != (0x80000000u | count) || little<std::uint32_t>(data, 4) != 16 ||
            little<std::uint32_t>(data, data.size() - 4) != 4 || !section.stream_inputs) {
            return unavailable_content(failure, "Unverified Frostbite face adjacency header or vertex count");
        }
        const auto rows = data.subspan(16, length);
        for (std::size_t i = 0; i < count; ++i) {
            const auto row = rows.subspan(i * 36, 36);
            const auto n = little<std::uint16_t>(row, 0);
            if (!n || n > 15) {
                return unavailable_content(failure, "Unverified Frostbite multi-section face adjacency");
            }
            for (std::size_t j = 1; j <= n; ++j) {
                if (little<std::uint16_t>(row, j * 2) >= mesh.triangles.size()) {
                    return invalid_content(failure, "Frostbite face adjacency triangle exceeds its section");
                }
            }
        }
        // 高清脸只用前十二槽。第十五槽记录邻接表的字节地址，保留末尾骨骼表及动画链接的相对布局。
        auto inputs = *section.stream_inputs;
        auto &bytes = inputs.source_buffer;
        if (bytes.size() < 64 || bytes.size() > UINT32_MAX - length || little<std::uint32_t>(bytes, 56) != 0) {
            return invalid_content(failure, "Invalid Frostbite face stream header");
        }
        for (std::size_t i = 0; i < 64; i += 4) {
            auto value = little<std::uint32_t>(bytes, i);
            if (i == 56) {
                value = 64;
            } else if (value) {
                value += static_cast<std::uint32_t>(length);
            }
            std::memcpy(bytes.data() + i, &value, 4);
        }
        bytes.insert(bytes.begin() + 64, rows.begin(), rows.end());
        section.stream_inputs = material::retain_vertex_inputs(std::move(inputs));
        return true;
    }

    const MeshSectionSource *depth_surface_peer(
        const MeshSectionSource &source, std::span<const MeshSectionSource> sections) {
        if (!source.depth || source.surface || source.shadow) {
            return nullptr;
        }
        const MeshSectionSource *match = nullptr;
        for (const auto &peer : sections) {
            if (!peer.surface || peer.original_material != source.original_material) {
                continue;
            }
            if (match || !peer.category_one || peer.depth || peer.shadow ||
                peer.additive_variation != source.additive_variation) {
                return nullptr;
            }
            match = &peer;
        }
        return match;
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
        const ClothReference *cloth,
        const Body *mesh_asset) {
        const View bytes(body.bytes);
        View fields;
        std::uint64_t inline_start;
        if (!mesh_fields(body, fields, inline_start, failure)) {
            return false;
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
        std::uint16_t part_count = 0;
        View part_bounds;
        std::shared_ptr<const std::vector<std::uint8_t>> part_transforms;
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
            if (section_sources && read_material_vertices) {
                // 27309814 RVA 5fd71ba..5fd7293。空指针选 87e0d90..87e0dcf 的单位轴和零平移。
                // 非空表按原始四列转成三行，异常数值不能改走空表分支。
                auto packed = std::make_shared<std::vector<std::uint8_t>>(48ull * part_count + 4);
                bool valid = true;
                for (std::size_t part = 0; part < part_count; ++part) {
                    for (std::size_t row = 0; row < 3; ++row) {
                        for (std::size_t column = 0; column < 4; ++column) {
                            const auto value = transforms_at
                                ? std::bit_cast<float>(little<std::uint32_t>(
                                      fields, pointer_base + transforms_at + 64 * part + 16 * column + 4 * row))
                                : (row == column ? 1.0f : 0.0f);
                            valid = valid && std::isfinite(value);
                            std::memcpy(packed->data() + 48 * part + 16 * row + 4 * column, &value, 4);
                        }
                    }
                }
                if (valid) {
                    const std::uint32_t count = part_count;
                    std::memcpy(packed->data() + 48 * part_count, &count, 4);
                    part_transforms = std::move(packed);
                }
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
                    section_materials(fields, lod, source_sections);
                    for (auto &source : source_sections) {
                        source.conditions.lod_index = std::bit_cast<std::array<std::uint8_t, 4>>(std::uint32_t{level});
                    }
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
                    if (part_transforms && !part_mask.empty()) {
                        source_sections[n].part_transforms = part_transforms;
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
                    if (mesh_asset && section_sources && read_material_vertices && source_sections[n].software_face &&
                        source_sections[n].conditions.face_weights == 8 &&
                        !face_neighbors(read, *mesh_asset, level, mesh, source_sections[n], failure)) {
                        return false;
                    }
                    if (cloth && source_sections[n].surface) {
                        const auto matrices =
                            std::span{cloth->first_lod}.subspan(wrapped_offset, mesh.positions.size());
                        apply_reference_pose(mesh, [matrices](std::size_t i) -> const auto & {
                            return matrices[i];
                        });
                        wrapped_offset += matrices.size();
                    }
                    result.meshes.push_back(std::move(mesh));
                }
            }
        }
        if (requested >= result.lods.size() || result.lods[requested].unavailable_reason) {
            return unavailable_content(failure, "MeshSet does not declare the requested LOD");
        }
        if (reference && reference->animation_skeleton) {
            if (!skin || !reference_use.bound || reference_use.unresolved) {
                return unavailable_content(failure, "BF selected skeleton does not cover every weighted primary joint");
            }
            result.skeleton = *reference->animation_skeleton;
            result.skeleton_diagnostic.reset();
        } else if (cloth) {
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

    /// @brief 将发射器的原生 32 位字段按小端顺序写入所属模型的预览载荷。
    static void append_emitter_words(Bytes &clock, std::span<const std::uint32_t> words) {
        for (const auto word : words) {
            for (unsigned shift = 0; shift < 32; shift += 8) {
                clock.push_back(static_cast<std::uint8_t>(word >> shift));
            }
        }
    }

    /** @brief 保留独立预览的实体局部变换与调速字段。以内部对象身份核对修饰器，曲线保留参数导出键。
     * @note 27309814 RVA 038EB050 按运行类型分派。当前仅验证每个成员零或一个修饰器。
     */
    static bool emitter_modifier(const Ebx &effect,
        std::size_t entity,
        const Ebx &owner,
        View modifiers,
        Bytes &clock,
        std::string &text,
        diagnostics::Failure &failure) {
        asset::SceneTransform local;
        if (!transform(effect.bytes.first(effect.data_end), entity + 32, local, failure)) {
            return false;
        }
        // 038EAB15..038EABC2 将实例四列转为属性记录的三个 float4 行，平移占各行 w。
        std::array<std::uint32_t, 27> header{};
        for (std::size_t row = 0; row < 3; ++row) {
            for (std::size_t column = 0; column < 4; ++column) {
                header[4 * row + column] = std::bit_cast<std::uint32_t>(local[column * 4 + row]);
            }
        }
        text = "null";
        if (!modifiers.empty()) {
            std::size_t target = 0;
            if (!owner.internal(static_cast<std::size_t>(modifiers.data() - owner.bytes.data()), target, failure)) {
                return false;
            }
            const auto data = owner.bytes.first(owner.data_end);
            const auto type = owner.type(target);
            const auto signature = owner.signature(target);
            std::string parameter;
            View fields;
            if (type == "5b1209afc3369b75892c2eb27e5f60b7" && signature == "d38632a3") {
                if (!contains(data, target, 28)) {
                    return invalid_content(failure, "Truncated BF distance modifier");
                }
                header[12] = 1;
                fields = data.subspan(target + 24, 4);
            } else if (type == "d67468525e58162e93d0c38177ff53b2" && signature == "e5267ceb") {
                if (!contains(data, target, 36)) {
                    return invalid_content(failure, "Truncated BF random modifier");
                }
                header[12] = 2;
                fields = data.subspan(target + 24, 12);
            } else if ((type == "f38e15ece9f862ab962e1a70246fcdfa" && signature == "39eed62c") ||
                (type == "ed5360a73c40a33192439c1ffd6742f7" && signature == "39338cdb")) {
                if (!contains(data, target, 40)) {
                    return invalid_content(failure, "Truncated BF curve modifier");
                }
                const bool external_parameter = signature == "39eed62c";
                if (external_parameter) {
                    View key;
                    if (!owner.external(target + 32, key, failure)) {
                        return false;
                    }
                    parameter = hex_bytes(key);
                    // 038EB375 初始化为 1。038EBAE4 无曲线时直接使用参数。
                    header[12] = little<std::uint64_t>(data, target + 24) ? 3u : 6u;
                } else {
                    // 038EBB94..038EBBF5，0 取剩余比例，1 取已用比例。
                    const auto mode = little<std::uint32_t>(data, target + 32);
                    if (mode > 1 || !little<std::uint64_t>(data, target + 24)) {
                        return unavailable_content(failure, "Unsupported BF time modifier input");
                    }
                    header[12] = 4 + mode;
                }
                if (header[12] != 6) {
                    std::size_t curve = 0;
                    if (!owner.internal(target + 24, curve, failure)) {
                        return false;
                    }
                    if (owner.type(curve) != "68f1260edfa24ed7807b19103d97b179" ||
                        owner.signature(curve) != "c514ee7c") {
                        return unavailable_content(failure, "Unsupported BF rate curve type");
                    }
                    if (!owner.array(curve + 24, 28, fields, failure)) {
                        return false;
                    }
                    if (fields.size() != 56 || little<std::uint32_t>(fields, 4) != 0 ||
                        little<std::uint32_t>(fields, 32) != 0) {
                        return unavailable_content(failure, "Unsupported BF rate curve interpolation");
                    }
                }
            } else {
                return unavailable_content(failure, "Unsupported BF emitter modifier layout");
            }
            for (std::size_t i = 0; i < fields.size() / 4; ++i) {
                header[i + 13] = little<std::uint32_t>(fields, i * 4);
            }
            text = std::format(
                R"({{"object_at":{},"type":"{}","signature":"{}","fields":"{}","parameter_file_export":"{}"}})",
                target,
                type,
                signature,
                hex_bytes(fields),
                parameter);
        }
        append_emitter_words(clock, header);
        return true;
    }

    bool emitter_timing(const Ebx &graph,
        std::size_t object,
        const Ebx &effect,
        std::size_t entity,
        EmitterTiming &timing,
        diagnostics::Failure &failure) {
        auto &settings = timing.settings;
        if (!contains(graph.bytes.first(graph.data_end), object, 496)) {
            return invalid_content(failure, "Truncated BF emitter timing fields");
        }
        if (!graph.internal(object + 280, settings, failure)) {
            return false;
        }
        const auto data = graph.bytes.first(graph.data_end);
        const auto source = effect.bytes.first(effect.data_end);
        if (!contains(data, settings, 44) || !contains(source, entity, 372)) {
            return invalid_content(failure, "Truncated BF emitter allocation settings");
        }
        const auto mode = little<std::uint32_t>(data, settings + 40);
        const bool grouped = mode == 0 && graph.type(settings) == "eafc5c3a88c00814822be91cd9a511d8" &&
            graph.signature(settings) == "1fc1cb1d";
        const bool burst = mode == 1 && graph.type(settings) == "f2a3ea92d543894156a99dd1f3b7702e" &&
            graph.signature(settings) == "5459c705";
        if (!grouped && !burst) {
            return unavailable_content(failure, "Unsupported BF emitter allocation mode");
        }
        timing.mode = mode;
        const auto scalar = [](View bytes, std::size_t at) {
            return std::bit_cast<float>(little<std::uint32_t>(bytes, at));
        };
        // 038EC1CA..038EC208 原样保存有符号持续时间；038EACBC 写入 t4 +196。
        for (std::size_t i = 0; i < timing.duration.size(); ++i) {
            const auto lifetime =
                source[entity + 369] ? scalar(source, entity + 344 + i * 4) : scalar(data, object + 448 + i * 4);
            const auto duration =
                source[entity + 371] ? scalar(source, entity + 328 + i * 4) : scalar(data, object + 480 + i * 4);
            if (!std::isfinite(lifetime) || !std::isfinite(duration) || lifetime < 0 || (burst && duration < 0)) {
                return invalid_content(failure, "Invalid BF emitter lifetime or duration");
            }
            timing.duration[i] = duration;
            timing.lifetime[i] = lifetime;
        }
        return true;
    }

    /** @brief 按原生设置和效果实体覆盖计算各档粒子存储需求。
     * @note RVA 039BF0F0、039BF496..039BF629。容量与存活数分离，外部分配地址由运行时决定。
     */
    static bool emitter_allocation(const Ebx &graph,
        std::size_t object,
        const Ebx &effect,
        std::size_t entity,
        std::uint32_t &stride,
        std::uint32_t member,
        Bytes &clock,
        std::string &text,
        diagnostics::Failure &failure) {
        EmitterTiming timing;
        if (!emitter_timing(graph, object, effect, entity, timing, failure)) {
            return false;
        }
        const auto settings = timing.settings;
        const auto mode = timing.mode;
        const bool grouped = mode == 0;
        const auto data = graph.bytes.first(graph.data_end);
        const auto source = effect.bytes.first(effect.data_end);
        if (!contains(data, object, 601)) {
            return invalid_content(failure, "Truncated BF emitter graph allocation fields");
        }
        // 039C8361 和 039C9970 的非哨兵分支需要另一张运行时表。
        if (little<std::uint32_t>(data, object + 552) != 0xffffffffu) {
            return unavailable_content(failure, "BF emitter requires an external dispatch table");
        }
        stride = little<std::uint32_t>(data, object + 520);
        if (!stride || stride % 4) {
            return invalid_content(failure, "BF emitter particle stride is not a positive word multiple");
        }
        if (data[object + 600]) {
            return unavailable_content(failure, "BF emitter capacity requires a runtime multiplier");
        }
        if (grouped && !contains(data, settings, 120)) {
            return invalid_content(failure, "Truncated BF grouped emitter initial counts");
        }
        // 038EC181..038EC316。实体 +208 的覆盖组和图内设置使用同一档位。
        const auto scalar = [](View bytes, std::size_t at) {
            return std::bit_cast<float>(little<std::uint32_t>(bytes, at));
        };
        const auto warm = scalar(data, object + 508);
        if (!std::isfinite(warm) || warm < 0) {
            return invalid_content(failure, "Invalid BF emitter pre-roll");
        }
        View modifiers;
        if (grouped) {
            const bool local = source[entity + 363] != 0;
            if (!(local ? effect : graph).array(local ? entity + 240 : settings + 48, 8, modifiers, failure)) {
                return false;
            }
        }
        // 038EB0D6、038EB265 跳过空槽，索引表仅包含非空对象。
        View selected;
        for (std::size_t at = 0; at < modifiers.size(); at += 8) {
            if (!little<std::uint64_t>(modifiers, at)) {
                continue;
            }
            if (!selected.empty()) {
                return unavailable_content(failure, "Unsupported BF emitter modifier sequence");
            }
            selected = modifiers.subspan(at, 8);
        }
        modifiers = selected;
        const auto transform_at = clock.size();
        std::string modifier;
        if (!emitter_modifier(
                effect, entity, source[entity + 363] ? effect : graph, modifiers, clock, modifier, failure)) {
            return false;
        }
        const bool limit_override = source[entity + 367] != 0;
        const bool initial_override = grouped && source[entity + 370] != 0;
        std::string profiles;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto lifetime = timing.lifetime[i];
            const auto duration = timing.duration[i];
            const auto graph_limit = little<std::uint32_t>(data, settings + 24 + i * 4);
            const auto raw = limit_override ? little<std::uint32_t>(source, entity + 312 + i * 4) : graph_limit;
            const auto limit = std::clamp(raw, 1u, 0x100000u);
            auto capacity = limit;
            std::string group;
            // 每档 16 个小端字，浮点值保持位型。只发布来源配置，运行状态归视图。
            std::array<std::uint32_t, 16> record{member,
                mode,
                limit,
                0,
                0,
                0,
                std::bit_cast<std::uint32_t>(duration),
                std::bit_cast<std::uint32_t>(lifetime),
                0,
                0,
                0,
                static_cast<std::uint32_t>(modifiers.size() / 8),
                std::bit_cast<std::uint32_t>(warm),
                little<std::uint32_t>(data, object + 556),
                stride,
                little<std::uint32_t>(data, object + 544)};
            if (grouped) {
                const auto initial = initial_override ? little<std::uint32_t>(source, entity + 296 + i * 4)
                                                      : little<std::uint32_t>(data, settings + 72 + i * 4);
                const auto width = std::clamp(limit / 8, 1u, 64u);
                const auto count = (limit + width - 1) / width;
                capacity = width * count;
                const auto rate =
                    source[entity + 362] ? scalar(source, entity + 264 + i * 4) : scalar(data, settings + 56 + i * 4);
                const auto low = scalar(data, settings + 88 + i * 4);
                const auto high = scalar(data, settings + 104 + i * 4);
                if (!std::isfinite(rate) || !std::isfinite(low) || !std::isfinite(high) || low > high) {
                    return invalid_content(failure, "Invalid BF emitter rate bounds");
                }
                record[4] = width;
                record[5] = initial;
                record[8] = std::bit_cast<std::uint32_t>(rate);
                record[9] = std::bit_cast<std::uint32_t>(low);
                record[10] = std::bit_cast<std::uint32_t>(high);
                group = std::format(
                    R"(,"group_width":{},"group_count":{},"initial_accumulator":{},"base_rate":{},"min_rate":{},"max_rate":{},"rate_modifiers":{})",
                    width,
                    count,
                    static_cast<float>(initial),
                    rate,
                    low,
                    high,
                    modifiers.size() / 8);
            }
            record[3] = capacity;
            append_emitter_words(clock, record);
            const auto bytes = std::uint64_t{capacity} * stride;
            if (bytes > 0xffffffffull) {
                return invalid_content(failure, "BF particle allocation exceeds the native byte range");
            }
            if (i) {
                profiles += ',';
            }
            profiles += std::format(
                R"({{"graph_limit":{},"requested":{},"limit":{},"capacity":{},"particle_bytes":{},"duration":{},"lifetime":{}{}}})",
                graph_limit,
                raw,
                limit,
                capacity,
                bytes,
                duration,
                lifetime,
                group);
        }
        text = std::format(
            R"({{"settings_at":{},"mode":{},"limit_override":{},"initial_override":{},"local_rows":"{}","modifier":{},"profiles":[{}]}})",
            settings,
            mode,
            limit_override,
            initial_override,
            hex_bytes(View(clock).subspan(transform_at, 48)),
            modifier,
            profiles);
        return true;
    }

    // 04FB3FA0 按类型跳转。RSQRTPS 后执行两轮修正，二维路径没有零长度掩码。
    static std::array<std::uint8_t, 16> emitter_value(View row, std::uint32_t type, bool normalize) {
        std::array<std::uint8_t, 16> result{};
        if (type >= 4) {
            std::memcpy(result.data(), row.data() + 36, 4);
            return result;
        }
        std::memcpy(result.data(), row.data(), 16);
        if (!type || !normalize) {
            return result;
        }
        __m128 value;
        std::memcpy(&value, result.data(), 16);
        const auto squares = _mm_mul_ps(value, value);
        auto sum = _mm_add_ps(_mm_shuffle_ps(squares, squares, 0xb1), squares);
        if (type == 2) {
            sum = _mm_add_ps(sum, _mm_shuffle_ps(squares, squares, 0xaa));
        } else if (type == 3) {
            sum = _mm_add_ps(_mm_shuffle_ps(sum, sum, 0x4e), sum);
        }
        sum = _mm_shuffle_ps(sum, sum, 0);
        const auto half = _mm_set1_ps(0.5f);
        const auto scale = _mm_mul_ps(half, sum);
        auto inv = _mm_rsqrt_ps(sum);
        for (int step = 0; step < 2; ++step) {
            const auto error = _mm_sub_ps(half, _mm_mul_ps(_mm_mul_ps(inv, inv), scale));
            inv = _mm_add_ps(_mm_mul_ps(error, inv), inv);
        }
        auto unit = _mm_mul_ps(value, inv);
        if (type != 1) {
            unit = _mm_andnot_ps(_mm_cmpeq_ps(sum, _mm_setzero_ps()), unit);
        }
        if (type == 1) {
            // 04FB3FFB 清空返回值高两字，04FB4051..4055 只写 xy。
            std::fill(result.begin() + 8, result.end(), 0);
        }
        std::memcpy(result.data(), &unit, type == 1 ? 8 : 16);
        return result;
    }

    bool emitter_parameters(const Ebx &effect,
        std::size_t entity,
        const Ebx &graph,
        std::size_t object,
        EmitterParameters &out,
        diagnostics::Failure &failure,
        std::string *initial,
        std::string *bindings) {
        out = {};
        View parameters;
        if (!graph.array(object + 312, 64, parameters, failure)) {
            return false;
        }
        out.count = parameters.size() / 64;
        constexpr std::array<std::size_t, 6> widths{4, 8, 12, 16, 4, 4};
        constexpr std::size_t parameter_base = 416;
        constexpr std::size_t vector_base = 1440;
        const auto data = graph.bytes.first(graph.data_end);
        View overrides;
        if (!effect.array(entity + 512, 64, overrides, failure)) {
            return false;
        }
        std::map<std::uint32_t, View> destinations;
        auto &packed = out.packed;
        for (std::size_t at = 0; at < parameters.size(); at += 64) {
            const auto row = parameters.subspan(at, 64);
            const auto type = little<std::uint32_t>(row, 44);
            const auto word = little<std::uint32_t>(row, 40);
            if (type >= widths.size() || word != packed.size() / 4 ||
                widths[type] > vector_base - parameter_base - packed.size()) {
                return invalid_content(failure, "BF emitter parameter type or packed extent is invalid");
            }
            if (type >= 1 && type <= 3 && row[48]) {
                ++out.normalized;
            }
            // 0388D83B..0388D854 从头扫描，重复键仅匹配首个图参数。
            destinations.try_emplace(little<std::uint32_t>(row, 32), row);
            const auto storage = emitter_value(row, type, row[48]);
            const auto value = View(storage).first(widths[type]);
            packed.insert(packed.end(), value.begin(), value.end());
        }
        if (initial) {
            *initial = hex_bytes(packed);
        }
        if (bindings) {
            bindings->clear();
        }
        // 0388D7E0 先写图默认值，再按实体数组顺序覆盖。图决定目标字偏移和复制宽度。
        for (std::size_t at = 0; at < overrides.size(); at += 64) {
            const auto row = overrides.subspan(at, 64);
            const auto key = little<std::uint32_t>(row, 32);
            const auto pos = static_cast<std::size_t>(row.data() - effect.bytes.data());
            const auto match = destinations.find(key);
            if (bindings) {
                if (!bindings->empty()) {
                    *bindings += ',';
                }
                *bindings += std::format(R"({{"key":"{:08x}","entity_at":{})", key, pos);
            }
            if (match == destinations.end()) {
                ++out.unmatched;
                if (bindings) {
                    *bindings += "}";
                }
                continue;
            }
            const auto dest = match->second;
            const auto type = little<std::uint32_t>(row, 44);
            if (type >= widths.size()) {
                return unavailable_content(failure, "Unsupported BF emitter override type");
            }
            // 0388D870..0388D89B 按实体类型取得 16 字节临时值，按图类型复制目标宽度。
            // 04FB4066 的标量路径保留原始四字，04FB41AE 的整型路径只保留 +36，余字为零。
            const auto target_type = little<std::uint32_t>(dest, 44);
            if (type != target_type) {
                ++out.cross_type;
            }
            const auto offset = std::size_t{little<std::uint32_t>(dest, 40)} * 4;
            const auto storage = emitter_value(row, type, dest[48]);
            const auto value = View(storage).first(widths[target_type]);
            std::ranges::copy(value, packed.begin() + offset);
            ++out.matched;
            if (bindings) {
                if (type != target_type) {
                    *bindings += std::format(R"(,"target_type":{})", target_type);
                }
                *bindings += std::format(R"(,"graph_at":{},"byte_offset":{},"type":{},"value":"{}"}})",
                    static_cast<std::size_t>(dest.data() - data.data()),
                    parameter_base + offset,
                    type,
                    hex_bytes(value));
            }
        }
        return true;
    }

    static void append_emitter_parameters(Bytes &clock, const Bytes &packed) {
        // 生成和模拟共用 t4 的参数区。尾部仅用于定长寻址，不作为有效参数。
        const std::array extent{static_cast<std::uint32_t>(packed.size())};
        append_emitter_words(clock, extent);
        clock.insert(clock.end(), packed.begin(), packed.end());
        clock.resize(clock.size() + 1024 - packed.size());
    }

    bool world_emitter_clock(const Ebx &graph,
        std::size_t object,
        const Ebx &effect,
        std::size_t entity,
        std::uint32_t member,
        const EmitterParameters &params,
        const std::pair<std::string, std::string> &programs,
        Bytes &clock,
        diagnostics::Failure &failure) {
        std::uint32_t stride = 0;
        std::string allocation;
        if (!emitter_allocation(graph, object, effect, entity, stride, member, clock, allocation, failure)) {
            return false;
        }
        append_emitter_parameters(clock, params.packed);
        for (const auto *digest : {&programs.first, &programs.second}) {
            if (digest->size() != 64) {
                return invalid_content(failure, "Invalid BF world emitter program digest");
            }
            clock.insert(clock.end(), digest->begin(), digest->end());
        }
        return true;
    }

    /** @brief 按图的字偏移组装发射器属性初值，保留动态向量的来源身份和顺序。
     * @note 27309814 RVA 0388DA70、04FB3FA0、038EAAC0。只覆盖实际复制的参数区，
     * 不填充每帧分配的粒子地址、计数、变换或外部向量。
     */
    static bool emitter_properties(ContentRead &read,
        const Ebx &effect,
        std::size_t entity,
        const asset::AssetRef &owner,
        const Ebx &graph,
        std::size_t object,
        std::uint32_t member,
        Bytes &clock,
        std::string &text,
        diagnostics::Failure &failure) {
        constexpr std::size_t parameter_base = 416;
        constexpr std::size_t vector_base = 1440;
        const auto data = graph.bytes.first(graph.data_end);
        std::uint32_t stride = 0;
        std::string allocation;
        if (!emitter_allocation(graph, object, effect, entity, stride, member, clock, allocation, failure)) {
            return false;
        }
        View vectors;
        if (!graph.array(object + 264, 8, vectors, failure)) {
            return false;
        }
        if (vectors.size() / 8 > 8) {
            return invalid_content(failure, "BF emitter vector bindings exceed the property record");
        }
        EmitterParameters params;
        std::string initial, bindings;
        if (!emitter_parameters(effect, entity, graph, object, params, failure, &initial, &bindings)) {
            return false;
        }
        const auto &packed = params.packed;
        std::string slots;
        for (std::size_t at = 0; at < vectors.size(); at += 8) {
            const auto field = static_cast<std::size_t>(vectors.data() - data.data()) + at;
            if (at) {
                slots += ',';
            }
            const auto offset = vector_base + at / 8 * 16;
            const Ebx *source = &graph;
            Body fragment;
            Ebx external;
            std::size_t target = 0;
            std::string parameter_export;
            if (graph.registered(graph.import_offsets, field)) {
                View id;
                if (!graph.external(field, id, failure) ||
                    !read.body(owner,
                        "native:frostbite:ebx:55a224d5578da0e6dfd8f6278c69ec81",
                        hex_bytes(id.first(16)),
                        fragment,
                        failure) ||
                    !external.parse(fragment.bytes, failure) || !external.export_object(id.last(16), target, failure)) {
                    return false;
                }
                if (!std::ranges::equal(external.file_guid, id.first(16))) {
                    return invalid_content(failure, "BF effect parameter fragment identity mismatch");
                }
                parameter_export = hex_bytes(id);
                source = &external;
            } else if (!graph.internal(field, target, failure)) {
                return false;
            }
            if (source->type(target) != "2f1f232b17656f89022d17087a4e6695" || source->signature(target) != "b52d136c") {
                return unavailable_content(failure, "Unsupported BF effect parameter layout");
            }
            std::string_view name;
            if (!source->string(target + 24, name, failure)) {
                return false;
            }
            slots += std::format(
                R"({{"byte_offset":{},"file_export":"{}","object_at":{},)", offset, parameter_export, target);
            if (std::ranges::all_of(name, [](unsigned char c) {
                return c >= 32 && c < 127 && c != '"' && c != '\\';
            })) {
                slots += std::format(R"("name":"{}"}})", name);
            } else {
                slots += std::format(R"("name_hex":"{}"}})",
                    hex_bytes(View(reinterpret_cast<const std::uint8_t *>(name.data()), name.size())));
            }
        }
        append_emitter_parameters(clock, packed);
        text = std::format(
            R"({{"particle_stride":{},"allocation":{},"record_bytes":1632,"parameter_offset":{},"parameter_count":{},"initial_bytes":"{}","entity_parameters":[{}],"effective_bytes":"{}","vector_slots":[{}]}})",
            stride,
            allocation,
            parameter_base,
            params.count,
            initial,
            bindings,
            hex_bytes(packed),
            slots);
        return true;
    }

    /** @brief 各成员的噪声与形状图独立编址，相同图像在文档中共享只读字节。 */
    struct EmitterTextures {
        Bytes data;
        std::map<std::string, std::uint32_t> offsets;
    };

    /** @brief 核对发射器图的阶段纹理表，按实体参数键替换图引用，记录实际程序使用的图像。
     * @note 038EDC30 按模拟、生成分表。0388DBF0 取 24 字节图项，0388D949 比较 32 字节实体项的键。
     */
    static bool emitter_images(ContentRead &read,
        const asset::AssetRef &effect,
        const Ebx &source,
        std::size_t entity,
        const asset::AssetRef &graph_ref,
        const Ebx &graph,
        std::size_t object,
        const EmitterProgram &stage,
        bool spawn,
        EmitterTextures &textures,
        std::string &shared_shape,
        std::array<std::uint32_t, 5> &binding,
        std::string &images,
        diagnostics::Failure &failure) {
        View declarations, overrides;
        if (!graph.array(object + (spawn ? 200 : 216), 24, declarations, failure) ||
            !source.array(entity + 544, 32, overrides, failure)) {
            return false;
        }
        for (std::size_t at = 0; at < declarations.size(); at += 24) {
            const auto field = static_cast<std::size_t>(declarations.data() - graph.bytes.data()) + at;
            const auto key = little<std::uint32_t>(declarations, at + 8);
            const auto slot = declarations[at + 16];
            const bool active = stage.srvs.contains(slot);
            View declared;
            if (graph.registered(graph.import_offsets, field) && !graph.external(field, declared, failure)) {
                return false;
            }
            std::optional<std::size_t> replacement;
            for (std::size_t row = 0; row < overrides.size(); row += 32) {
                if (little<std::uint32_t>(overrides, row + 16) == key) {
                    replacement = static_cast<std::size_t>(overrides.data() - source.bytes.data()) + row;
                }
            }
            if (!images.empty()) {
                images += ',';
            }
            images += std::format(R"({{"key":"{:08x}","srv":{},"active":{},"graph_at":{},"graph_file_export":"{}")",
                key,
                slot,
                active,
                field,
                hex_bytes(declared));
            if (!active) {
                images += '}';
                continue;
            }
            View selected = declared;
            if (replacement) {
                if (source.bytes[*replacement + 20]) {
                    return unavailable_content(failure, "BF emitter texture requires a runtime handle");
                }
                if (!source.external(*replacement, selected, failure)) {
                    return false;
                }
                images += std::format(R"(,"entity_at":{})", *replacement);
            }
            if (selected.empty()) {
                return unavailable_content(failure, "BF emitter texture has no external source");
            }
            // EBX 导入为文件在前，纹理解析接口采用实例在前的编译参数顺序。
            std::array<std::uint8_t, 32> ids{};
            std::ranges::copy(selected.last(16), ids.begin());
            std::ranges::copy(selected.first(16), ids.begin() + 16);
            Body texture;
            asset::ImageReadOptions options;
            options.native_mips = false;
            asset::ImageData image;
            if (!texture_source(read, replacement ? effect : graph_ref, ids, texture, failure) ||
                !texture_image(read, texture, options, image, failure)) {
                return false;
            }
            const auto &digest = stage.stage_sha256;
            const bool anchored_simulation =
                !spawn && digest == "c2d1dc36e694be4ccd15738b29c6ec98aad2ac11355f310d18ffb73f6c0b7677";
            const bool anchored_spawn =
                spawn && digest == "2fca4f3d33065306fe50b417804a2dc4976aa6bc931e21a610f9e86691056621";
            if (slot == 34 && anchored_simulation) {
                if (!shared_shape.empty()) {
                    return invalid_content(failure, "Repeated BF simulation shape table");
                }
                shared_shape = image.source_sha256;
            }
            const bool volume = !spawn &&
                (digest == "02a30ee933ffcaddda85987d697d0949f8a7b851715e809289a595a88f3c8784" ||
                    digest == "3c24016ef9c737692dfb856da552ebc9e52e8d4a90a95e41ff80811a37c8aa52" ||
                    digest == "c535704981dc1fab1a25ff6ad077e8ab51173c1b15dfdcab84c2efd8f1729d89" ||
                    digest == "97739489c059f7c8e7c959870ac678dceb09ab16263e679c0ca222395aa46380" ||
                    digest == "7791de11c579982fb8c7129debadd3807f7e2400724d2080a5fd3d3d9bc4f31f");
            const bool shape = spawn &&
                (digest == "849597f32f121a9126be9a85e2054b73ca304fe8d4d21da9ba0954be1836916d" ||
                    digest == "c85f7c97d9e41eebce2fb0721391d13bd29a8c521afac0c380687bc09dd68978");
            if ((slot == 34 && (shape || volume || anchored_spawn)) || (slot == 35 && anchored_simulation)) {
                if (anchored_spawn && (image.source_sha256 != shared_shape || image.height < 10)) {
                    return unavailable_content(failure, "BF particle stages require a shared ten-row shape table");
                }
                const auto &bytes = image.native_payload();
                if (binding[4] || *image.selected_mip || image.array_layers != 1 || bytes.empty() ||
                    bytes.size() > UINT32_MAX - textures.data.size() ||
                    (spawn ? image.dxgi_format != 28 || image.height < 8 || image.depth != 1
                           : image.dxgi_format != 98 || image.depth <= 1)) {
                    return unavailable_content(failure, "Invalid BF particle t34");
                }
                if (!spawn) {
                    // 039C9C05、039C804D 和 05027368。模拟 s3 或 s4 三轴重复、线性过滤。
                    View samplers;
                    if (!graph.array(object + 208, 12, samplers, failure)) {
                        return false;
                    }
                    unsigned matches = 0;
                    for (std::size_t row = 0; row < samplers.size(); row += 12) {
                        if (little<std::uint32_t>(samplers, row + 8) == (anchored_simulation ? 4u : 3u)) {
                            if (little<std::uint32_t>(samplers, row) != 2 ||
                                little<std::uint32_t>(samplers, row + 4) != 0) {
                                return unavailable_content(
                                    failure, "Unsupported BF particle volume filtering or addressing");
                            }
                            ++matches;
                        }
                    }
                    if (matches != 1) {
                        return unavailable_content(failure, "Unsupported BF particle volume sampler");
                    }
                }
                const auto [entry, inserted] =
                    textures.offsets.try_emplace(image.source_sha256, static_cast<std::uint32_t>(textures.data.size()));
                if (inserted) {
                    textures.data.insert(textures.data.end(), bytes.begin(), bytes.end());
                }
                binding = {
                    image.width, image.height, image.depth, entry->second, static_cast<std::uint32_t>(bytes.size())};
            }
            images += std::format(
                R"(,"file_export":"{}","res_asset":"{}","dxgi":{},"width":{},"height":{},"depth":{},"layers":{},"mip":{},"bytes":{},"sha256":"{}"}})",
                hex_bytes(selected),
                texture.ref.asset_id,
                image.dxgi_format,
                image.width,
                image.height,
                image.depth,
                image.array_layers,
                *image.selected_mip,
                image.native_payload().size(),
                image.source_sha256);
        }
        return true;
    }

    bool effect_members(const Ebx &source, std::size_t root, View &members, diagnostics::Failure &failure) {
        if (source.type(root) != "459d1b74a64f23cc763cfa81810581d9" || source.signature(root) != "ea4fde23") {
            return unavailable_content(failure, "Unsupported BF EffectBase layout");
        }
        std::size_t group = 0;
        if (!source.internal(root + 104, group, failure)) {
            return false;
        }
        if (source.type(group) != "ac67dc5a743034d431ba067699dbdae3" || source.signature(group) != "f9f1ac5c") {
            return unavailable_content(failure, "Unsupported BF effect member group");
        }
        return source.array(group + 96, 8, members, failure);
    }

    bool emitter_stage(ContentRead &read,
        const asset::AssetRef &graph,
        const Ebx &ebx,
        std::size_t object,
        bool spawn_stage,
        EmitterProgram &stage,
        diagnostics::Failure &failure) {
        if (!contains(ebx.bytes.first(ebx.data_end), object, 548)) {
            return invalid_content(failure, "Truncated BF emitter graph");
        }
        const auto offset = spawn_stage ? 376u : 344u;
        std::string rid;

        if (!ebx.resource(object + offset, rid, failure) || !read.emitter_program(graph, rid, stage, failure)) {
            return false;
        }

        if (stage.constant_bytes != (spawn_stage ? 48u : 64u)) {
            return invalid_content(failure, "BF emitter compute constants disagree with the graph phase");
        }
        // 039C84F1 和 039C9CB5 均用图 +544 对调度数量向上整除。
        if (little<std::uint32_t>(ebx.bytes, object + 544) != stage.threads[0]) {
            return invalid_content(failure, "BF emitter graph dispatch width disagrees with the compute shader");
        }
        return true;
    }

    bool emitter_mesh(const Ebx &source,
        std::size_t entity,
        const Ebx &graph,
        std::size_t object,
        EmitterMesh &result,
        diagnostics::Failure &failure) {
        result = {};
        if (!contains(source.bytes.first(source.data_end), entity, 472) ||
            !contains(graph.bytes.first(graph.data_end), object, 344)) {
            return invalid_content(failure, "Truncated BF emitter mesh selection");
        }
        // 039BF948..039BF9B2。图无网格时不进入网格区段查找。
        if (!little<std::uint64_t>(graph.bytes, object + 336)) {
            return true;
        }
        if (!source.array(entity + 464, 8, result.keys, failure)) {
            return false;
        }
        result.entity_keys = !result.keys.empty();
        if (!result.entity_keys && !graph.array(object + 296, 8, result.keys, failure)) {
            return false;
        }
        result.entity_mesh = result.entity_keys && little<std::uint64_t>(source.bytes, entity + 440);
        const auto &owner = result.entity_mesh ? source : graph;
        const auto field = result.entity_mesh ? entity + 440 : object + 336;
        if (!owner.registered(owner.import_offsets, field)) {
            return unavailable_content(failure, "BF emitter mesh is not an external export");
        }
        return owner.external(field, result.target, failure);
    }

    bool emitter_mesh_sections(const Body &mesh, EmitterSections &layout, diagnostics::Failure &failure) {
        View fields;
        std::uint64_t inline_start = 0;
        if (!mesh_fields(mesh, fields, inline_start, failure)) {
            return false;
        }
        // 039EC080..039EC12B 按 LOD 顺序累加区段索引。
        layout.sections.clear();
        for (std::size_t level = 0; level < 6; ++level) {
            layout.starts[level] = layout.sections.size();
            const auto relative = little<std::uint64_t>(fields, 48 + 8 * level);
            if (!relative) {
                continue;
            }
            Lod lod;
            if (!read_lod(fields, relative, lod, failure)) {
                return false;
            }
            std::vector<MeshSectionSource> metadata;
            if (!section_categories(fields, lod, metadata, failure)) {
                return false;
            }
            section_materials(fields, lod, metadata);
            for (auto &section : metadata) {
                section.conditions.lod_index =
                    std::bit_cast<std::array<std::uint8_t, 4>>(static_cast<std::uint32_t>(level));
                layout.sections.push_back(std::move(section));
            }
        }
        return true;
    }

    /** @brief 沿显式 EffectBase 的成员和两组完整导出身份，核验网格的发射器及计算阶段。
     * @note 只记录实际匹配的图，不从静态资源推断粒子数量、时钟或缓冲内容。
     */
    struct MeshEmitterBinding {
        asset::AssetRef owner;
        std::vector<std::uint64_t> keys;
        std::string records;
        std::string evidence;
    };

    /** @brief 先读效果实体的分段键，再用同一实体准备发射器。ShaderState 仍由网格键选择。 */
    static bool prepare_mesh_emitter(ContentRead &read,
        BundleMaterials &materials,
        const asset::AssetRef &effect,
        const Ebx &mesh,
        const Body &resource,
        std::uint32_t level,
        asset::ProviderPayload &payload,
        std::span<const MeshSectionSource> sections,
        MeshEmitterBinding &binding,
        diagnostics::Failure &failure) {
        Body file;
        Ebx source;
        if (!read.root(effect, file, failure) || !source.parse(file.bytes, failure)) {
            return false;
        }
        View members;
        if (!mesh.exported_count || !source.exported_count || hex_bytes(source.file_guid) != effect.native_key) {
            return unavailable_content(failure, "BF particle binding requires an exported mesh and effect");
        }
        if (!effect_members(source, source.object(0), members, failure)) {
            return false;
        }
        Bytes clock;
        EmitterSections layout;
        if (!emitter_mesh_sections(resource, layout, failure)) {
            return false;
        }
        if (level >= layout.starts.size() || sections.size() > layout.sections.size() - layout.starts[level]) {
            return invalid_content(failure, "BF selected emitter LOD exceeds its section table");
        }
        EmitterTextures textures;
        std::uint32_t member_count = 0;
        auto &records = binding.records;
        auto &evidence = binding.evidence;
        for (std::size_t i = 0; i < members.size(); i += 8) {
            const auto field = static_cast<std::size_t>(members.data() - source.bytes.data()) + i;
            if (!little<std::uint64_t>(members, i) || source.registered(source.import_offsets, field)) {
                continue;
            }
            std::size_t entity = 0;
            if (!source.internal(field, entity, failure)) {
                return false;
            }
            if (source.type(entity) != "82f7c36d22ade27592de846a1ebbbf8c" || source.signature(entity) != "87be4135") {
                continue;
            }
            const auto matches = [&](View target) {
                return !target.empty() && std::ranges::equal(target.first(16), mesh.file_guid) &&
                    std::ranges::equal(target.last(16), mesh.bytes.subspan(mesh.object(0) - 16, 16));
            };
            if (!source.registered(source.import_offsets, entity + 456)) {
                continue;
            }
            View id;
            if (!source.external(entity + 456, id, failure)) {
                return false;
            }
            Body graph;
            Ebx ebx;
            std::size_t object = 0;
            if (!read.body(effect,
                    "native:frostbite:ebx:47c78066adeb0361611e394758591325",
                    hex_bytes(id.first(16)),
                    graph,
                    failure) ||
                !ebx.parse(graph.bytes, failure) || !ebx.export_object(id.last(16), object, failure)) {
                return false;
            }
            if (!std::ranges::equal(ebx.file_guid, id.first(16)) ||
                ebx.type(object) != "47c78066adeb0361611e394758591325" || ebx.signature(object) != "8fa1ee27") {
                return invalid_content(failure, "BF emitter graph identity or signature mismatch");
            }
            EmitterMesh selected;
            if (!emitter_mesh(source, entity, ebx, object, selected, failure)) {
                return false;
            }
            const auto target = selected.target;
            if (!matches(target)) {
                continue;
            }
            if (selected.keys.size() / 8 != layout.sections.size()) {
                return unavailable_content(
                    failure, "BF emitter key count differs from the complete mesh section table");
            }
            const auto keys = selected.keys.subspan(layout.starts[level] * 8, sections.size() * 8);
            const auto &owner = selected.entity_keys ? effect : graph.ref;
            if (!member_count) {
                binding.owner = owner;
            }
            std::string key_table;
            for (std::size_t n = 0; n < sections.size(); ++n) {
                const auto key = little<std::uint64_t>(keys, n * 8);
                if (!key) {
                    return unavailable_content(failure, "BF emitter mesh section has an empty compiled key");
                }
                if (!member_count) {
                    binding.keys.push_back(key);
                } else {
                    auto conditions = sections[n].conditions;
                    conditions.mirrored_transform = false;
                    if (!materials.verify_emitter_binding(
                            binding.owner, binding.keys[n], owner, key, conditions, failure)) {
                        return false;
                    }
                }
                key_table += std::format(R"({}{{"section":{},"mesh_key":"{:016x}","effect_key":"{:016x}"}})",
                    n ? "," : "",
                    n,
                    sections[n].compiled_key,
                    key);
            }
            evidence += std::format(" Effect member {} (entity {}), graph {}.", i / 8, entity, graph.ref.asset_id);
            std::array<std::array<std::uint32_t, 5>, 2> bindings{};
            std::string shared_shape;
            const auto program = [&](std::size_t offset, std::string &text) {
                EmitterProgram stage;
                const bool spawn_stage = offset == 376;
                if (!emitter_stage(read, graph.ref, ebx, object, spawn_stage, stage, failure)) {
                    return false;
                }
                std::string fields;
                for (const auto &field : stage.constants) {
                    if (!fields.empty()) {
                        fields += ',';
                    }
                    fields += std::format(
                        R"({{"key":"{:08x}","offset":{},"bytes":{}}})", field.key, field.offset, field.width);
                }
                const auto list = [](const auto &values) {
                    std::string text_values;
                    for (auto value : values) {
                        if (!text_values.empty()) {
                            text_values += ',';
                        }
                        text_values += std::to_string(value);
                    }
                    return text_values;
                };
                evidence += std::format(" {} {} {} b0 {} bytes.",
                    spawn_stage ? "Spawn" : "Simulation",
                    stage.resource_id,
                    stage.uuid,
                    stage.constant_bytes);
                if (stage.stage_sha256.size() != 64) {
                    return invalid_content(failure, "Invalid BF emitter program digest");
                }
                clock.insert(clock.end(), stage.stage_sha256.begin(), stage.stage_sha256.end());
                std::string images;
                if (!emitter_images(read,
                        effect,
                        source,
                        entity,
                        graph.ref,
                        ebx,
                        object,
                        stage,
                        spawn_stage,
                        textures,
                        shared_shape,
                        bindings[spawn_stage],
                        images,
                        failure)) {
                    return false;
                }
                const auto &sizes = stage.table_sizes;
                text = std::format(
                    R"({{"rid":"{}","res_asset":"{}","table_bytes":[{},{},{},{},{}],"uuid":"{}","bytecode_asset":"{}","dxbc_sha256":"{}","threads":[{}],"b0_bytes":{},"b0_fields":[{}],"srv":[{}],"sampler":[{}],"uav":[{}],"textures":[{}]}})",
                    stage.resource_id,
                    stage.graph_asset,
                    sizes[0],
                    sizes[1],
                    sizes[2],
                    sizes[3],
                    sizes[4],
                    stage.uuid,
                    stage.stage_asset,
                    stage.stage_sha256,
                    list(stage.threads),
                    stage.constant_bytes,
                    fields,
                    list(stage.srvs),
                    list(stage.samplers),
                    list(stage.uavs),
                    images);
                return true;
            };
            std::string simulation, spawn, properties;
            if (!emitter_properties(read,
                    source,
                    entity,
                    graph.ref,
                    ebx,
                    object,
                    static_cast<std::uint32_t>(i / 8),
                    clock,
                    properties,
                    failure) ||
                !program(344, simulation) || !program(376, spawn)) {
                return false;
            }
            ++member_count;
            for (const auto &image : bindings) {
                append_emitter_words(clock, image);
            }
            if (!records.empty()) {
                records += ',';
            }
            records += std::format(
                R"({{"effect_asset":"{}","member":{},"entity_at":{},"section_keys":[{}],"mesh_source":"{}","key_source":"{}","mesh_file_export":"{}","graph_file_export":"{}","graph_asset":"{}","properties":{},"simulation":{},"spawn":{}}})",
                effect.asset_id,
                i / 8,
                entity,
                key_table,
                selected.entity_mesh ? "entity" : "graph",
                selected.entity_keys ? "entity" : "graph",
                hex_bytes(target),
                hex_bytes(id),
                graph.ref.asset_id,
                properties,
                simulation,
                spawn);
        }
        if (records.empty()) {
            return unavailable_content(failure, "BF effect has no selected emitter for this mesh export");
        }
        Bytes data;
        data.reserve(4 + clock.size() + textures.data.size());
        append_emitter_words(data, std::span(&member_count, 1));
        data.insert(data.end(), clock.begin(), clock.end());
        data.insert(data.end(), textures.data.begin(), textures.data.end());
        payload = {"native", "bf.emitter_clock", 5, std::move(data)};
        return true;
    }

    static bool inspect_mesh_emitter(
        const MeshEmitterBinding &binding, asset::AppearanceData &appearance, diagnostics::Failure &failure) {
        bool attached = false;
        for (auto &material : appearance.materials) {
            if (!material.adaptation || material.adaptation->selected >= material.adaptation->candidates.size()) {
                continue;
            }
            auto &candidate = material.adaptation->candidates[material.adaptation->selected];
            auto &diagnostic = candidate.diagnostic;
            if ((!candidate.instance ||
                    candidate.instance->algorithm != "bf.atlas_debris" &&
                        candidate.instance->algorithm != "bf.atlas_debris_depth" &&
                        candidate.instance->algorithm != "bf.shell" && candidate.instance->algorithm != "bf.debris" &&
                        candidate.instance->algorithm != "bf.debris_tint" &&
                        candidate.instance->algorithm != "bf.debris_depth" &&
                        candidate.instance->algorithm != "bf.cluster" &&
                        candidate.instance->algorithm != "bf.cluster_depth") &&
                (!diagnostic || diagnostic->code != "bf_particle_state_required")) {
                continue;
            }
            auto &inspection = material.inspection_json;
            if (inspection.empty() || inspection.back() != '}') {
                return invalid_content(failure, "BF particle material has no shader inspection");
            }
            inspection.pop_back();
            inspection += std::format(R"(,"mesh_emitters":[{}]}})", binding.records);
            if (diagnostic) {
                diagnostic->message += binding.evidence;
            }
            attached = true;
        }
        if (!attached) {
            return unavailable_content(failure, "BF effect requires a matching particle mesh material");
        }
        for (auto &slot : appearance.model_slots) {
            if (slot.material && slot.diagnostic && slot.diagnostic->code == "bf_particle_state_required") {
                const auto &data = appearance.materials.at(*slot.material);
                if (data.adaptation && data.adaptation->selected < data.adaptation->candidates.size()) {
                    const auto &issue = data.adaptation->candidates[data.adaptation->selected].diagnostic;
                    if (issue && issue->code == slot.diagnostic->code) {
                        slot.diagnostic = issue;
                    }
                }
            }
        }
        return true;
    }

    bool read_model(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::ModelReadOptions &options,
        asset::SourceModel &output,
        diagnostics::Failure &failure) {
        const asset::AssetRef *shader_scope = &ref;
        const asset::AssetRef *wind_blueprint = nullptr;
        const asset::AssetRef *effect = nullptr;
        const asset::AssetRef *environment = nullptr;
        std::vector<const asset::AssetRef *> patch_bundles;
        const asset::AssetRef *skeleton = nullptr;
        if (!options.native_fields) {
            for (const auto &selection : options.dependency_selections) {
                if (selection.identity != ref.identity || selection.catalog_id != ref.catalog_id ||
                    !options.materials || !options.shaders || !options.images) {
                    failure = {"invalid_preview",
                        "BF mesh dependencies require the same installation and catalog and native material preparation"};
                    return false;
                }
                if (selection.type_id == skeleton_asset_type && !skeleton) {
                    skeleton = &selection;
                    continue;
                }
                if (selection.type_id == "native:frostbite:ebx:459d1b74a64f23cc763cfa81810581d9" && !effect) {
                    effect = &selection;
                    continue;
                }
                if (selection.type_id == object_blueprint_type && !wind_blueprint) {
                    wind_blueprint = &selection;
                    continue;
                }
                if (selection.type_id == visual_environment_type && !environment) {
                    environment = &selection;
                    continue;
                }
                if (selection.type_id == model_bundle_type) {
                    patch_bundles.push_back(&selection);
                    continue;
                }
                const auto toc = shader_toc(ref, read.installation_root());
                if (selection.type_id != shader_state_type || shader_scope != &ref || toc.empty() ||
                    toc.has_parent_path()) {
                    failure = {"invalid_preview",
                        "BF meshes accept one skeleton, one tree blueprint, one particle effect, one visual environment and one patch bundle per category. Standalone mesh packs also accept one ShaderState."};
                    return false;
                }
                shader_scope = &selection;
            }
        }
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
        asset::SkeletonData selected_skeleton;
        std::vector<asset::SceneTransform> render_bones;
        std::vector<std::uint16_t> ancestors;
        CharacterBindPose bind;
        std::optional<MeshSkinPose> selected;
        if (skeleton) {
            Body body;
            Ebx rig;
            if (!read.root(*skeleton, body, failure) || !rig.parse(body.bytes, failure)) {
                return false;
            }
            if (!rig.exported_count) {
                return invalid_content(failure, "Selected BF skeleton has no exported root");
            }
            if (!skeleton_data(rig, rig.object(0), selected_skeleton, failure, read.stop()) ||
                !skeleton_bind_pose(rig, rig.object(0), {}, bind, failure, read.stop())) {
                return false;
            }
            if (ref.type_id != mesh_set_type &&
                !mesh_animation_bones(read, root, bind, render_bones, ancestors, failure)) {
                return false;
            }
            selected.emplace(MeshSkinPose{
                bind.palette, MeshSkinSource::character_bind, render_bones, {}, &selected_skeleton, ancestors});
        }
        if (!mesh_geometry(read,
                mesh,
                options.lod,
                result.model,
                failure,
                !options.native_fields,
                selected ? &*selected : nullptr,
                prepare_materials ? &sections : nullptr,
                prepare_materials,
                nullptr,
                ref.type_id == mesh_set_type ? nullptr : &root)) {
            return false;
        }
        const bool prepare_sections = prepare_materials && std::ranges::any_of(sections, &MeshSectionSource::surface);
        const bool needs_graph =
            result.model.skeleton_diagnostic && result.model.skeleton_diagnostic->code == "skin_palette_unresolved";
        const bool needs_slots =
            prepare_sections && std::ranges::any_of(sections, &MeshSectionSource::additive_variation);
        Ebx asset_ebx;
        diagnostics::Failure owner_issue;
        // MeshSet 是资源本体。反向定位仅接受同组原名，随后核对根的 EFIX ResourceRef。
        if (ref.type_id == mesh_set_type && !options.native_fields &&
            (needs_slots || needs_graph || wind_blueprint || effect)) {
            if (mesh.name.empty()) {
                unavailable_content(owner_issue, "BF MeshSet has no original name for its MeshAsset");
            } else if (read.named_body(ref,
                           {mesh_asset_types[0], mesh_asset_types[1], mesh_asset_types[2]},
                           mesh.name,
                           root,
                           owner_issue)) {
                if (root.ref.source_path != ref.source_path || root.ref.object_key != ref.object_key) {
                    unavailable_content(owner_issue, "BF MeshAsset belongs to another bundle");
                }
            }
            if (!owner_issue.code.empty() && owner_issue.code != "unsupported_content" &&
                owner_issue.code != "missing_dependency" && owner_issue.code != "ambiguous_dependency") {
                failure = std::move(owner_issue);
                return false;
            }
        }
        if (!options.native_fields && (needs_slots || needs_graph || wind_blueprint || effect) &&
            owner_issue.code.empty()) {
            if (!asset_ebx.parse(root.bytes, failure)) {
                return false;
            }
            if (asset_ebx.objects.empty() || root.ref.native_key != hex_bytes(asset_ebx.file_guid)) {
                return invalid_content(failure, "BF MeshAsset root does not match the selected occurrence");
            }
            std::string rid;
            if (!asset_ebx.resource(asset_ebx.object(0) + 56, rid, failure)) {
                return false;
            }
            if (mesh.ref.native_key != rid) {
                return invalid_content(failure, "BF MeshAsset references a different MeshSet");
            }
        }
        if (effect && (!prepare_sections || !owner_issue.code.empty())) {
            return unavailable_content(
                failure, "BF particle effects require mesh surfaces and their original MeshAsset");
        }
        if (wind_blueprint) {
            if (!prepare_sections || !owner_issue.code.empty()) {
                return unavailable_content(
                    failure, "BF tree blueprint requires mesh surfaces and their original MeshAsset");
            }
            if (!read_wind_blueprint(read, *wind_blueprint, asset_ebx, result.model, sections, failure)) {
                return false;
            }
        }
        if (!patch_bundles.empty() && !prepare_sections) {
            failure = {"invalid_preview", "BF patch bundles require model surfaces"};
            return false;
        }
        if (environment && !prepare_sections) {
            failure = {"invalid_preview", "BF visual environment requires mesh surfaces"};
            return false;
        }
        if (prepare_sections) {
            auto &meshes = result.model.meshes;
            auto &appearance = result.appearance.emplace();
            if (environment &&
                !read_visual_environment(read, *environment, appearance.shading_environment.emplace(), failure)) {
                return false;
            }
            BundleMaterials materials(read, options.image_options, *shader_scope);
            MeshEmitterBinding emitter;
            if (effect &&
                !prepare_mesh_emitter(read,
                    materials,
                    *effect,
                    asset_ebx,
                    mesh,
                    options.lod,
                    result.model.payload,
                    sections,
                    emitter,
                    failure)) {
                return false;
            }
            for (const auto *bundle : patch_bundles) {
                Body patch;
                if (!read.root(*bundle, patch, failure) || !materials.add_character_patch(std::move(patch), failure)) {
                    return false;
                }
            }
            for (std::uint32_t index = 0; index < meshes.size(); ++index) {
                auto &section = meshes[index];
                auto &source = sections[section.surface_index];
                if (effect) {
                    source.emitter_compiled_key = emitter.keys[section.surface_index];
                }
                source.conditions.mirrored_transform = false;
                // 独立观察仅在同一原始槽已有唯一的只读透明表面时允许报告未声明的深度键。
                // 不改写原始几何或槽位，不放宽缺集合、缺排列和需要深度相等比较的表面。
                if (const auto *peer = depth_surface_peer(source, sections)) {
                    const auto n = static_cast<std::size_t>(peer - sections.data());
                    if (n < index) {
                        const auto &binding = appearance.model_slots.at(n);
                        source.transparent_peer = !binding.diagnostic && binding.material &&
                            std::ranges::any_of(binding.vertex_candidates, [](const auto &v) {
                            return v.selected && v.inputs && !v.diagnostic &&
                                (v.algorithm == "bf.clear_glass" || v.algorithm == "bf.glass" ||
                                    v.algorithm == "bf.glass_layer" || v.algorithm == "bf.glass_layer_clear" ||
                                    v.algorithm == "bf.liquid_surface" || v.algorithm == "bf.pane" ||
                                    v.algorithm == "bf.damage_layer" || v.algorithm == "bf.damage_layer_alpha" ||
                                    v.algorithm == "bf.pane_mask" || v.algorithm == "bf.pane_layer" ||
                                    v.algorithm == "bf.marked_visor" || v.algorithm == "bf.visor" ||
                                    v.algorithm == "bf.canopy" || v.algorithm == "bf.vehicle_glass" ||
                                    v.algorithm == "bf.selector_alpha" || v.algorithm == "bf.radiant_flow" ||
                                    v.algorithm == "bf.channel_flow" || v.algorithm == "bf.soft_flow" ||
                                    v.algorithm == "bf.scroll_mask" || v.algorithm == "bf.forward_gate" ||
                                    v.algorithm == "bf.forward_streak");
                        });
                    }
                }
                diagnostics::Failure issue;
                bool bound = false;
                const auto key = source.emitter_compiled_key.value_or(source.compiled_key);
                if (effect) {
                    bound =
                        materials.bind(emitter.owner, emitter.owner, key, source, index, section, appearance, issue);
                } else if (!source.additive_variation) {
                    bound = materials.bind(ref, ref, source.compiled_key, source, index, section, appearance, issue);
                } else if (!owner_issue.code.empty()) {
                    issue = owner_issue;
                } else {
                    bound = materials.bind_placement(
                        ref, {}, asset_ebx, std::nullopt, {}, source, index, section, appearance, issue);
                }
                if (!bound &&
                    !record_section_material_failure(section,
                        mesh.name.empty() ? ref.asset_id : mesh.name,
                        key,
                        {},
                        appearance,
                        std::move(issue),
                        failure)) {
                    return false;
                }
            }
            if (effect && !inspect_mesh_emitter(emitter, appearance, failure)) {
                return false;
            }
            if (!patch_bundles.empty() && std::ranges::none_of(appearance.model_slots, [](const auto &slot) {
                return slot.material && !slot.diagnostic &&
                    std::ranges::any_of(slot.vertex_candidates, [](const auto &candidate) {
                    return candidate.selected && candidate.inputs && !candidate.diagnostic &&
                        candidate.algorithm == "bf.patch";
                });
            })) {
                return unavailable_content(failure, "BF model has no prepared patch surface for the selected bundles");
            }
        }
        if (needs_graph && (!options.native_fields || ref.type_id != mesh_set_type) && owner_issue.code.empty() &&
            !mesh_graph_skeleton(read, root, result.model, failure)) {
            return false;
        }
        if (!read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
}
