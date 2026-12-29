#include "world.hpp"
#include "material_evidence.hpp"
#include <qcodex/asset_readers/iw_fastfile/terrain.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace asset;
        using Pixel = std::array<float, 4>;
        using Tile = SourceScene::SurfaceTile;
        float unit(float x) {
            return std::clamp(x, 0.f, 1.f);
        }
        float linear(float x) {
            return x < .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f);
        }
        float encoded(float x) {
            return x < .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f / 2.4f) - .055f;
        }
        Vec3 normalized(Vec3 p) {
            const float len = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            if (len == 0) {
                return {0, 0, 1};
            }
            for (auto &v : p) {
                v /= len;
            }
            return p;
        }
        /// @brief 按选中层解码二维来源，使用原始数值，颜色传递由地形合成显式处理。
        struct Texture {
            unsigned w = 0, h = 0;
            std::vector<std::uint8_t> bytes;
            bool load(const ImageData &data, diagnostics::Failure &failure, std::stop_token stop) {
                if (!data.selected_mip || *data.selected_mip >= 32 || data.native_payload().empty()) {
                    failure = {"invalid_image", "Terrain texture has no selected mip"};
                    return false;
                }
                w = std::max(1u, data.width >> *data.selected_mip);
                h = std::max(1u, data.height >> *data.selected_mip);
                image::SurfaceLayout layout;
                image::PixelBuffer pixels;
                if (!image::surface_layout(w, h, data.dxgi_format, layout, failure)) {
                    return false;
                }
                const std::span<const std::uint8_t> raw = data.native_payload();
                if (raw.size() < layout.slice_bytes) {
                    failure = {"invalid_image", "Truncated terrain page"};
                    return false;
                }
                return image::decode_surface({w, h, data.dxgi_format, raw.first(layout.slice_bytes), layout.row_bytes},
                           pixels,
                           failure,
                           stop) &&
                    image::display_rgba8(pixels.bytes, w, h, pixels.dxgi_format, bytes, failure, {}, stop);
            }
            Pixel at(unsigned x, unsigned y) const {
                Pixel p{};
                for (unsigned c = 0; c < 4; ++c) {
                    p[c] = bytes[4 * ((y % h) * w + x % w) + c] / 255.f;
                }
                return p;
            }
            Pixel sample(float u, float v) const {
                const float x = (u - std::floor(u)) * w + w - .5f, y = (v - std::floor(v)) * h + h - .5f;
                const auto a = at(unsigned(x), unsigned(y)), b = at(unsigned(x) + 1, unsigned(y)),
                           c = at(unsigned(x), unsigned(y) + 1), d = at(unsigned(x) + 1, unsigned(y) + 1);
                Pixel out{};
                for (int i = 0; i < 4; ++i) {
                    out[i] = std::lerp(std::lerp(a[i], b[i], x - std::floor(x)),
                        std::lerp(c[i], d[i], x - std::floor(x)),
                        y - std::floor(y));
                }
                return out;
            }
        };
        struct Sample {
            Vec3 color{}, normal{};
            float gloss = 0, ao = 0;
        };
        Vec3 unpack(Pixel p, unsigned control, float &gloss) {
            gloss = (p[0] * (control & 255) + ((control >> 8) & 255)) / 255.f;
            const float scale = ((control >> 16) & 255) / 255.f;
            const float x = (p[1] + p[3] - 1) * scale, y = (p[1] - p[3]) * scale;
            return normalized({x, y, 1 - std::abs(x) - std::abs(y)});
        }
        /// @brief 对应 FF terrain.hlsl 的高度页、裁洞和四邻域图层求值。仅保留当前批次访问的虚拟纹理页。
        struct TerrainBake {
            const SceneTerrainTextureBindings &terrain;
            const SceneTerrainHeightSource &height;
            const SceneVirtualTextureSource *vt;
            std::vector<unsigned> words;
            std::vector<Texture> textures;
            std::map<unsigned, std::pair<Texture, Texture>> pages;
            unsigned side = 0, grid = 0, vt_side = 0;
            std::size_t layers = 0;
            std::uint64_t missing = 0;
            std::vector<const SceneTerrainDecalPlacement *> decals;
            bool covered(unsigned x, unsigned y) const {
                const auto addr = words[2 + (y / 32) * side + x / 32];
                if (addr <= 1) {
                    return addr == 0;
                }
                return ((words[addr + y % 32] & ~words[addr + 32 + y % 32]) & (1u << (x % 32))) != 0;
            }
            const Texture *texture(std::optional<std::uint16_t> index) const {
                return index && *index < textures.size() && textures[*index].w ? &textures[*index] : nullptr;
            }
            bool init(diagnostics::Failure &failure, std::stop_token stop) {
                const auto &raw = *terrain.coverage;
                if (raw.provider_id != "iw_fastfile" || raw.format != iw_fastfile::terrain_mask_format ||
                    raw.version != 2 || raw.bytes.size() < 8 || raw.bytes.size() % 4 || height.banks.empty() ||
                    !height.valid() || !terrain.valid()) {
                    failure = {"unsupported_layout", "Invalid FF map height or coverage"};
                    return false;
                }
                words.resize(raw.bytes.size() / 4);
                std::memcpy(words.data(), raw.bytes.data(), raw.bytes.size());
                side = words[0];
                if (!std::has_single_bit(side) || side > 1024 || words.size() < 2 + side * side) {
                    failure = {"invalid_content", "Invalid terrain coverage dimensions"};
                    return false;
                }
                layers = 2 + side * side;
                for (unsigned i = 2; i < 2 + side * side; ++i) {
                    if (words[i] > 1) {
                        if (words[i] != layers || layers + 64 > words.size()) {
                            failure = {"invalid_content", "Invalid map cutout address"};
                            return false;
                        }
                        layers += 64;
                    }
                }
                if (layers + terrain.layers.size() * iw_fastfile::terrain_layer_words +
                        terrain.projected_decals.size() !=
                    words.size()) {
                    failure = {"invalid_content", "Invalid AVT layer address"};
                    return false;
                }
                grid = side * 32;
                if (vt && vt->valid() && !vt->sets.empty() &&
                    vt->sets[0].selector == std::array<std::uint8_t, 2>{255, 0}) {
                    vt_side = 1;
                    while (vt_side < 1024 && (vt_side * vt_side * 4 - 1) / 3 < vt->sets[0].pages.size()) {
                        vt_side *= 2;
                    }
                    if ((vt_side * vt_side * 4 - 1) / 3 != vt->sets[0].pages.size()) {
                        vt_side = 0;
                    }
                }
                textures.resize(terrain.surface_textures.size());
                for (unsigned i = 0; i < textures.size(); ++i) {
                    const auto &input = terrain.surface_textures[i];
                    if (input && !input->diagnostic && !textures[i].load(*input, failure, stop)) {
                        return false;
                    }
                }
                return true;
            }
            bool vertex(unsigned x, unsigned y, Vec3 &pos, Vec3 &normal) const {
                const auto &bank = height.banks.front();
                const float u = float(x) / grid, v = float(y) / grid, width = height.bounds_half_size[0] * 2;
                for (unsigned n = 1u << (bank.levels - 1); n; n >>= 1) {
                    const unsigned col = unsigned(u * n), row = unsigned(v * n);
                    for (unsigned d = 0; d < 4; ++d) {
                        const auto a = col - (d & 1), b = row - (d >> 1);
                        if (a >= n || b >= n || u * n - a > 1 || v * n - b > 1) {
                            continue;
                        }
                        const auto id = bank.nodes[(n * n - 1) / 3 + b * n + a];
                        if (!id || height.pages[*id].diagnostic) {
                            continue;
                        }
                        if (n > 1 && bank.nodes[((n / 2) * (n / 2) - 1) / 3 + b / 2 * (n / 2) + a / 2] == id) {
                            continue;
                        }
                        const auto &p = height.pages[*id];
                        if (n > 1 && p.width != 260) {
                            continue;
                        }
                        const float size = n > 1 ? 256.f : float(p.width - 1);
                        const float px = (u * n - a) * size + (n > 1 ? 2 : 0),
                                    py = (v * n - b) * size + (n > 1 ? 2 : 0);
                        const auto z = [&](int dx, int dy) {
                            const auto get = [&](int i, int j) {
                                const auto at = 2 *
                                    (std::size_t(std::clamp(int(py) + dy + j, 0, int(p.width) - 1)) * p.width +
                                        std::clamp(int(px) + dx + i, 0, int(p.width) - 1));
                                return float(p.texels[at] + 256 * p.texels[at + 1]);
                            };
                            return height.height_bias +
                                height.height_scale *
                                std::lerp(std::lerp(get(0, 0), get(1, 0), px - int(px)),
                                    std::lerp(get(0, 1), get(1, 1), px - int(px)),
                                    py - int(py)) /
                                65535.f;
                        };
                        pos = {height.bounds_midpoint[0] + (u - .5f) * width,
                            height.bounds_midpoint[1] + (v - .5f) * width,
                            z(0, 0)};
                        normal = normalized({z(-1, 0) - z(1, 0), z(0, -1) - z(0, 1), 2 * width / (n * size)});
                        return true;
                    }
                }
                return false;
            }
            void overlay(float x, float y, Sample &out) const {
                for (const auto *d : decals) {
                    const auto &u = d->half_axis_u, &v = d->half_axis_v;
                    float det = u[0] * v[1] - u[1] * v[0], dx = x - d->center[0], dy = y - d->center[1];
                    if (std::abs(det) < 1e-8f) {
                        continue;
                    }
                    float s = .5f + (dy * u[0] - dx * u[1]) * (d->flip_u ? -.5f : .5f) / det,
                          t = .5f + (dx * v[1] - dy * v[0]) * (d->flip_v ? -.5f : .5f) / det;
                    if (!(s >= 0 && s <= 1 && t >= 0 && t <= 1)) {
                        continue;
                    }
                    const auto &slots = terrain.projected_decals[d->definition];
                    auto color = texture(slots[0]), mask = texture(slots[2]);
                    if (!color || !mask) {
                        continue;
                    }
                    float a = unit(mask->sample(s, t)[0] * (d->tint[3] ? d->tint[3] : 1.f));
                    auto c = color->sample(s, t);
                    for (auto &value : c) {
                        value = linear(value);
                    }
                    float gray = 2.5f * (c[0] * .2126f + c[1] * .7152f + c[2] * .0722f);
                    for (int i = 0; i < 3; ++i) {
                        out.color[i] = linear(std::lerp(encoded(out.color[i]),
                            encoded(unit(std::lerp(gray, c[i], d->saturation) * d->tint[i])),
                            a));
                    }
                    if (auto normal = texture(slots[1])) {
                        auto p = normal->sample(s, t);
                        float gloss;
                        auto n =
                            unpack(p, words[words.size() - terrain.projected_decals.size() + d->definition], gloss);
                        const auto axis = normalized({-u[1] / det, u[0] / det, 0});
                        float nx = n[0] * (d->flip_u ? -1 : 1), ny = n[1] * (d->flip_v ? -1 : 1);
                        n[0] = nx * axis[0] + ny * axis[1];
                        n[1] = nx * axis[1] - ny * axis[0];
                        for (int i = 0; i < 3; ++i) {
                            out.normal[i] = std::lerp(out.normal[i], n[i], a);
                        }
                        out.gloss = std::lerp(out.gloss, gloss, a);
                        out.ao = std::lerp(out.ao, p[2], a);
                    }
                }
            }
            bool evaluate(float x, float y, Sample &out, diagnostics::Failure &failure, std::stop_token stop) {
                if (vt_side) {
                    float u = (x - vt->minimum[0]) / vt->extent[0], v = (y - vt->minimum[1]) / vt->extent[1];
                    for (unsigned n = vt_side; n && u >= 0 && v >= 0 && u <= 1 && v <= 1; n >>= 1) {
                        unsigned col = std::min(n - 1, unsigned(u * n)), row = std::min(n - 1, unsigned(v * n)),
                                 index = (n * n - 1) / 3 + row * n + col;
                        const auto &pair = vt->sets[0].pages[index][0].decoded_layers;
                        if (pair.size() < 2 || !pair[0] || !pair[1] || pair[0]->width != 260 || pair[1]->width != 260) {
                            continue;
                        }
                        auto &page = pages[index];
                        if (!page.first.w &&
                            (!page.first.load(*pair[0], failure, stop) || !page.second.load(*pair[1], failure, stop))) {
                            return false;
                        }
                        float px = (u * n - col) * 256 + 2, py = (v * n - row) * 256 + 2, fx = px - int(px),
                              fy = py - int(py), sum = 0;
                        for (unsigned i = 0; i < 4; ++i) {
                            unsigned a = unsigned(px) + (i & 1), b = unsigned(py) + (i >> 1);
                            float weight = (i & 1 ? fx : 1 - fx) * (i & 2 ? fy : 1 - fy);
                            auto id = unsigned(page.second.at(a, b)[0] * 255 + .5f);
                            if (id == 255) {
                                id = 0;
                            }
                            if (id >= terrain.layers.size() || !weight) {
                                continue;
                            }
                            const auto &slots = terrain.layers[id];
                            auto color = texture(slots[0]);
                            if (!color) {
                                continue;
                            }
                            const auto p = words.data() + layers + id * iw_fastfile::terrain_layer_words;
                            auto param = [&](int j) {
                                return std::bit_cast<float>(p[j]);
                            };
                            float s = x * param(0) + y * param(1), t = x * param(4) + y * param(5);
                            if (!std::isfinite(s) || !std::isfinite(t)) {
                                continue;
                            }
                            auto tint = page.first.at(a, b), c = color->sample(s, t);
                            Vec3 slope{0, 0, 1};
                            float ao = 1, g = 0;
                            if (auto normal = texture(slots[1])) {
                                auto packed = normal->sample(s, t);
                                auto local = unpack(packed, p[21], g);
                                if (param(9) > 0) {
                                    slope = {(local[0] * param(0) + local[1] * param(4)) / param(9),
                                        (local[0] * param(1) + local[1] * param(5)) / param(9),
                                        local[2]};
                                }
                                ao = packed[2];
                            }
                            for (int j = 0; j < 3; ++j) {
                                out.color[j] += weight * linear(unit(c[j] * std::lerp(2 * tint[j], 1.f, c[j])));
                                out.normal[j] += weight * slope[j];
                            }
                            out.gloss += weight * g;
                            out.ao += weight * ao;
                            sum += weight;
                        }
                        if (sum > 0) {
                            for (int j = 0; j < 3; ++j) {
                                out.color[j] /= sum;
                                out.normal[j] /= sum;
                            }
                            out.gloss /= sum;
                            out.ao /= sum;
                            overlay(x, y, out);
                            return true;
                        }
                        break;
                    }
                }
                ++missing;
                out = {{.18f, .18f, .18f}, {0, 0, 1}, 0, 1};
                return true;
            }
            bool bake(Tile &tile,
                unsigned left,
                unsigned top,
                unsigned size,
                diagnostics::Failure &failure,
                std::stop_token stop) {
                const float step = height.bounds_half_size[0] * 2 / grid;
                const float x0 = height.bounds_midpoint[0] - height.bounds_half_size[0] + left * step,
                            y0 = height.bounds_midpoint[1] - height.bounds_half_size[0] + top * step;
                decals.clear();
                if (terrain.projected_decal_regions) {
                    for (const auto &region : *terrain.projected_decal_regions) {
                        for (const auto &d : region.groups[0].placements) {
                            if (d.page || d.blend_selector) {
                                continue;
                            }
                            const float rx = std::abs(d.half_axis_u[0]) + std::abs(d.half_axis_v[0]),
                                        ry = std::abs(d.half_axis_u[1]) + std::abs(d.half_axis_v[1]);
                            if (d.center[0] + rx >= x0 && d.center[0] - rx <= x0 + size * step &&
                                d.center[1] + ry >= y0 && d.center[1] - ry <= y0 + size * step) {
                                decals.push_back(&d);
                            }
                        }
                    }
                }
                pages.clear();

                auto put = [](auto &dst, float r, float g, float b) {
                    for (float c : {r, g, b, 1.f}) {
                        dst.push_back(std::uint8_t(unit(c) * 255 + .5f));
                    }
                };
                for (unsigned y = 0; y < tile.edge; ++y) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    for (unsigned x = 0; x < tile.edge; ++x) {
                        Sample s;
                        if (!evaluate(x0 + x * size * step / (tile.edge - 1),
                                y0 + y * size * step / (tile.edge - 1),
                                s,
                                failure,
                                stop)) {
                            return false;
                        }
                        put(tile.color, encoded(s.color[0]), encoded(s.color[1]), encoded(s.color[2]));
                        auto n = normalized(s.normal);
                        put(tile.normal, .5f + .5f * n[0], .5f - .5f * n[1], .5f + .5f * n[2]);
                        put(tile.roughness, 1 - s.gloss, 1 - s.gloss, 1 - s.gloss);
                        put(tile.occlusion, s.ao, s.ao, s.ao);
                    }
                }
                return true;
            }
        };
    }
    bool prepare_map_surfaces(SourceScene &result, diagnostics::Failure &failure, std::stop_token stop) {
        for (unsigned i = 0; i < result.appearance->materials.size(); ++i) {
            auto &m = result.appearance->materials[i];
            material_evidence::MaterialSnapshot raw;
            if (!material_evidence::read(m.payload, raw, failure)) {
                return false;
            }
            const auto unique_texture = [&](unsigned resource) {
                std::optional<unsigned> image;
                for (const auto &binding : raw.texture_bindings) {
                    if (binding.resource != resource) {
                        continue;
                    }
                    if (binding.image_slot >= m.texture_slots.size()) {
                        return std::optional<unsigned>{};
                    }
                    auto value = m.texture_slots[binding.image_slot].image;
                    if (!value || (image && image != value)) {
                        return std::optional<unsigned>{};
                    }
                    image = value;
                }
                return image;
            };
            m.base_color = unique_texture(71);
            // 与来源图集布局逐段核对。R44 只提供静态颜色，不重放视角驱动的帧选择。
            if (!m.base_color && raw.gpu_layout && raw.gpu_layout->matches_header.value_or(false)) {
                const auto &layout = *raw.gpu_layout;
                const auto has = [&](std::string_view kind, unsigned resource, std::uint64_t offset) {
                    return std::ranges::any_of(layout.binding_offsets, [&](const auto &binding) {
                        return binding.kind == kind && binding.resource == resource && binding.offset == offset;
                    });
                };
                if (layout.layer_stride == 4 && layout.layer_count == 1 && has("constant", 61, 40) &&
                    has("constant", 62, 56) && has("texture", 44, layout.prefix_textures_offset) &&
                    has("texture", 76, layout.first_layer_offset)) {
                    m.base_color = unique_texture(44);
                }
            }
            if (raw.techset_snapshot && raw.techset_snapshot->header.bytes.size() > 8 &&
                (raw.techset_snapshot->header.bytes[8] & 32) && raw.gpu_layout &&
                raw.gpu_layout->matches_header.value_or(false)) {
                const auto &masks = raw.techset_snapshot->masks;
                if (masks.size() >= 3 && (masks[1] & (1ull << 25)) && (masks[2] & (1ull << 32))) {
                    if (auto mask = unique_texture(74)) {
                        result.coverage_images.emplace(i, *mask);
                    }
                }
            }
        }
        auto &scene = result.scene;
        const auto &t = scene.terrain_texture_bindings;
        if (!t || !t->enabled) {
            return true;
        }
        if (!t->height_source || !t->coverage || !t->high_lod_topology ||
            t->high_lod_topology->vertices_per_patch != 1089 ||
            t->high_lod_topology->indices.size() != 6144ull * t->high_lod_topology->patch_count) {
            scene.diagnostics.push_back(
                {"unsupported_layout", "Terrain is missing a verified height, coverage or topology source"});
            return true;
        }
        TerrainBake bake{*t, *t->height_source, scene.virtual_texture ? &*scene.virtual_texture : nullptr};
        if (!bake.init(failure, stop)) {
            return false;
        }
        const auto partition = unsigned(scene.partitions.size());
        scene.partitions.push_back({"Terrain", {}});
        const auto &indices = t->high_lod_topology->indices;
        const unsigned size = std::min(512u, bake.grid);
        std::vector<bool> occupied(bake.side * bake.side);
        const auto &height = bake.height;
        const float block = height.bounds_half_size[0] * 2 / bake.side;
        const unsigned tiles = bake.grid / size;
        std::vector<unsigned> density(tiles * tiles);
        for (const auto &placement : scene.model_instances) {
            const auto &m = placement.transform;
            const float px = (m[12] - height.bounds_midpoint[0]) / block + bake.side * .5f,
                        py = (m[13] - height.bounds_midpoint[1]) / block + bake.side * .5f;
            if (px >= 0 && px < bake.side && py >= 0 && py < bake.side) {
                occupied[unsigned(py) * bake.side + unsigned(px)] = true;
                ++density[(unsigned(py) * 32 / size) * tiles + unsigned(px) * 32 / size];
            }
        }
        const auto dense = [&](unsigned x, unsigned y) {
            if (x >= bake.side || y >= bake.side) {
                return false;
            }
            const auto index = y * bake.side + x;
            return bake.grid <= 1024 || occupied[index] || bake.words[2 + index] > 1;
        };
        unsigned skipped = 0;
        for (unsigned y = 0; y < bake.grid; y += size) {
            for (unsigned x = 0; x < bake.grid; x += size) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                unsigned detail = 0;
                MeshData mesh;
                mesh.uv_layers.resize(1);
                mesh.normals.emplace();
                std::vector<unsigned> lookup((size + 1) * (size + 1), UINT32_MAX);
                for (unsigned j = 0; j < size; j += 32) {
                    for (unsigned i = 0; i < size; i += 32) {
                        if (bake.words[2 + ((y + j) / 32) * bake.side + (x + i) / 32] == 1) {
                            continue;
                        }
                        const auto px = (x + i) / 32, py = (y + j) / 32;
                        const auto emit = [&](unsigned a, unsigned b, unsigned c) {
                            std::array<unsigned, 3> face{a, b, c};
                            bool complete = true;
                            for (auto &v : face) {
                                unsigned dx = i + v % 33, dy = j + v / 33;
                                auto &id = lookup[dy * (size + 1) + dx];
                                if (id == UINT32_MAX) {
                                    Vec3 pos, normal;
                                    if (!bake.vertex(x + dx, y + dy, pos, normal)) {
                                        complete = false;
                                        break;
                                    }
                                    id = unsigned(mesh.positions.size());
                                    mesh.positions.push_back(pos);
                                    mesh.normals->push_back(normal);
                                    mesh.uv_layers.front().push_back({float(dx) / size, float(dy) / size});
                                }
                                v = id;
                            }
                            if (complete) {
                                mesh.triangles.push_back(face);
                            } else {
                                ++skipped;
                            }
                        };
                        if (dense(px, py)) {
                            ++detail;
                            for (unsigned k = 0; k < 6144; k += 3) {
                                unsigned a = indices[k], b = indices[k + 1], c = indices[k + 2];
                                if (!bake.covered(
                                        x + i + std::min({a % 33, b % 33, c % 33}), y + j + std::min({a, b, c}) / 33)) {
                                    continue;
                                }
                                if ((int(b % 33) - int(a % 33)) * (int(c / 33) - int(a / 33)) <
                                    (int(b / 33) - int(a / 33)) * (int(c % 33) - int(a % 33))) {
                                    std::swap(b, c);
                                }
                                emit(a, b, c);
                            }
                            continue;
                        }
                        // 无裁洞远景使用八格步长，与精细块相接的一边仍沿原生边逐顶点缝合。
                        for (unsigned row = 0; row < 32; row += 8) {
                            for (unsigned col = 0; col < 32; col += 8) {
                                unsigned a = row * 33 + col, b = a + 8, c = b + 264, d = a + 264, center = a + 136;
                                const auto edge = [&](int first, int delta, bool split) {
                                    const int step = split ? 1 : 8;
                                    for (int q = 0; q < 8; q += step) {
                                        emit(center, first + q * delta, first + (q + step) * delta);
                                    }
                                };
                                edge(a, 1, !row && dense(px, py - 1));
                                edge(b, 33, col == 24 && dense(px + 1, py));
                                edge(c, -1, row == 24 && dense(px, py + 1));
                                edge(d, -33, !col && dense(px - 1, py));
                            }
                        }
                    }
                }
                if (mesh.triangles.empty()) {
                    continue;
                }
                mesh.material_slot = unsigned(scene.material_keys.size());
                scene.material_keys.push_back(std::format("Terrain_{}_{}", x, y));
                auto &tile = result.surface_tiles.emplace_back();
                tile.slot = mesh.material_slot;
                // 纹理分辨率随真实放置密度分配；稀疏远景不按近景精度铺满全域。
                const auto count = density[y / size * tiles + x / size];
                tile.edge = count >= 256 ? 2048u : count >= 32 ? 1024u : detail >= 16 ? 512u : 256u;
                if (!bake.bake(tile, x, y, size, failure, stop)) {
                    return false;
                }
                scene.instances.push_back(
                    {unsigned(scene.meshes.size()), partition, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}});
                scene.meshes.push_back(std::move(mesh));
            }
        }
        if (skipped || bake.missing) {
            scene.diagnostics.push_back({"missing_terrain_data",
                std::format(
                    "Terrain skipped {} faces and used neutral fallback for {} texels", skipped, bake.missing)});
        }
        return true;
    }
}
