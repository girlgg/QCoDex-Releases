#include "map_decals.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/image/pixels.hpp>
#include <cmath>
#include <format>
#include <map>
namespace qcodex::exporting::detail::map_package {
    namespace {
        using namespace asset;
        constexpr unsigned edge = DecalAtlas::edge, cell_size = edge / 8;
        float saturate(float v) {
            return std::clamp(v, 0.f, 1.f);
        }
        float dot(Vec3 a, Vec3 b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }
        Vec3 difference(Vec3 a, Vec3 b) {
            return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        }
        struct Point {
            Vec3 pos, local;
        };
        struct Receiver {
            const MeshData *mesh;
            SceneTransform transform;
            SceneProjectionBounds bounds;
            Vec3 position(unsigned i) const {
                const auto &m = transform;
                const auto &p = mesh->positions[i];
                Vec3 v{};
                for (int j = 0; j < 3; ++j) {
                    v[j] = m[j] * p[0] + m[j + 4] * p[1] + m[j + 8] * p[2] + m[j + 12];
                }
                return v;
            }
        };
        /// @brief 按投影盒的六个平面裁剪接收三角形，位置和投影坐标同时插值。
        void clip(
            const SceneDecalProjection &v, const std::array<Vec3, 3> &tri, MeshData &mesh, unsigned cell, float bias) {
            auto a = difference(tri[1], tri[0]), b = difference(tri[2], tri[0]);
            Vec3 normal{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
            if (dot(normal, v.facing) <= 0) {
                return;
            }
            const float len = std::sqrt(dot(normal, normal));
            for (auto &value : normal) {
                value /= len;
            }
            std::array<Point, 12> polygon{}, next{};
            unsigned count = 3;
            for (int i = 0; i < 3; ++i) {
                polygon[i].pos = tri[i];
                for (int j = 0; j < 3; ++j) {
                    auto &r = v.projection_rows[j];
                    polygon[i].local[j] = dot({r[0], r[1], r[2]}, tri[i]) + r[3];
                }
            }
            for (int plane = 0; plane < 6; ++plane) {
                unsigned size = 0;
                auto distance = [&](const Point &p) {
                    auto value = p.local[plane / 2];
                    return plane % 2 ? 1 - value : value + (plane == 4 ? 1 : 0);
                };
                for (unsigned i = 0; i < count; ++i) {
                    auto &p = polygon[i], &q = polygon[(i + 1) % count];
                    float x = distance(p), y = distance(q);
                    if (x >= 0) {
                        next[size++] = p;
                    }
                    if ((x < 0 && y > 0) || (x > 0 && y < 0)) {
                        auto &r = next[size++];
                        for (int j = 0; j < 3; ++j) {
                            r.pos[j] = std::lerp(p.pos[j], q.pos[j], x / (x - y));
                            r.local[j] = std::lerp(p.local[j], q.local[j], x / (x - y));
                        }
                    }
                }
                if (size < 3) {
                    return;
                }
                polygon = next;
                count = size;
            }
            const unsigned start = unsigned(mesh.positions.size());
            for (unsigned i = 0; i < count; ++i) {
                auto p = polygon[i];
                for (int j = 0; j < 3; ++j) {
                    p.pos[j] += bias * normal[j];
                }
                mesh.positions.push_back(p.pos);
                mesh.normals->push_back(normal);
                mesh.uv_layers.front().push_back({(cell % 8 * cell_size + 1.5f + p.local[0] * (cell_size - 3)) / edge,
                    (cell / 8 * cell_size + 1.5f + p.local[1] * (cell_size - 3)) / edge});
                if (i >= 2) {
                    const auto &uv = mesh.uv_layers.front();
                    const auto &a0 = uv[start], &a1 = uv[start + i - 1], &a2 = uv[start + i];
                    const float area = (a1[0] - a0[0]) * (a2[1] - a0[1]) - (a2[0] - a0[0]) * (a1[1] - a0[1]);
                    // 裁剪边界可能恰好落在一个顶点，或接收面几乎垂直于投影面。
                    if (std::abs(area) > 1e-10f && mesh.positions[start] != p.pos &&
                        mesh.positions[start + i - 1] != p.pos &&
                        mesh.positions[start] != mesh.positions[start + i - 1]) {
                        mesh.triangles.push_back({start, start + i - 1, start + i});
                    }
                }
            }
        }
        struct Plane {
            unsigned width = 0, height = 0;
            std::vector<std::uint8_t> pixels;
            bool load(const ImageData &image, diagnostics::Failure &failure, std::stop_token stop) {
                if (!image.selected_mip || *image.selected_mip >= 32) {
                    failure = {"invalid_image", "Missing decal mip"};
                    return false;
                }
                width = std::max(1u, image.width >> *image.selected_mip);
                height = std::max(1u, image.height >> *image.selected_mip);
                std::size_t bytes;
                if (!image::encoded_size(width, height, image.dxgi_format, bytes, failure)) {
                    return false;
                }
                if (image.native_payload().size() < bytes) {
                    failure = {"invalid_image", "Truncated decal image"};
                    return false;
                }
                return image::display_rgba8(std::span(image.native_payload()).first(bytes),
                    width,
                    height,
                    image.dxgi_format,
                    pixels,
                    failure,
                    {},
                    stop);
            }
            const std::uint8_t *at(const std::array<Vec3, 2> &uv, Vec3 p, bool wrap) const {
                const auto axis = [&](float s, unsigned size) {
                    return std::min(size - 1, unsigned((wrap ? s - std::floor(s) : saturate(s)) * size));
                };
                return pixels.data() + 4 * (axis(dot(uv[1], p), height) * width + axis(dot(uv[0], p), width));
            }
        };
        void paint(DecalAtlas &atlas,
            unsigned cell,
            const SceneDecalProjection &v,
            const SceneDecalImages &images,
            const Plane &color,
            const Plane &mask,
            const Plane &coverage,
            const Plane *modulation) {
            for (unsigned y = 0; y < cell_size; ++y) {
                for (unsigned x = 0; x < cell_size; ++x) {
                    Vec3 p{saturate((float(x) - 1) / (cell_size - 3)), saturate((float(y) - 1) / (cell_size - 3)), 1};
                    auto c = color.at(v.surface_uv, p, true);
                    float value = mask.at(v.mask_uv, p, false)[0] / 255.f;
                    float m =
                        saturate((value - v.mask_range[0]) * v.mask_range[2] / (v.mask_range[1] - v.mask_range[0]));
                    float alpha = m * v.opacity * coverage.at(v.surface_uv, p, false)[0] / 255.f;
                    for (int j = 0; j < 2; ++j) {
                        alpha *= saturate((std::abs(2 * p[j] - 1) - 1) * v.edge_fade[j]);
                    }
                    float mod = modulation ? modulation->at(v.surface_uv, p, false)[0] / 255.f : 1.f;
                    unsigned at = 4 * ((cell / 8 * cell_size + y) * edge + cell % 8 * cell_size + x);
                    for (unsigned j = 0; j < 3; ++j) {
                        const float tint = images.modulation_color[j];
                        atlas.color[at + j] = std::uint8_t(c[j] * std::sqrt(std::lerp(1.f, tint * tint, mod)) + .5f);
                        atlas.mask[at + j] = std::uint8_t(saturate(alpha) * 255 + .5f);
                    }
                    atlas.color[at + 3] = atlas.mask[at + 3] = 255;
                }
            }
        }
    }
    bool project_decals(SceneGeometry &scene,
        std::vector<DecalAtlas> &atlases,
        std::vector<Projection> &records,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (scene.decals.empty()) {
            return true;
        }
        std::vector<Receiver> receivers;
        auto add = [&](unsigned index, const SceneTransform &m) {
            const auto &mesh = scene.meshes[index];
            if (mesh.positions.empty()) {
                return;
            }
            Receiver r{&mesh, m};
            r.bounds.min = r.bounds.max = r.position(0);
            for (unsigned i = 1; i < mesh.positions.size(); ++i) {
                const auto p = r.position(i);
                for (int j = 0; j < 3; ++j) {
                    r.bounds.min[j] = std::min(r.bounds.min[j], p[j]);
                    r.bounds.max[j] = std::max(r.bounds.max[j], p[j]);
                }
            }
            receivers.push_back(r);
        };
        for (const auto &item : scene.instances) {
            add(item.mesh_index, item.transform);
        }
        for (const auto &item : scene.model_instances) {
            for (const auto &lod : scene.models[item.model_index].lods) {
                if (lod.meshes.empty()) {
                    continue;
                }
                for (auto index : lod.meshes) {
                    add(index, item.transform);
                }
                break;
            }
        }
        std::vector<MeshData> meshes;
        unsigned used = 0, omitted = 0;
        for (const auto &zone : scene.decals) {
            std::map<const ImageData *, Plane> cache;
            auto find = [&](const AssetRef &ref, const Plane *&result) {
                const auto it = std::ranges::find(zone.textures, ref, &SceneDecalTexture::source);
                if (it == zone.textures.end() || !it->image) {
                    return true;
                }
                auto [entry, added] = cache.try_emplace(it->image.get());
                result = &entry->second;
                return !added || entry->second.load(*it->image, failure, stop);
            };
            for (const auto &v : zone.volumes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &images = zone.images[v.images];
                auto &record = records.emplace_back(Projection{zone.partition,
                    v.record_index,
                    images.material.asset_id,
                    v.projection_rows,
                    v.surface_uv,
                    v.mask_uv,
                    v.mask_range,
                    v.edge_fade,
                    v.facing,
                    v.opacity});
                const Plane *color = nullptr, *coverage = nullptr, *mask = nullptr, *mod = nullptr;
                if (!find(images.color_image, color) || !find(images.coverage_image, coverage) ||
                    !find(images.mask_image, mask) || !find(images.modulation_image, mod)) {
                    return false;
                }
                if (!color || !coverage || !mask) {
                    ++omitted;
                    continue;
                }
                const auto box = projection_bounds(v);
                if (meshes.size() <= used / 64) {
                    auto &mesh = meshes.emplace_back();
                    mesh.normals.emplace();
                    mesh.uv_layers.resize(1);
                }
                auto &mesh = meshes.back();
                auto before = mesh.triangles.size();
                for (const auto &r : receivers) {
                    bool outside = false;
                    for (int j = 0; j < 3; ++j) {
                        outside |= r.bounds.max[j] < box.min[j] || r.bounds.min[j] > box.max[j];
                    }
                    if (outside) {
                        continue;
                    }
                    for (const auto &face : r.mesh->faces()) {
                        std::array<Vec3, 3> tri{r.position(face[0]), r.position(face[1]), r.position(face[2])};
                        bool reject = false;
                        for (int j = 0; j < 3; ++j) {
                            if (std::max({tri[0][j], tri[1][j], tri[2][j]}) < box.min[j] ||
                                std::min({tri[0][j], tri[1][j], tri[2][j]}) > box.max[j]) {
                                reject = true;
                                break;
                            }
                        }
                        if (!reject) {
                            clip(v, tri, mesh, used % 64, scene.source_units_per_meter * .0005f);
                        }
                    }
                }
                if (mesh.triangles.size() == before) {
                    ++omitted;
                    continue;
                }
                if (used % 64 == 0) {
                    auto &atlas = atlases.emplace_back();
                    atlas.color.resize(edge * edge * 4);
                    atlas.mask.resize(edge * edge * 4);
                }
                record.atlas = int(used / 64);
                record.cell = int(used % 64);
                paint(atlases.back(), used % 64, v, images, *color, *mask, *coverage, mod);
                ++used;
            }
        }
        if (omitted) {
            scene.diagnostics.push_back({"unprojected_decal",
                std::format("{} static decals have no color, texture or receiving surface", omitted)});
        }
        if (!atlases.empty()) {
            auto partition = unsigned(scene.partitions.size());
            scene.partitions.push_back({"Decals", {}});
            for (unsigned i = 0; i < atlases.size(); ++i) {
                atlases[i].slot = meshes[i].material_slot = unsigned(scene.material_keys.size());
                scene.material_keys.push_back(std::format("Decals_{}", i));
                scene.instances.push_back(
                    {unsigned(scene.meshes.size()), partition, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}});
                scene.meshes.push_back(std::move(meshes[i]));
            }
        }
        return true;
    }
}
