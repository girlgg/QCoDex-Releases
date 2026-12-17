#include "world_source.hpp"
#include "world_height.hpp"
#include "model_record.hpp"
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/scene.hpp>
#include <bit>
#include <numbers>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        namespace ff = fastfile;
        constexpr unsigned cells = 32;
        constexpr unsigned edge = cells + 1;
        using Mask = std::array<std::uint32_t, cells>;

        /// @brief MP 08368E78–08369410。把跳过象限投到 L=0 的单元上，状态 2 只在未到深度上限时有子指针。
        bool descend(
            ff::ByteSpan block, size_t offset, unsigned depth, unsigned x, unsigned y, unsigned size, Mask &mask) {
            if (offset > block.size() || block.size() - offset < 4) {
                return false;
            }
            const auto flags = block[offset];
            const auto count = std::popcount(static_cast<unsigned>((flags >> 1) & ~flags & 0x55));
            const auto base = offset + ((2 * count + 5) & 28);
            size_t link = offset + 2;
            const auto half = size / 2;
            for (unsigned i = 0; i < 4; ++i) {
                const auto state = (flags >> (2 * i)) & 3;
                const auto left = x + (i & 1) * half;
                const auto top = y + (i >> 1) * half;
                if (state == 1) {
                    for (unsigned row = top; row < top + half; ++row) {
                        mask[row] &= ~(((1u << half) - 1) << left);
                    }
                } else if (state == 2 && depth > 1) {
                    if (link + 2 > block.size()) {
                        return false;
                    }
                    const auto child = base + 4 * ff::zone::decode<std::uint16_t>(block.subspan(link, 2));
                    if (!descend(block, child, depth - 1, left, top, half, mask)) {
                        return false;
                    }
                    link += 2;
                } else if (state == 3) {
                    return false;
                }
            }
            return true;
        }

        /// @brief MP 08367ACD、08368828。两级偏移分别以 16 和 4 字节为单位。
        bool coverage(ff::ByteSpan blocks, unsigned index, unsigned depth, unsigned x, unsigned y, Mask &mask) {
            mask.fill(UINT32_MAX);
            if (index == 0xfffe) {
                mask.fill(0);
                return true;
            }
            if (index == 0xffff) {
                return true;
            }
            const auto start = index * 16;
            if (start > blocks.size() || blocks.size() - start < 144) {
                return false;
            }
            const auto length = ff::zone::decode<std::uint32_t>(blocks.subspan(start, 4));
            if (length < 144 || length > blocks.size() - start) {
                return false;
            }
            const auto block = blocks.subspan(start, length);
            const auto node = ff::zone::decode<std::uint16_t>(block.subspan(16 + (y * 8 + x) * 2, 2));
            if (node == 0xfffe) {
                mask.fill(0);
                return true;
            }
            return node == 0xffff || depth == 0 || descend(block, 144 + 4 * node, depth, 0, 0, cells, mask);
        }

        /// @brief 选择可用的最细页，重复引用按该页首次出现的层级计算局部 UV。
        bool sample(const asset::SceneTerrainHeightSource &source,
            float u,
            float v,
            float &height,
            asset::Vec3 &normal,
            diagnostics::Failure &failure) {
            const auto &bank = source.banks.front();
            const asset::SceneTerrainHeightPage *page = nullptr;
            unsigned selected = 0;
            for (unsigned level = 0; level < bank.levels; ++level) {
                const auto side = 1u << level;
                const auto x = std::min(static_cast<unsigned>(u * side), side - 1);
                const auto y = std::min(static_cast<unsigned>(v * side), side - 1);
                const auto node = bank.nodes[(side * side - 1) / 3 + y * side + x];
                if (node && !source.pages[*node].diagnostic && page != &source.pages[*node]) {
                    page = &source.pages[*node];
                    selected = level;
                }
            }
            if (!page) {
                failure = {"required_input_missing", "FF25 terrain has no available VHM page for a covered vertex"};
                return false;
            }
            const WorldHeightSampler sampler{page->texels,
                page->width,
                page->height,
                2u * page->width,
                bank.extent[0],
                source.height_bias,
                source.height_scale};
            return sampler.sample(u, v, selected, height, normal, failure);
        }

        struct Triangle {
            std::array<unsigned, 3> indices;
            unsigned x, y;
        };

        /// @brief 核实每个模板使用相同的单元三角形，转为场景要求的 XY 逆时针绕序。
        bool grid(const asset::SceneTerrainPatchTopology &topology, std::vector<Triangle> &output) {
            const auto count = cells * cells * 6;
            if (topology.vertices_per_patch != edge * edge || topology.indices.size() != count * topology.patch_count) {
                return false;
            }
            const auto &indices = topology.indices;
            for (size_t n = count; n < indices.size(); ++n) {
                if (indices[n] != indices[n % count] + n / count * edge * edge) {
                    return false;
                }
            }
            for (unsigned n = 0; n < count; n += 3) {
                const unsigned a = indices[n], b = indices[n + 1], c = indices[n + 2];
                const auto [x, right] = std::minmax({a % edge, b % edge, c % edge});
                const auto [y, bottom] = std::minmax({a / edge, b / edge, c / edge});
                if (right != x + 1 || bottom != y + 1 || a == b || a == c || b == c) {
                    return false;
                }
                const int dx = int(b % edge) - int(a % edge), dy = int(b / edge) - int(a / edge);
                const int cross = dx * (int(c / edge) - int(a / edge)) - dy * (int(c % edge) - int(a % edge));
                output.push_back({{a, cross > 0 ? b : c, cross > 0 ? c : b}, x, y});
            }
            return true;
        }
        constexpr unsigned span_cells = 8 * cells;
        constexpr unsigned stride = span_cells + 1;

        /// @brief 远层只合并完整覆盖的单元。区域外缘逐点保留 L0 的高度与法线，避免邻区选层不同产生裂缝。
        bool reduce_region(const asset::MeshData &base,
            const std::vector<unsigned> &vertices,
            const std::array<Mask, 64> &masks,
            unsigned step,
            asset::MeshData &mesh) {
            mesh.surface_index = base.surface_index;
            mesh.normals.emplace();
            mesh.uvs.emplace();
            std::vector<unsigned> remap(base.positions.size(), UINT32_MAX);
            const auto vertex = [&](unsigned x, unsigned y) {
                const auto source = vertices[y * stride + x];
                auto &id = remap[source];
                if (id == UINT32_MAX) {
                    id = static_cast<unsigned>(mesh.positions.size());
                    mesh.positions.push_back(base.positions[source]);
                    mesh.normals->push_back((*base.normals)[source]);
                    mesh.uvs->push_back((*base.uvs)[source]);
                }
                return id;
            };
            for (unsigned y = 0; y < span_cells; y += step) {
                for (unsigned x = 0; x < span_cells; x += step) {
                    const auto &mask = masks[y / cells * 8 + x / cells];
                    const auto bits = ((1u << step) - 1) << (x % cells);
                    const auto first = mask[y % cells] & bits;
                    if (first && first != bits) {
                        return false;
                    }
                    for (unsigned j = 1; j < step; ++j) {
                        if ((mask[y % cells + j] & bits) != first) {
                            return false;
                        }
                    }
                    if (!first) {
                        continue;
                    }
                    const auto right = x + step, top = y + step;
                    const auto a = vertex(x, y), b = vertex(right, y), c = vertex(x, top), d = vertex(right, top);
                    if (x && y && right < span_cells && top < span_cells) {
                        mesh.triangles.push_back({a, b, c});
                        mesh.triangles.push_back({b, d, c});
                        continue;
                    }
                    // 只在外边插入中间点。由格心向四边展开，角格也不会生成退化三角形。
                    const auto center = vertex(x + step / 2, y + step / 2);
                    auto last = a;
                    const auto connect = [&](unsigned next) {
                        mesh.triangles.push_back({center, last, next});
                        last = next;
                    };
                    if (y == 0) {
                        for (unsigned i = 1; i < step; ++i) {
                            connect(vertex(x + i, y));
                        }
                    }
                    connect(b);
                    if (right == span_cells) {
                        for (unsigned i = 1; i < step; ++i) {
                            connect(vertex(right, y + i));
                        }
                    }
                    connect(d);
                    if (top == span_cells) {
                        for (unsigned i = 1; i < step; ++i) {
                            connect(vertex(right - i, top));
                        }
                    }
                    connect(c);
                    if (x == 0) {
                        for (unsigned i = 1; i < step; ++i) {
                            connect(vertex(x, top - i));
                        }
                    }
                    connect(a);
                }
            }
            return true;
        }
    }
    bool append_world_terrain(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        const asset::SceneTerrainTextureBindings &terrain,
        asset::SceneGeometry &scene,
        asset::AppearanceData *appearance,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *root = graph.model_layouts().features.root_for_extent(117, header.size);
        const auto *chunks = root ? root->child("chunks") : nullptr;
        if (!chunks || !chunks->element || !terrain.height_source || !terrain.high_lod_topology) {
            failure = {"unsupported_layout", "FF25 terrain requires a grid and height source"};
            return false;
        }
        const auto &layout = *chunks->element;
        const auto &wire = layout.wire;
        const auto &source = *terrain.height_source;
        std::vector<Triangle> triangles;
        if (!wire.fields.contains("terrain_levels") || source.banks.size() != 1 ||
            !grid(*terrain.high_lod_topology, triangles)) {
            failure = {
                "unsupported_layout", "FF25 terrain grid, coverage layout or height bank selection is unverified"};
            return false;
        }
        ff::ByteSpan bytes;
        if (!graph.bytes(header, bytes, failure)) {
            return false;
        }
        const auto data = bytes.subspan(chunks->offset, wire.size);
        const auto integer = [&](const char *name) {
            return ff::zone::decode<std::uint32_t>(data.subspan(wire.at(name), 4));
        };
        const auto scalar = [&](const char *name) {
            return ff::zone::decode<float>(data.subspan(wire.at(name), 4));
        };
        const auto levels = integer("terrain_levels"), depth = integer("coverage_depth"),
                   columns = integer("coverage_columns");
        const auto half = scalar("terrain_half_x"), cx = scalar("terrain_center_x"), cy = scalar("terrain_center_y");
        const auto &bank = source.banks.front();
        if (levels < 4 || levels > 7 || depth > 5 || columns != (1u << (levels - 4)) ||
            half != scalar("terrain_half_y") || cx != source.bounds_midpoint[0] || cy != source.bounds_midpoint[1] ||
            half != source.bounds_half_size[0] || half != source.bounds_half_size[1] || bank.extent[0] != 2 * half ||
            bank.extent[1] != 2 * half) {
            failure = {
                "unsupported_layout", "FF25 terrain coverage grid or VHM domain differs from supported terrain LODs"};
            return false;
        }
        const auto table = [&](const char *name, ff::ByteSpan &out) {
            const auto *field = layout.child(name);
            std::optional<ff::zone::View> view;
            if (!graph.resolve(header, chunks->offset + field->offset, view, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint32_t>(data.subspan(field->count_offset, 4));
            if ((view ? view->size : 0) != size_t(count) * field->stride) {
                failure = {"invalid_content", "FF25 terrain coverage table differs from declared length"};
                return false;
            }
            return !view || graph.bytes(*view, out, failure);
        };
        ff::ByteSpan roots, blocks;
        if (!table("field_88", roots) || !table("field_98", blocks)) {
            return false;
        }
        if (roots.size() != columns * columns * 2) {
            failure = {"invalid_content", "FF25 terrain coverage root grid has invalid dimensions"};
            return false;
        }
        const auto resolution = columns * 8 * cells;
        std::vector<asset::MeshData> meshes;
        // 每个一级区域共享边界顶点。只为有覆盖的三角形采样，区域之间用相同整数格坐标。
        std::vector<asset::SceneModel> models;
        // MP 08367C30：缩放距离小于父块宽度时细分。预览用参考视场和中性视图缩放近似运行时配置。
        constexpr float distance_scale = 127.f / (128.f * std::numbers::sqrt2_v<float>);
        const float patch_width = 2 * half / (columns * 8);
        for (unsigned region = 0; region < columns * columns; ++region) {
            const auto index = ff::zone::decode<std::uint16_t>(roots.subspan(region * 2, 2));
            if (index == 0xfffe) {
                continue;
            }
            asset::MeshData mesh;
            mesh.normals.emplace();
            mesh.uvs.emplace();
            std::vector<unsigned> vertices(stride * stride, UINT32_MAX);
            std::array<Mask, 64> masks;
            for (unsigned patch = 0; patch < 64; ++patch) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const unsigned x = patch % 8, y = patch / 8;
                auto &mask = masks[patch];
                if (!coverage(blocks, index, depth, x, y, mask)) {
                    failure = {
                        "invalid_content", "FF25 terrain contains an invalid coverage node or unsupported quadrant"};
                    return false;
                }
                for (const auto &tri : triangles) {
                    if (!(mask[tri.y] & (1u << tri.x))) {
                        continue;
                    }
                    auto &face = mesh.triangles.emplace_back();
                    for (unsigned i = 0; i < 3; ++i) {
                        const unsigned col = x * cells + tri.indices[i] % edge, row = y * cells + tri.indices[i] / edge;
                        auto &vertex = vertices[row * stride + col];
                        if (vertex == UINT32_MAX) {
                            const float u = float(region % columns * 8 * cells + col) / resolution;
                            const float v = float(region / columns * 8 * cells + row) / resolution;
                            float z;
                            asset::Vec3 normal;
                            if (!sample(source, u, v, z, normal, failure)) {
                                return false;
                            }
                            vertex = static_cast<unsigned>(mesh.positions.size());
                            mesh.positions.push_back({cx + (2 * u - 1) * half, cy + (2 * v - 1) * half, z});
                            mesh.normals->push_back(normal);
                            mesh.uvs->push_back({u, v});
                        }
                        face[i] = vertex;
                    }
                }
            }
            if (!mesh.triangles.empty()) {
                mesh.surface_index = region;
                auto &model = models.emplace_back();
                model.reference_vertical_fov_radians = std::numbers::pi_v<float> / 4;
                const auto first = meshes.size();
                meshes.push_back(std::move(mesh));
                for (unsigned step = 1; step <= 8; step *= 2) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (step > 1) {
                        asset::MeshData reduced;
                        if (!reduce_region(meshes[first], vertices, masks, step, reduced)) {
                            break;
                        }
                        meshes.push_back(std::move(reduced));
                    }
                    if (scene.meshes.size() > UINT32_MAX - meshes.size()) {
                        failure = {"invalid_content", "FF25 terrain exceeds scene mesh capacity"};
                        return false;
                    }
                    const auto id = static_cast<unsigned>(scene.meshes.size() + meshes.size() - 1);
                    model.lods.push_back({2 * step * patch_width / distance_scale, {id}});
                }
            }
        }
        if (meshes.empty()) {
            return true;
        }
        if (scene.material_keys.size() >= UINT32_MAX || scene.partitions.size() >= UINT32_MAX ||
            scene.models.size() > UINT32_MAX - models.size()) {
            failure = {"invalid_content", "FF25 terrain exceeds scene index capacity"};
            return false;
        }
        const auto slot = static_cast<unsigned>(scene.material_keys.size());
        scene.material_keys.emplace_back();
        if (appearance) {
            auto &binding = appearance->model_slots.emplace_back();
            binding.slot = slot;
            binding.diagnostic = asset::DataDiagnostic{
                "semantic_unknown", "FF25 terrain surface material selection is not reconstructed"};
        }
        const auto partition = static_cast<unsigned>(scene.partitions.size());
        scene.partitions.push_back({localization::Text("Terrain"), {}});
        constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        for (auto &mesh : meshes) {
            mesh.material_slot = slot;
            scene.meshes.push_back(std::move(mesh));
        }
        for (auto &model : models) {
            scene.model_instances.push_back({static_cast<unsigned>(scene.models.size()), partition, identity, {}});
            scene.models.push_back(std::move(model));
        }
        return true;
    }
}
