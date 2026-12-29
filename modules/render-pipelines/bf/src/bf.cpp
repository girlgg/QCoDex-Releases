#include "frame.hpp"
#include <qcodex/pipeline/bf.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <DirectXPackedVector.h>
#include <bitset>
#include <cmath>
#include <cstring>
#include <map>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::pipeline {
    namespace {
        struct Corner {
            std::array<float, 3> position;
            std::uint32_t part = 0;
            auto operator<=>(const Corner &) const = default;
        };
        using Triangle = std::array<Corner, 3>;

        /** @brief 独立深度区段可以重排索引。保留绕序、重复面和精确位置，只归一化起始顶点及面顺序。 */
        bool collect_triangles(const PreparedMeshGeometry &mesh,
            std::vector<Triangle> &faces,
            std::stop_token cancel,
            std::size_t part_slot = 0,
            std::span<const std::uint32_t> pose_keys = {},
            std::bitset<192> *referenced_parts = nullptr) {
            if (mesh.indices.size() % 3 != 0) {
                return false;
            }
            std::uint32_t part_offset = 0;
            if (part_slot) {
                if (mesh.source_buffer.size() < 64) {
                    return false;
                }
                std::memcpy(&part_offset, mesh.source_buffer.data() + 4 * (part_slot - 1), 4);
                if (referenced_parts) {
                    // 与 bfRigidPosition 一致，流表后紧跟 6 个可见位字，部件编号来自低半字。
                    std::uint32_t position_offset = 0;
                    std::memcpy(&position_offset, mesh.source_buffer.data(), 4);
                    if (position_offset < 88 || position_offset > mesh.source_buffer.size() || part_offset < 88) {
                        return false;
                    }
                }
                if (part_offset < 64 || part_offset > mesh.source_buffer.size()) {
                    return false;
                }
            }
            faces.reserve(faces.size() + mesh.indices.size() / 3);
            for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                if (i % 4096 == 0 && cancel.stop_requested()) {
                    return false;
                }
                Triangle t;
                for (std::size_t j = 0; j < 3; ++j) {
                    const auto index = mesh.indices[i + j];
                    if (index >= mesh.vertices.size()) {
                        return false;
                    }
                    t[j].position = mesh.vertices[index].position;
                    if (!pose_keys.empty()) {
                        t[j].part = pose_keys[index];
                    }
                    if (part_slot) {
                        if (index >= (mesh.source_buffer.size() - part_offset) / 4) {
                            return false;
                        }
                        std::memcpy(&t[j].part, mesh.source_buffer.data() + part_offset + 4ull * index, 2);
                        if (referenced_parts) {
                            const auto part = t[j].part;
                            if (part >= referenced_parts->size()) {
                                return false;
                            }
                            referenced_parts->set(part);
                            const auto mask = mesh.source_buffer[64 + part / 8];
                            // 同号部件也必须有相同的可见性，不能把隐藏顶点配到可见面。
                            if (!(mask & (1u << (part % 8)))) {
                                t[j].part |= 0x10000u;
                            }
                        }
                    }
                    if (!std::ranges::all_of(t[j].position, [](float v) {
                        return std::isfinite(v);
                    })) {
                        return false;
                    }
                }
                faces.push_back(std::min({t, Triangle{t[1], t[2], t[0]}, Triangle{t[2], t[0], t[1]}}));
            }

            return true;
        }

        /// @brief 贴地树干的阴影可以使用简化几何。配对时逐项核对贴地控制、坐标和实际高度页。
        bool same_ground_stem(const PreparedMeshGeometry &surface, const PreparedMeshGeometry &depth) {
            if (depth.material->program->description.key.algorithm != "bf.ground_stem_depth") {
                return false;
            }
            const auto &a = surface.material->description;
            const auto &b = depth.material->description;
            for (const auto *name : {"height_indirection", "height_atlas"}) {
                const auto x = a.textures.find(name);
                const auto y = b.textures.find(name);
                if (x == a.textures.end() || y == b.textures.end() || x->second != y->second) {
                    return false;
                }
            }
            const auto page = a.params.find("ground_page");
            const auto other = b.params.find("ground_page");
            const auto words = a.params.find("surface_words");
            const auto controls = b.params.find("coverage_words");
            if (page == a.params.end() || other == b.params.end() || page->second != other->second ||
                words == a.params.end() || controls == b.params.end()) {
                return false;
            }
            const auto *s = std::get_if<std::vector<std::uint32_t>>(&words->second);
            const auto *d = std::get_if<std::vector<std::uint32_t>>(&controls->second);
            return s && d && s->size() == 16 && d->size() == 4 && (*s)[3] == (*d)[0] &&
                std::ranges::equal(std::span{*s}.subspan(8, 3), std::span{*d}.subspan(1));
        }

        std::uint32_t draw_flags(const PreparedMeshGeometry &mesh) {
            const auto &params = mesh.material->description.params;
            const auto it = params.find("draw_flags");
            const auto *words = it == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&it->second);
            return words && words->size() == 1 ? words->front() : 0;
        }

        /// @brief 合并深度的四或八权重顶点按实际骨骼矩阵、动画关节、局部位置和逐槽权重核对。
        struct SkinIdentity {
            using Pose = std::array<std::uint32_t, 13>;
            using Vertex = std::array<std::uint32_t, 14>;
            std::map<Pose, std::uint32_t> poses;
            std::map<Vertex, std::uint32_t> vertices;

            bool keys(const PreparedMeshGeometry &mesh,
                bool depth,
                std::vector<std::uint32_t> &output,
                std::stop_token stop) {
                const auto &raw = mesh.source_buffer;
                const bool full = (draw_flags(mesh) & 0x1000u) != 0;
                const auto position_stride = full ? 12u : 8u;
                if (raw.size() < 68) {
                    return false;
                }
                const auto word = [&](std::size_t at) {
                    std::uint32_t v;
                    std::memcpy(&v, raw.data() + at, 4);
                    return v;
                };
                const auto tag = word(raw.size() - 4);
                const bool animated = (tag >> 31) != 0;
                const auto count = tag & 0x7fffffffu;
                const auto stride = animated ? 52u : 48u;
                if (!count || count > 65536 || count > (raw.size() - 68) / stride) {
                    return false;
                }
                const auto end = raw.size() - 4 - count * stride;
                std::vector<std::uint32_t> palette(count);
                for (std::size_t i = 0; i < count; ++i) {
                    Pose pose{};
                    const auto start = end + i * stride;
                    if (animated) {
                        const auto link = word(start);
                        if (link / 8 >= mesh.vertices.size()) {
                            return false;
                        }
                        pose[0] = 1 + ((mesh.vertices[link / 8].joints[link % 4] >> ((link & 4) ? 16 : 0)) & 65535u);
                    }
                    std::memcpy(pose.data() + 1, raw.data() + start + stride - 48, 48);
                    palette[i] = poses.try_emplace(pose, static_cast<std::uint32_t>(poses.size()) + 1).first->second;
                }
                const auto &entry = mesh.material->program->execution.vertex;
                const bool paired = depth ? entry == "skinEightDepth" : entry == "skinEightVehicle";
                const bool eight = paired && !(draw_flags(mesh) & 0x8000u);
                const auto positions = word(0), joints = word(depth ? 4 : 36),
                           weights = word(depth ? (paired ? 12 : 8) : 44);
                const auto extra_joints = word(depth ? 8 : 40), extra_weights = word(depth ? 16 : 48);
                const auto valid = [&](std::size_t at, unsigned width) {
                    return at >= 64 && at <= end && mesh.vertices.size() <= (end - at) / width;
                };
                if (!valid(positions, position_stride) || !valid(joints, 8) || !valid(weights, 4) ||
                    (eight && (!valid(extra_joints, 8) || !valid(extra_weights, 4)))) {
                    return false;
                }
                output.reserve(mesh.vertices.size());
                for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
                    if (i % 4096 == 0 && stop.stop_requested()) {
                        return false;
                    }
                    // Half4 只用 xyz，Float3 逐字核对。不同布局不能因位模式巧合合并。
                    const auto position = positions + i * position_stride;
                    Vertex v{position_stride,
                        word(position),
                        full ? word(position + 4) : (word(position + 4) & 65535u),
                        full ? word(position + 8) : 0u,
                        word(weights + i * 4)};
                    if (eight) {
                        v[9] = word(extra_weights + i * 4);
                    }
                    for (unsigned j = 0; j < (eight ? 8u : 4u); ++j) {
                        const auto slot = j < 4 ? 4u : 9u;
                        const auto lane = j % 4;
                        if ((v[slot] >> (8 * lane)) & 255u) {
                            std::uint16_t joint;
                            std::memcpy(&joint, raw.data() + (j < 4 ? joints : extra_joints) + i * 8 + lane * 2, 2);
                            if (joint >= palette.size()) {
                                return false;
                            }
                            v[slot + 1 + lane] = palette[joint];
                        }
                    }
                    output.push_back(
                        vertices.try_emplace(v, static_cast<std::uint32_t>(vertices.size())).first->second);
                }
                return true;
            }
        };

        /** @brief 跨槽合并的相机深度必须等于相同来源下所有独立表面的有向面多重集。
         * @note 不同选区重合时无法确定原始索引归属。只裁剪本次捕获的索引，保留原始顶点和部件流。
         */
        bool isolate_merged_depth(const SceneGeometry &scene,
            const PreparedMeshGeometry &depth,
            std::span<const std::uint8_t> selected,
            const auto &same_mesh,
            std::vector<std::uint32_t> &indices,
            std::stop_token cancel) {
            const auto &id = depth.material->program->description.key.algorithm;
            const bool matrix =
                id == "bf.matrix_depth" || depth.material->program->execution.vertex == "matrixWindStemDepth";
            const bool skin = id == "bf.skin_depth" || id == "bf.skin_eight_depth";
            SkinIdentity identity;
            if ((!skin && !matrix && id != "bf.static_depth" && id != "bf.part_depth") ||
                (draw_flags(depth) & 0x800u)) {
                return false;
            }
            std::vector<Triangle> included, excluded, original;
            const bool visibility = id == "bf.part_depth";
            std::bitset<192> depth_parts;
            std::vector<std::uint32_t> depth_keys;
            if ((skin && !identity.keys(depth, true, depth_keys, cancel)) ||
                !collect_triangles(depth,
                    original,
                    cancel,
                    matrix || visibility ? 2 : 0,
                    depth_keys,
                    visibility ? &depth_parts : nullptr)) {
                return false;
            }
            const auto depth_vertices = identity.vertices.size();
            std::size_t sections = 0;
            for (const auto &other : scene.meshes) {
                if (cancel.stop_requested()) {
                    return false;
                }
                if (!other.material || other.material_diagnostic || other.material->program->execution.depth_only ||
                    !(draw_flags(other) & 0x100u) || !same_mesh(other, depth, false)) {
                    continue;
                }
                std::size_t part_slot = 0;
                if (matrix) {
                    const auto &vertex = other.material->program->execution.vertex;
                    const bool matrix_plant = vertex == "matrixStem" || vertex == "matrixLeaf" ||
                        vertex == "matrixWindLeaf" || vertex == "matrixWindStem";
                    part_slot = matrix_plant ? 8 : 10;
                    if (!matrix_plant && vertex != "matrixFixture" && vertex != "matrixFixtureUV4" &&
                        vertex != "matrixLayeredUV4" && vertex != "matrixLayered" && vertex != "matrixVehicle" &&
                        vertex != "matrixWeightedLayered" && vertex != "matrixProjected" &&
                        vertex != "matrixProjectedMaskArray" && vertex != "matrixProjectedMask" &&
                        vertex != "matrixConstant" && vertex != "matrixTintBands" && vertex != "matrixTint" &&
                        vertex != "matrixCoating" && vertex != "matrixCoatingArray" && vertex != "matrixPaint" &&
                        vertex != "matrixPanel") {
                        return false;
                    }
                    const auto &raw = depth.source_buffer;
                    if (raw.size() < 68) {
                        return false;
                    }
                    std::uint32_t count = 0;
                    std::memcpy(&count, raw.data() + raw.size() - 4, 4);
                    const auto bytes = 48ull * count + 4;
                    if (!count || count > 192 || raw.size() < bytes + 64 || other.source_buffer.size() < bytes + 64 ||
                        std::memcmp(raw.data() + raw.size() - bytes,
                            other.source_buffer.data() + other.source_buffer.size() - bytes,
                            bytes) != 0) {
                        return false;
                    }
                }
                std::vector<std::uint32_t> keys;
                if (skin) {
                    const auto &vertex = other.material->program->execution.vertex;
                    if ((vertex != "skinVehicle" && vertex != "skinEightVehicle" && vertex != "skinCoatingArray" &&
                            vertex != "skinGauges" && vertex != "skinLayered" && vertex != "skinLayeredUV4" &&
                            vertex != "skinSignal" && vertex != "skinWeapon" && vertex != "skinWeaponArray") ||
                        !identity.keys(other, false, keys, cancel)) {
                        return false;
                    }
                    // 同一装备根可含多组附件。深度顶点先登记，只有蒙皮点完全不相交的其他区段能整段排除。
                    if (!selected[other.mesh] && std::ranges::none_of(keys, [&](auto key) {
                        return key < depth_vertices;
                    })) {
                        continue;
                    }
                }
                if (visibility) {
                    const auto &vertex = other.material->program->execution.vertex;
                    part_slot = vertex == "partLeaf" || vertex == "partStem" ? 8 : vertex == "partCable" ? 7 : 10;
                }
                auto &faces = selected[other.mesh] ? included : excluded;
                const auto begin = faces.size();
                std::bitset<192> parts;
                if (!collect_triangles(other, faces, cancel, part_slot, keys, visibility ? &parts : nullptr)) {
                    return false;
                }
                if (visibility && (parts & depth_parts).none()) {
                    // 同一 MeshSet 还可包含使用独立裁剪深度的部件，只有整个未选区段互斥时才排除。
                    if (selected[other.mesh]) {
                        return false;
                    }
                    faces.resize(begin);
                    continue;
                }
                ++sections;
            }
            if (sections < 2 || included.empty()) {
                return false;
            }
            // MeshData 已剔除重复索引，表面接缝可能以两个不同索引保存同一蒙皮点。
            const auto collapsed = [&](const Triangle &t) {
                return skin && (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]);
            };
            std::erase_if(included, collapsed);
            std::erase_if(excluded, collapsed);
            if (included.empty()) {
                return false;
            }
            std::ranges::sort(included);
            std::ranges::sort(excluded);
            indices.reserve(included.size() * 3);
            for (std::size_t i = 0; i < original.size(); ++i) {
                if (i % 4096 == 0 && cancel.stop_requested()) {
                    return false;
                }
                if (!std::ranges::binary_search(included, original[i])) {
                    continue;
                }
                if (std::ranges::binary_search(excluded, original[i])) {
                    return false;
                }
                for (std::size_t j = 0; j < 3; ++j) {
                    indices.push_back(depth.indices[3 * i + j]);
                }
            }
            std::erase_if(original, collapsed);
            included.insert(included.end(), excluded.begin(), excluded.end());
            std::ranges::sort(included);
            std::ranges::sort(original);
            return included == original;
        }

        bool primitive_with_palette(const materials::MaterialProgram &program) {
            const auto &id = program.description.key.algorithm;
            const auto &vertex = program.execution.vertex;
            return (id == "bf.wind_character" && vertex == "skinWindCharacter") ||
                (id == "bf.masked_character" && vertex == "skinMaskedCharacter") ||
                (id == "bf.patch" && vertex == "skinPatch") ||
                (id == "bf.response_character" && vertex == "skinResponseCharacter") ||
                (id == "bf.character" && vertex == "skinCharacter") || (id == "bf.weapon" && vertex == "skinWeapon") ||
                (id == "bf.vehicle_body" &&
                    (vertex == "skinVehicle" || vertex == "skinEightVehicle" || vertex == "matrixVehicle")) ||
                (id == "bf.weapon_array" && vertex == "skinWeaponArray") ||
                ((id == "bf.edge_reticle" && vertex == "skinEdgeReticle") ||
                    (id == "bf.reticle" && vertex == "skinReticle") ||
                    (id == "bf.mapped_reticle" && vertex == "skinMappedReticle")) ||
                ((id == "bf.optical" || id == "bf.lens" || id == "bf.opaque_visor") && vertex == "skinLens") ||
                (id == "bf.radial_glass" && vertex == "skinRadialGlass") ||
                (id == "bf.scope_glass" && vertex == "skinScopeGlass") ||
                (id == "bf.marked_visor" && vertex == "skinMarkedVisor") ||
                (id == "bf.masked_glass" && vertex == "skinMaskedGlass") ||
                (id == "bf.weapon_signal" && vertex == "skinSignal") || (id == "bf.visor" && vertex == "skinVisor") ||
                (id == "bf.canopy" && vertex == "skinCanopy") ||
                ((id == "bf.gauges" || id == "bf.flight_gauges") && vertex == "skinGauges") ||
                (id == "bf.coating_array" && vertex == "skinCoatingArray") ||
                (id == "bf.clear_glass" && vertex == "skinClearGlass") ||
                ((id == "bf.skin_layered" || id == "bf.skin_emissive_layered") && vertex == "skinLayered") ||
                ((id == "bf.skin_uv4" || id == "bf.skin_compact_uv4") && vertex == "skinLayeredUV4") ||
                (id == "bf.blade" && vertex == "skinBlade") ||
                (id == "bf.vehicle_glass" && (vertex == "skinVehicleGlass" || vertex == "skinCompactGlass"));
        }
        /** @brief 将工作台基本体编码成 BF 刚体、蒙皮或布料的软件顶点流。
         * @note 基本体只有一个部件，UV 各通道共用一套坐标，染色选第零项，布料顶点不受风场驱动。
         *       蒙皮基本体只使用单位关节和表面自身的深度写入，不生成缺少来源的投影。透明基本体不投影，玻璃 t9 通道为零。真实网格仍由读取器核对物理流。
         */
        void primitive_streams(PreparedMeshGeometry &mesh, bool skin, bool float_position) {
            using DirectX::PackedVector::XMConvertFloatToHalf;
            const auto count = static_cast<std::uint32_t>(mesh.vertices.size());
            constexpr std::uint32_t first = 16 * sizeof(std::uint32_t) + 24;
            const auto normal = first + (float_position ? 12u : 8u) * count;
            const auto uv = normal + 16 * count;
            const auto zeros = uv + 4 * count;
            // t9、t10、t15 均为整字零，分别解释为风场通道、部件号、选择字。
            const auto weights = zeros + 8 * count;
            std::array<std::uint32_t, 16> offsets{
                first, normal, normal + 8 * count, uv, uv, uv, uv, 0, zeros, zeros, 0, 0, 0, 0, zeros, 0};
            auto &bytes = mesh.source_buffer;
            if (skin) {
                offsets[10] = zeros;
                offsets[11] = weights;
                offsets[12] = zeros;
                const auto palette = weights + count * 4;
                bytes.assign(palette + 52, 0);
                constexpr std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
                std::memcpy(bytes.data() + palette, identity.data(), 48);
                bytes[palette + 48] = 1;
            } else {
                bytes.assign(zeros + count * 4, 0);
            }
            std::memcpy(bytes.data(), offsets.data(), sizeof(offsets));
            bytes[sizeof(offsets)] = 1;
            const auto write = [&](std::uint32_t offset, std::initializer_list<float> components) {
                for (float component : components) {
                    const auto value = XMConvertFloatToHalf(component);
                    std::memcpy(bytes.data() + offset, &value, sizeof(value));
                    offset += sizeof(value);
                }
            };
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto v = mesh.vertices.at(i);
                if (skin) {
                    bytes[weights + i * 4] = 255;
                }
                if (float_position) {
                    std::memcpy(bytes.data() + first + 12 * i, &v.position[0], 12);
                } else {
                    write(offsets[0] + 8 * i, {v.position[0], v.position[1], v.position[2], 1});
                }
                write(offsets[1] + 8 * i, {v.normal[0], v.normal[1], v.normal[2], 0});
                write(offsets[2] + 8 * i, {-v.tangent[0], -v.tangent[1], -v.tangent[2], v.tangent[3]});
                write(uv + 4 * i, {v.texcoords_01[0], v.texcoords_01[1]});
            }
        }

        /// @brief 从世界的就绪材质收集同一套常驻页。原始颜色页和合成地表分别核对。
        struct WorldPages {
            material::Values params;
            std::map<std::string, material::TextureRef, std::less<>> textures;

            bool collect(const asset::AppearanceData &world, diagnostics::Failure &failure, std::stop_token stop) {
                for (const auto &entry : world.materials) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &a = entry.adaptation;
                    if (!a || a->selected >= a->candidates.size()) {
                        continue;
                    }
                    const auto &selected = a->candidates[a->selected];
                    if (!selected.instance || selected.diagnostic ||
                        selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                        continue;
                    }
                    const auto &instance = *selected.instance;
                    for (const auto name : {"ground_page", "colour_page", "colour_border"}) {
                        const auto value = instance.params.find(name);
                        if (value == instance.params.end()) {
                            continue;
                        }
                        if (params.emplace(*value).first->second != value->second) {
                            failure = {"bf_ground_ambiguous", "BF scene has conflicting terrain page transforms"};
                            return false;
                        }
                    }
                    for (const auto name : {"height_indirection",
                             "height_atlas",
                             "ground_indirection",
                             "ground_detail_coverage",
                             "t81",
                             "t80",
                             "t83",
                             "t70",
                             "t72"}) {
                        const bool colour = std::string_view(name) == "t70" || std::string_view(name) == "t72";
                        if (colour
                                ? !instance.params.contains("colour_page") || !instance.params.contains("colour_border")
                                : !instance.params.contains("ground_page")) {
                            continue;
                        }
                        const auto ref = instance.textures.find(name);
                        if (ref == instance.textures.end() || ref->second.image >= world.images.size() ||
                            world.images[ref->second.image].diagnostic) {
                            continue;
                        }
                        if (textures.emplace(*ref).first->second != ref->second) {
                            failure = {"bf_ground_ambiguous", "BF scene has conflicting terrain atlas bindings"};
                            return false;
                        }
                    }
                }
                return true;
            }
        };

        /// @brief 按实际程序声明补齐附加模型的页资源。只改本次准备副本，同一世界图像只追加一次。
        bool bind_world_pages(const materials::Compiler &compiler,
            const asset::AppearanceData &world,
            const asset::AppearanceData &source,
            std::shared_ptr<asset::AppearanceData> &bound,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<WorldPages> pages;
            std::map<std::uint32_t, std::string> rebound;
            std::map<std::uint32_t, std::uint32_t> images;
            for (std::size_t i = 0; i < source.materials.size(); ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &candidate = source.materials[i].adaptation;
                if (!candidate || candidate->selected >= candidate->candidates.size()) {
                    continue;
                }
                const auto &item = candidate->candidates[candidate->selected];
                if (!item.instance || !item.diagnostic ||
                    (item.diagnostic->code != "bf_ground_required" &&
                        item.diagnostic->code != "bf_ground_height_required" &&
                        item.diagnostic->code != "bf_terrain_colour_required")) {
                    continue;
                }
                if (!pages && !pages.emplace().collect(world, failure, stop)) {
                    return false;
                }
                const auto &instance = *item.instance;
                materials::ProgramKey key;
                std::shared_ptr<const materials::MaterialProgram> program;
                if (!compiler.select(instance.algorithm, instance.program, instance.params, key, failure) ||
                    !compiler.compose(key, program, failure, stop)) {
                    return false;
                }
                std::vector<std::string> parameters;
                std::vector<std::string> textures;
                for (const auto &param : program->description.parameters) {
                    if (param.name == "ground_page" || param.name == "colour_page" || param.name == "colour_border") {
                        parameters.push_back(param.name);
                    }
                }
                for (const auto &slot : program->instance_schema.textures) {
                    if (!instance.textures.contains(slot.name) && slot.required) {
                        textures.push_back(slot.name);
                    }
                }
                const auto has_parameter = [&](const auto &name) {
                    return pages->params.contains(name);
                };
                const auto has_texture = [&](const auto &name) {
                    return pages->textures.contains(name);
                };
                if (parameters.empty() || textures.empty() || !std::ranges::all_of(parameters, has_parameter) ||
                    !std::ranges::all_of(textures, has_texture)) {
                    continue;
                }
                if (!bound) {
                    bound = std::make_shared<asset::AppearanceData>(source);
                }
                auto &target = bound->materials[i].adaptation->candidates[candidate->selected];
                for (const auto &name : parameters) {
                    target.instance->params.emplace(name, pages->params.at(name));
                }
                for (const auto &name : textures) {
                    auto ref = pages->textures.at(name);
                    if (bound->images.size() >= UINT32_MAX) {
                        failure = {"bf_ground_invalid", "BF scene image index exceeds the binding range"};
                        return false;
                    }
                    const auto [index, added] =
                        images.emplace(ref.image, static_cast<std::uint32_t>(bound->images.size()));
                    if (added) {
                        bound->images.push_back(world.images[ref.image]);
                    }
                    ref.image = index->second;
                    target.instance->textures.emplace(name, ref);
                }
                rebound.emplace(static_cast<std::uint32_t>(i), item.diagnostic->code);
                target.diagnostic.reset();
                target.source_preparation = asset::MaterialSourcePreparation::ready;
                target.support.level = material::SupportLevel::partial_previewable;
                if (!std::ranges::contains(
                        target.support.issues, "bf_ground_resident_pages", &material::SupportIssue::code)) {
                    target.support.issues.push_back({material::IssueSeverity::warning,
                        "algorithm",
                        "bf_ground_resident_pages",
                        "native_draw",
                        "The scene supplies fixed terrain pages without runtime residency updates."});
                }
            }
            if (bound) {
                for (auto &slot : bound->model_slots) {
                    if (!slot.diagnostic || !slot.material) {
                        continue;
                    }
                    const auto match = rebound.find(*slot.material);
                    if (match != rebound.end() && slot.diagnostic->code == match->second) {
                        slot.diagnostic.reset();
                    }
                }
            }
            return true;
        }

        /// @brief BF 的来源选择和绘制入口。几何投影与材质基本体仅共享无游戏语义的网格处理。
        class Battlefield final : public Pipeline {
        public:
            explicit Battlefield(std::shared_ptr<const materials::Compiler> compiler) : Pipeline(std::move(compiler)) {}

            Kind kind() const override {
                return Kind::bf;
            }

            bool accepts_geometry(const asset::SourceReceipt &source) const override {
                const auto &id = source.identity;
                return id.provider_id == "native" && id.family_id == "frostbite" && id.format_version == "toc-bundle-1";
            }

            bool prepare_materials(const SceneInput &input,
                materials::PreparedMaterials &prepared,
                diagnostics::Failure &failure,
                std::stop_token cancel) const override {
                if (!accepts_source(input.source, failure)) {
                    return false;
                }
                if (input.neutral_inspection) {
                    failure = {"bf_display_unsupported", "BF requires native material inputs"};
                    return false;
                }
                if (input.world_appearance) {
                    const auto *model = std::get_if<std::shared_ptr<const asset::SourceModel>>(&input.source);
                    if (model && (*model)->appearance) {
                        std::shared_ptr<asset::AppearanceData> bound;
                        if (!bind_world_pages(
                                compiler(), *input.world_appearance, *(*model)->appearance, bound, failure, cancel)) {
                            return false;
                        }
                        if (bound) {
                            return materials::prepare_model_materials(
                                compiler(), (*model)->model, std::move(bound), prepared, failure, cancel);
                        }
                    }
                }
                return forward_materials(compiler(), input, prepared, failure, cancel);
            }

            bool project(const asset::GeometryPreviewSource &input,
                const materials::PreparedMaterials &prepared,
                const render::Matrix &display,
                SceneGeometry &output,
                diagnostics::Failure &failure,
                std::stop_token cancel) const override {
                if (!accepts_source(input, failure) ||
                    !project_forward(shared_from_this(), input, prepared, display, output, failure, cancel)) {
                    return false;
                }
                if (!std::visit([&](const auto &source) {
                    if constexpr (requires { source->scene.illumination_fields; }) {
                        if (!source->scene.illumination_fields.empty()) {
                            output.illumination_fields = {source, &source->scene.illumination_fields};
                        }
                        for (const auto &effect : source->scene.effect_sources) {
                            if (effect.format == "bf.ocean_patch") {
                                if (output.ocean_patch && *output.ocean_patch != effect) {
                                    failure = {"bf_ocean_ambiguous", "Conflicting BF ocean patch buffers"};
                                    return false;
                                }
                                output.ocean_patch = {source, &effect};
                            } else if (effect.format == "bf.ocean_spectrum" || effect.format == "bf.ocean_tree" ||
                                effect.format == "bf.ocean_height" || effect.format == "bf.ocean_wave_mask" ||
                                effect.format == "bf.ocean_colour") {
                                output.ocean_sources.emplace_back(source, &effect);
                            } else if (effect.format == "bf.world_volume") {
                                if (output.world_volumes) {
                                    failure = {"bf_volume_ambiguous", "Multiple BF volume decal tables"};
                                    return false;
                                }
                                output.world_volumes = {source, &effect};
                            } else if (effect.format == "bf.world_emitter_clock") {
                                if (output.world_effect) {
                                    failure = {"bf_world_clock_ambiguous", "Multiple BF world emitter tables"};
                                    return false;
                                }
                                output.world_effect = {source, &effect};
                            } else if (effect.format == "bf.gaussian_bloom") {
                                if (output.bloom) {
                                    failure = {"bf_bloom_ambiguous",
                                        "Multiple BF bloom sources require a resolved profile blend"};
                                    return false;
                                }
                                output.bloom = {source, &effect};
                            } else if (effect.format == "bf.color_correction") {
                                if (output.color_correction) {
                                    failure = {"bf_grade_ambiguous",
                                        "Multiple BF color correction sources require a resolved profile blend"};
                                    return false;
                                }
                                output.color_correction = {source, &effect};
                            }
                        }
                    }
                    return true;
                }, input)) {
                    return false;
                }
                const auto *model = std::get_if<std::shared_ptr<const asset::SourceModel>>(&input);
                if (model && (*model)->model.payload.format == "bf.emitter_clock") {
                    output.model_effect = {*model, &(*model)->model.payload};
                    output.effect_bounds = bf::spawn_bounds(output);
                }
                if (model && (*model)->model.skeleton &&
                    std::ranges::all_of((*model)->model.meshes, [](const auto &mesh) {
                    return mesh.skin.has_value();
                })) {
                    output.joint_bounds.resize(output.reference_joints.size());
                    for (const auto &mesh : (*model)->model.meshes) {
                        for (size_t i = 0; i < mesh.positions.size(); ++i) {
                            if (i % 4096 == 0 && cancel.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            const auto &p = mesh.positions[i];
                            for (size_t lane = 0; lane < 8; ++lane) {
                                if (mesh.skin->weights[i][lane] <= 0) {
                                    continue;
                                }
                                const auto id = mesh.skin->joints[i][lane];
                                if (id >= output.joint_bounds.size()) {
                                    failure = {
                                        "bf_skin_invalid", "BF mesh references a joint outside the model skeleton"};
                                    return false;
                                }
                                auto &bounds = output.joint_bounds[id];
                                if (!bounds) {
                                    bounds = render::SpatialBounds{p, p};
                                    continue;
                                }
                                for (size_t axis = 0; axis < 3; ++axis) {
                                    bounds->min[axis] = (std::min)(bounds->min[axis], p[axis]);
                                    bounds->max[axis] = (std::max)(bounds->max[axis], p[axis]);
                                }
                            }
                        }
                    }
                }
                if (prepared.appearance && prepared.appearance->shading_environment) {
                    output.shading_environment = {prepared.appearance, &*prepared.appearance->shading_environment};
                }
                return true;
            }

            /** @brief BF 独立深度区段与表面可有不同的材质键。只保留同一来源且投影几何逐点一致的唯一匹配。 */
            bool include_isolated_draws(SceneGeometry &scene,
                const materials::PreparedMaterials &prepared,
                std::span<std::uint8_t> selected,
                diagnostics::Failure &failure,
                std::stop_token cancel) const override {
                if (!prepared.appearance || std::ranges::none_of(selected, [](auto v) {
                    return v != 0;
                })) {
                    return true;
                }
                std::map<std::uint32_t, const asset::MaterialBindingSource *> sources;
                for (const auto &slot : prepared.appearance->model_slots) {
                    if (slot.source) {
                        sources.emplace(slot.slot, &*slot.source);
                    }
                }
                const auto same_mesh =
                    [&](const PreparedMeshGeometry &a, const PreparedMeshGeometry &b, bool require_slot) {
                    if (a.lod_level != b.lod_level || a.object_id != b.object_id || !a.placements || !b.placements ||
                        a.source_to_reference != b.source_to_reference ||
                        a.source_control_root != b.source_control_root) {
                        return false;
                    }
                    const auto x = sources.find(prepared.meshes[a.mesh].slot);
                    const auto y = sources.find(prepared.meshes[b.mesh].slot);
                    if (x == sources.end() || y == sources.end()) {
                        if (x != y || a.placed_model || b.placed_model ||
                            (!require_slot && (!a.source || a.source != b.source))) {
                            return false;
                        }
                    } else {
                        const auto &lhs = *x->second;
                        const auto &rhs = *y->second;
                        if (lhs.mesh_file_guid != rhs.mesh_file_guid || lhs.mesh_export_guid != rhs.mesh_export_guid ||
                            lhs.scope_asset != rhs.scope_asset || lhs.placement_asset != rhs.placement_asset ||
                            lhs.selector_asset != rhs.selector_asset || lhs.selector != rhs.selector ||
                            lhs.table_asset != rhs.table_asset || lhs.table_row != rhs.table_row ||
                            (require_slot && lhs.original_slot != rhs.original_slot)) {
                            return false;
                        }
                    }
                    return std::ranges::equal(a.placements->values(),
                        b.placements->values(),
                        std::ranges::equal_to{},
                        &render::SceneInstance::transform,
                        &render::SceneInstance::transform);
                };
                for (const auto &surface : scene.meshes) {
                    if (!selected[surface.mesh] || !surface.material || surface.material_diagnostic ||
                        surface.material->program->execution.depth_only) {
                        continue;
                    }
                    if (!(draw_flags(surface) & 0x100u)) {
                        continue;
                    }
                    const bool ground_stem = surface.material->program->description.key.algorithm == "bf.ground_stem";
                    const bool gated = surface.material->program->description.key.algorithm == "bf.gated_opaque";
                    PreparedMeshGeometry *shadow = nullptr;
                    bool ambiguous_shadow = false;
                    PreparedMeshGeometry *match = nullptr;
                    std::vector<std::uint32_t> subset;
                    for (auto &candidate : scene.meshes) {
                        if (cancel.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        if (!candidate.material || candidate.material_diagnostic ||
                            !candidate.material->program->execution.depth_only || selected[candidate.mesh] ||
                            !same_mesh(surface,
                                candidate,
                                gated || ground_stem || candidate.indices.size() <= surface.indices.size())) {
                            continue;
                        }
                        if (gated) {
                            const auto &a = surface.material->description.params;
                            const auto &b = candidate.material->description.params;
                            if (candidate.material->program->description.key.algorithm != "bf.gated_depth" ||
                                !a.contains("gate_words") || !b.contains("gate_words") ||
                                a.at("gate_words") != b.at("gate_words")) {
                                continue;
                            }
                        }
                        if (ground_stem) {
                            if (!same_ground_stem(surface, candidate)) {
                                continue;
                            }
                            if (draw_flags(candidate) & 0x800u) {
                                ambiguous_shadow |= shadow != nullptr;
                                shadow = &candidate;
                                continue;
                            }
                        }
                        const bool shared = candidate.indices.size() > surface.indices.size();
                        std::vector<std::uint32_t> filtered;
                        bool identical = !shared;
                        if (candidate.indices.size() < surface.indices.size()) {
                            // 深度区段合并了接缝顶点时，MeshData 会剔除重复索引。只允许静态同槽表面
                            // 去掉两个角位置完全重合的面后，与全部深度面逐一匹配，保留绕序及重复次数。
                            if (candidate.material->program->description.key.algorithm != "bf.static_depth" ||
                                surface.material->program->execution.deforms_vertices ||
                                (draw_flags(candidate) & 0x800u)) {
                                continue;
                            }
                            std::vector<Triangle> a, b;
                            if (!collect_triangles(surface, a, cancel) || !collect_triangles(candidate, b, cancel)) {
                                if (cancel.stop_requested()) {
                                    failure = diagnostics::cancellation_failure();
                                    return false;
                                }
                                continue;
                            }
                            const auto collapsed = [](const Triangle &t) {
                                return t[0] == t[1] || t[1] == t[2] || t[2] == t[0];
                            };
                            std::erase_if(a, collapsed);
                            std::erase_if(b, collapsed);
                            std::ranges::sort(a);
                            std::ranges::sort(b);
                            identical = !a.empty() && a == b;
                        } else if (shared) {
                            identical = isolate_merged_depth(scene, candidate, selected, same_mesh, filtered, cancel);
                            if (cancel.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        } else {
                            for (std::size_t i = 0; i < surface.indices.size(); ++i) {
                                if (i % 4096 == 0 && cancel.stop_requested()) {
                                    failure = diagnostics::cancellation_failure();
                                    return false;
                                }
                                if (surface.indices[i] >= surface.vertices.size() ||
                                    candidate.indices[i] >= candidate.vertices.size() ||
                                    surface.vertices[surface.indices[i]].position !=
                                        candidate.vertices[candidate.indices[i]].position) {
                                    identical = false;
                                    break;
                                }
                            }
                            if (!identical) {
                                std::vector<Triangle> a, b;
                                if (collect_triangles(surface, a, cancel) && collect_triangles(candidate, b, cancel)) {
                                    std::ranges::sort(a);
                                    std::ranges::sort(b);
                                    identical = a == b;
                                }
                                if (cancel.stop_requested()) {
                                    failure = diagnostics::cancellation_failure();
                                    return false;
                                }
                            }
                        }
                        if (identical) {
                            if (match) {
                                match = nullptr;
                                break;
                            }
                            match = &candidate;
                            subset = std::move(filtered);
                        }
                    }
                    if (match) {
                        if (!subset.empty()) {
                            match->indices = render::GeometryIndices(std::move(subset));
                            match->wire_indices.clear();
                        }
                        selected[match->mesh] = 1;
                        if (shadow && !ambiguous_shadow) {
                            selected[shadow->mesh] = 1;
                        }
                    }
                }
                return true;
            }

            bool supports_primitive(
                const materials::MaterialProgram &program, diagnostics::Failure &failure) const override {
                const auto &key = program.description.key;
                if (primitive_with_palette(program) ||
                    ((key.algorithm == "bf.layered" || key.algorithm == "bf.emissive_layered") && key.variant.empty() &&
                        program.execution.vertex == "rigidLayered") ||
                    (key.algorithm == "bf.projected" &&
                        (program.execution.vertex == "staticProjected" ||
                            program.execution.vertex == "rigidProjected")) ||
                    (key.algorithm == "bf.cloth" && program.execution.vertex == "clothVertex") ||
                    ((key.algorithm == "bf.pane" || key.algorithm == "bf.damage_layer" ||
                         key.algorithm == "bf.damage_layer_alpha") &&
                        program.execution.vertex == "rigidPane") ||
                    (key.algorithm == "bf.pane_layer" &&
                        (program.execution.vertex == "rigidPaneLayer" ||
                            program.execution.vertex == "staticPaneLayer")) ||
                    ((key.algorithm == "bf.glass_layer" || key.algorithm == "bf.glass_layer_clear" ||
                         key.algorithm == "bf.clear_glass" || key.algorithm == "bf.glass") &&
                        (program.execution.vertex == "rigidGlass" || program.execution.vertex == "staticGlass"))) {
                    return true;
                }
                failure = {
                    "requires_asset_geometry", "BF material requires independent source sections or instance inputs"};
                return false;
            }

            bool primitive(std::shared_ptr<const materials::Instance> instance,
                int shape,
                SceneGeometry &output,
                diagnostics::Failure &failure,
                std::stop_token cancel) const override {
                bool skin = false;
                bool float_position = false;
                if (instance) {
                    const auto &params = instance->description.params;
                    const auto flags = params.find("draw_flags");
                    const auto *words =
                        flags == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&flags->second);
                    skin = instance->program && primitive_with_palette(*instance->program);
                    float_position = words && words->size() == 1 && (words->front() & 0x1000);
                    if (words && words->size() == 1 && (words->front() & 0x100) &&
                        (!skin || (words->front() & 0x2000))) {
                        failure = {"requires_asset_geometry", "BF material requires independent depth sections"};
                        return false;
                    }
                }
                if (!prepare_material_primitive(*this, std::move(instance), shape, false, output, failure, cancel)) {
                    return false;
                }
                primitive_streams(output.meshes.front(), skin, float_position);
                output.pipeline = shared_from_this();
                return true;
            }

            bool plan_scene(std::shared_ptr<const SceneGeometry> geometry,
                const materials::PreparedImageUploads &uploads,
                SceneView frame,
                std::string prefix,
                ScenePlan &output,
                diagnostics::Failure &failure,
                std::stop_token cancel,
                std::shared_ptr<const SceneGeometryRecipe> recipe) const override {
                return plan_model(bf::build_frame,
                    std::move(geometry),
                    uploads,
                    std::move(frame),
                    std::move(prefix),
                    output,
                    failure,
                    cancel,
                    std::move(recipe));
            }

            jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry> geometry,
                std::shared_ptr<const materials::PreparedImageUploads> uploads,
                SceneView frame,
                std::string prefix,
                std::stop_token cancel,
                std::shared_ptr<const SceneGeometryRecipe> recipe) const override {
                return prepare_model_async(bf::build_frame,
                    std::move(geometry),
                    std::move(uploads),
                    std::move(frame),
                    std::move(prefix),
                    cancel,
                    std::move(recipe));
            }

        private:
            bool accepts_source(const asset::GeometryPreviewSource &input, diagnostics::Failure &failure) const {
                if (!std::visit([this](const auto &source) {
                    return source && accepts_geometry(*source);
                }, input)) {
                    failure = {"bf_geometry_required", "BF requires a native Frostbite source"};
                    return false;
                }
                return true;
            }
        };
    }

    std::shared_ptr<const Pipeline> make_bf(std::shared_ptr<const materials::Compiler> compiler) {
        return std::make_shared<Battlefield>(std::move(compiler));
    }
}
