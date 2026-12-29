#include "terrain.hpp"
#include "sun.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset_readers/iw_fastfile/terrain.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>
#include <unordered_map>

namespace qcodex::pipeline::ff {
    using namespace render;
    namespace {
        constexpr unsigned capacity = 4096;
        struct Patch {
            float x, y, width;
            unsigned id;
        };
        static_assert(sizeof(Patch) == 16);
        /// @brief 与 terrain.hlsl 的 TerrainParameters 保持列主序和 16 字节字段边界。
        struct Parameters {
            Matrix clip, model;
            std::array<float, 4> eye, domain, height, light, radiance;
            std::array<unsigned, 4> options;
        };
        static_assert(sizeof(Parameters) == 224);

        bool invalid(diagnostics::Failure &failure) {
            failure = {"ff_terrain_invalid", "Unsupported terrain coverage, grid or height page layout"};
            return false;
        }

        void buffer(
            ModelDraws &model, const std::string &id, VkBufferUsageFlags usage, std::span<const unsigned> words) {
            PassBuffer value;
            value.size = words.size_bytes();
            value.usage = usage;
            const auto bytes = std::as_bytes(words);
            value.initial.assign(bytes.begin(), bytes.end());
            model.plan.resources.push_back({id, std::move(value), true});
        }

        /// @brief 核对所有重复模板、单元对角线和 XY 绕序，GPU 只保留一个网格。
        bool indices(const asset::SceneTerrainPatchTopology &grid, std::vector<unsigned> &out) {
            constexpr unsigned count = 32 * 32 * 6;
            if (!grid.valid() || grid.vertices_per_patch != 1089 || grid.indices.size() != count * grid.patch_count) {
                return false;
            }
            for (size_t i = count; i < grid.indices.size(); ++i) {
                if (grid.indices[i] != grid.indices[i % count] + 1089 * (i / count)) {
                    return false;
                }
            }
            std::array<unsigned, 1024> corners{};
            for (unsigned i = 0; i < count; i += 3) {
                unsigned a = grid.indices[i], b = grid.indices[i + 1], c = grid.indices[i + 2];
                auto [x, right] = std::minmax({a % 33, b % 33, c % 33});
                auto [y, bottom] = std::minmax({a / 33, b / 33, c / 33});
                if (right != x + 1 || bottom != y + 1 || a == b || b == c || a == c) {
                    return false;
                }
                const auto missing = 4 * (y * 33 + x) + 68 - a - b - c;
                const unsigned bit = 1u << ((missing % 33 - x) + 2 * (missing / 33 - y));
                auto &mask = corners[y * 32 + x];
                if (mask & bit) {
                    return false;
                }
                mask |= bit;
                const auto cross = (int(b % 33) - int(a % 33)) * (int(c / 33) - int(a / 33)) -
                    (int(c % 33) - int(a % 33)) * (int(b / 33) - int(a / 33));
                if (cross < 0) {
                    std::swap(b, c);
                }
                out.insert(out.end(), {a, b, c});
            }
            return std::ranges::all_of(corners, [](unsigned bits) {
                return bits == 6 || bits == 9;
            });
        }

        /// @brief 选择整域一致的最高有效页层。丢失子页时整层回退，避免跨级取高的边缘断差。
        unsigned complete_level(const asset::SceneTerrainHeightSource &h, std::span<const unsigned> mask) {
            const auto empty = [&](unsigned side, unsigned i) {
                const auto grid = mask[0];
                if (grid < side) {
                    return false;
                }
                const auto span = grid / side;
                const auto first = 2 + i / side * span * grid + i % side * span;
                for (unsigned y = 0; y < span; ++y) {
                    for (unsigned x = 0; x < span; ++x) {
                        if (mask[first + y * grid + x] != 1) {
                            return false;
                        }
                    }
                }
                return true;
            };
            const auto &bank = h.banks.front();
            for (unsigned side = 1u << (bank.levels - 1); side; side /= 2) {
                if (side == 2 || side == 4 || side > 128) {
                    continue;
                }
                const auto first = (side * side - 1) / 3;
                bool full = true;
                for (unsigned i = 0; i < side * side; ++i) {
                    const auto id = bank.nodes[first + i];
                    if (!id && side > 1 && empty(side, i)) {
                        continue;
                    }
                    if (!id || h.pages[*id].diagnostic) {
                        full = false;
                        break;
                    }
                    if (side > 1) {
                        const auto parent = side / 2;
                        const auto ancestor =
                            bank.nodes[(parent * parent - 1) / 3 + (i / side / 2) * parent + i % side / 2];
                        if (ancestor == id || h.pages[*id].width != 260) {
                            full = false;
                            break;
                        }
                    }
                }
                if (full) {
                    return side;
                }
            }
            return 0;
        }
    }

    /// @brief 固定来源只在创建计划时处理，页数据按实际有效层上传一次。
    bool Terrain::prepare(
        ModelDraws &model, std::string shader, diagnostics::Failure &failure, std::stop_token cancel) {
        source = model.draft.source->terrain;
        if (!source) {
            return true;
        }
        if (!source->enabled || !source->coverage || !source->height_source || !source->high_lod_topology) {
            return invalid(failure);
        }
        const auto &payload = *source->coverage;
        const auto &h = *source->height_source;
        if (payload.provider_id != "iw_fastfile" || payload.format != asset_readers::iw_fastfile::terrain_mask_format ||
            payload.version != 2 || payload.bytes.size() > 4ull * (2 + 1024 * 1024 * 65) || payload.bytes.size() < 8 ||
            payload.bytes.size() % 4 || !h.valid() || h.banks.size() != 1 ||
            h.bounds_half_size[0] != h.bounds_half_size[1]) {
            return invalid(failure);
        }
        std::vector<unsigned> words(payload.bytes.size() / 4);
        std::memcpy(words.data(), payload.bytes.data(), payload.bytes.size());
        side = words[0];
        depth_limit = std::min(words[1], 4u);
        if (side < 8 || !std::has_single_bit(side) || side > 1024 || words[1] > 5 || words.size() < 2 + side * side) {
            return invalid(failure);
        }
        size_t offset = 2 + side * side;
        for (unsigned i = 2; i < 2 + side * side; ++i) {
            if (words[i] > 1) {
                if (words[i] != offset || offset + 64 > words.size()) {
                    return invalid(failure);
                }
                offset += 64;
            }
        }
        std::vector<unsigned> triangles;
        const auto layer_words = asset_readers::iw_fastfile::terrain_layer_words;
        if (offset + source->layers.size() * layer_words + source->projected_decals.size() != words.size() ||
            !indices(*source->high_lod_topology, triangles)) {
            return invalid(failure);
        }
        pages = complete_level(h, words);
        if (!pages) {
            return invalid(failure);
        }
        prefix = model.draft.prefix + "/terrain";
        buffer(model, prefix + "/indices", VK_BUFFER_USAGE_INDEX_BUFFER_BIT, triangles);
        if (!prepare_surface(model, std::span(words).subspan(offset), failure, cancel)) {
            return false;
        }
        if (has_surface) {
            shader.insert(0, "#define FF_TERRAIN_SURFACE 1\n");
        }
        words.resize(offset);
        buffer(model, prefix + "/coverage", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, words);
        coverage = std::move(words);
        std::vector<unsigned> lookup;
        std::unordered_map<std::uint64_t, unsigned> keys;
        PassImage image;
        const auto first = (pages * pages - 1) / 3;
        const unsigned rows = terrain_page_rows(pages * pages);
        unsigned count = 0;
        unsigned w = 0;
        for (unsigned i = 0; i < pages * pages; ++i) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto id = h.banks.front().nodes[first + i];
            page_ids.push_back(id.value_or(UINT32_MAX));
            if (!id) {
                lookup.push_back(UINT32_MAX);
                continue;
            }
            const auto &page = h.pages[*id];
            if (page.width < 2 || page.width > 4096 || (w && w != page.width)) {
                return invalid(failure);
            }
            w = page.width;
            const auto bytes = page.texels.size();
            if (page.stream_key) {
                const auto [entry, added] = keys.emplace(*page.stream_key, count);
                if (!added) {
                    const auto index = entry->second;
                    const auto &data = image.uploads[index / rows].data;
                    if (std::memcmp(data.data() + (index % rows) * bytes, page.texels.data(), bytes)) {
                        return invalid(failure);
                    }
                    lookup.push_back(terrain_page_address(index, rows));
                    continue;
                }
            }
            if (count % rows == 0) {
                auto &upload = image.uploads.emplace_back();
                upload.first_layer = count / rows;
                upload.data.resize(bytes * rows);
            }
            std::memcpy(image.uploads.back().data.data() + (count % rows) * bytes, page.texels.data(), bytes);
            lookup.push_back(terrain_page_address(count, rows));
            ++count;
        }
        if (!count) {
            return invalid(failure);
        }
        image.description = {
            {w, w * rows}, VK_FORMAT_R16_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        image.description.array_layers = static_cast<unsigned>(image.uploads.size());
        image.description.array_view = true;
        model.draft.result.updates->observations.terrain_page_side = pages;
        model.draft.result.updates->observations.terrain_page_layers = image.description.array_layers;
        image.required_features = VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT;
        model.plan.resources.push_back({prefix + "/height", std::move(image), true});
        buffer(model, prefix + "/pages", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, lookup);
        program = std::make_shared<const std::string>(std::move(shader));
        return true;
    }

    PassGraphics Terrain::draw(ModelDraws &model, const std::string &name, bool allocate) {
        PassGraphics pass;
        pass.source = {"ff/terrain.hlsl", program};
        pass.vertex = "terrain_vertex";
        pass.state.depth_test = true;
        pass.state.depth_write = true;
        pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
        pass.state.cull = VK_CULL_MODE_NONE;
        const auto params = name + "/params", instances = name + "/patches";
        if (allocate) {
            model.plan.resources.push_back(
                {params, PassBuffer{sizeof(Parameters), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT}});
            model.plan.resources.push_back(
                {instances, PassBuffer{capacity * sizeof(Patch), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}});
            auto &inputs = model.draft.result.execution.frame_inputs;
            inputs.push_back(params);
            inputs.push_back(instances);
        }
        pass.bindings = {{0, 200, params},
            {0, 201, instances},
            {0, 202, prefix + "/pages"},
            {0, 203, prefix + "/height"},
            {0, 204, prefix + "/coverage"}};
        auto &entry = pass.draws.emplace_back();
        entry.index_buffer = prefix + "/indices";
        entry.count = 6144;
        entry.instances = capacity;
        entry.uploaded_instances = {{instances, static_cast<unsigned>(sizeof(Patch))}};
        return pass;
    }

    void Terrain::shadow(ModelDraws &model, const std::string &map, unsigned size, bool clear, const Matrix *spot) {
        const auto name = map + "/terrain";
        shadows.push_back({name, spot ? std::optional(*spot) : std::nullopt});
        auto pass = draw(model, name, true);
        pass.extent = {size, size};
        pass.vertex = "terrain_caster";
        pass.fragment = "terrain_shadow";
        pass.state.depth_format = VK_FORMAT_D16_UNORM;
        pass.state.depth_bias_slope = -2;
        pass.depth = PassDepth{map, clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, 0};
        model.plan.passes.push_back({name, std::move(pass)});
    }

    void Terrain::camera(ModelDraws &model, bool depth, const std::string &resolve) {
        auto &draft = model.draft;
        const auto &id = draft.prefix;
        auto pass = draw(model, prefix, depth);
        pass.extent = draft.frame.extent;
        pass.state.samples = draft.frame.samples;
        const bool multi = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
        pass.state.sample_shading = multi;
        pass.state.depth_format = draft.depth_format;
        pass.state.stencil_format = draft.stencil ? draft.depth_format : VK_FORMAT_UNDEFINED;
        pass.depth = PassDepth{id + "/depth", VK_ATTACHMENT_LOAD_OP_LOAD, 0};
        const PassColor visibility{id + "/visibility", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}};
        if (depth) {
            pass.fragment = "terrain_depth";
            pass.state.colors = {{VK_FORMAT_R32G32B32A32_UINT}, {VK_FORMAT_R32G32_SFLOAT}};
            pass.colors = {visibility, {id + "/ff-receiver", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        } else {
            pass.fragment = "terrain_color";
            pass.state.depth_write = false;
            pass.state.depth_compare = VK_COMPARE_OP_EQUAL;
            pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}, {VK_FORMAT_R32G32B32A32_UINT}};
            pass.colors = {
                {id + (multi ? "/hdr-msaa" : "/hdr"), resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                visibility};
            pass.bindings.push_back({0, 117, id + "/ff-sun-visibility"});
            pass.bindings.insert(
                pass.bindings.end(), model.context.frame_bindings.begin(), model.context.frame_bindings.end());
            bind_lighting(pass, draft, true, has_transmission(draft));
            if (has_surface) {
                pass.bindings.push_back({0, 206, prefix + "/surface"});
                pass.bindings.push_back({0, 207, prefix + "/page-colors"});
                pass.bindings.push_back({0, 208, prefix + "/page-ids"});
                pass.bindings.push_back({0, 209, prefix + "/color"});
                pass.bindings.push_back({0, 210, prefix + "/color7"});
                pass.bindings.push_back({0, 211, prefix + "/nog"});
                pass.bindings.push_back({0, 212, prefix + "/wrap"});
                pass.bindings.push_back({0, 213, prefix + "/decal-mask"});
            }
        }
        model.plan.passes.push_back({prefix + (depth ? "/depth" : "/color"), std::move(pass)});
    }

    namespace {
        /// @brief 与 VS 同坐标和 UNORM 比例的视点高度估计。辅助场的 65534 编码不适用于 VHM。
        float sample(
            const asset::SceneTerrainHeightSource &h, std::span<const unsigned> ids, unsigned pages, float u, float v) {
            const auto x = std::min(unsigned(u * pages), pages - 1), y = std::min(unsigned(v * pages), pages - 1);
            const auto id = ids[y * pages + x];
            if (id == UINT32_MAX) {
                return h.bounds_midpoint[2];
            }
            const auto &p = h.pages[id];
            const auto w = p.width;
            const float a = pages == 1 ? u * (w - 1) : (u * pages - x) * 256 + 2;
            const float b = pages == 1 ? v * (w - 1) : (v * pages - y) * 256 + 2;
            const auto row = [&](unsigned j) {
                const auto at = [&](unsigned i) {
                    const auto k = 2 * (std::min(j, unsigned(w - 1)) * w + std::min(i, unsigned(w - 1)));
                    return float(p.texels[k] + 256 * p.texels[k + 1]);
                };
                return std::lerp(at(unsigned(a)), at(unsigned(a) + 1), a - std::floor(a));
            };
            return h.height_bias +
                h.height_scale * (std::lerp(row(unsigned(b)), row(unsigned(b) + 1), b - std::floor(b)) / 65535.f);
        }

        Matrix combine(const Matrix &clip, const Matrix &model) {
            Matrix result{};
            for (unsigned i = 0; i < 16; ++i) {
                for (unsigned j = 0; j < 4; ++j) {
                    result[i] += clip[4 * j + i % 4] * model[(i / 4) * 4 + j];
                }
            }
            return result;
        }

        /// @brief 同一齐次裁剪面之外才剔除，保留跨近平面和屏外投影体。
        bool visible(const Matrix &clip, const Patch &p, float z, float height) {
            unsigned outside = 63;
            for (unsigned i = 0; i < 8; ++i) {
                const float x = p.x + (i & 1 ? p.width : 0), y = p.y + (i & 2 ? p.width : 0),
                            h = z + (i & 4 ? height : 0);
                const auto coord = [&](unsigned j) {
                    return clip[j] * x + clip[j + 4] * y + clip[j + 8] * h + clip[j + 12];
                };
                const auto w = coord(3);
                outside &= (coord(0) < -w ? 1 : 0) | (coord(0) > w ? 2 : 0) | (coord(1) < -w ? 4 : 0) |
                    (coord(1) > w ? 8 : 0) | (coord(2) < 0 ? 16 : 0) | (coord(2) > w ? 32 : 0);
            }
            return outside == 0;
        }
    }

    float Terrain::elevation(const VisibilityView &view) const {
        const auto &h = *source->height_source;
        const auto half = h.bounds_half_size[0];
        const auto uv = [&](unsigned axis) {
            return std::clamp((view.source_eye[axis] - h.bounds_midpoint[axis] + half) / (2 * half), 0.f, 1.f);
        };
        return sample(h, page_ids, pages, uv(0), uv(1));
    }

    std::optional<SpatialBounds> Terrain::receivers(const VisibilityView &view) const {
        if (!source) {
            return {};
        }
        const auto &eye = view.source_eye;
        const auto ground = elevation(view);
        const auto width = 2 * source->height_source->bounds_half_size[0];
        const auto above = std::max(eye[2] - ground, 0.f);
        // 最小半径为一个常规块。升高相机时扩大接收范围，不把整张地图的边界用作近处投影跨度。
        const float radius = std::max(width / side, 2.f * above);
        return SpatialBounds{
            {eye[0] - radius, eye[1] - radius, ground - radius}, {eye[0] + radius, eye[1] + radius, ground + radius}};
    }

    /// @brief 各视图共享同一份距离细分，投影不依赖相机裁剪结果。
    bool Terrain::write(PassRenderer &execution,
        const VisibilityView &view,
        const SceneFrame &frame,
        const FrameSnapshot &snapshot,
        std::span<const Matrix> sun,
        ViewObservations &observations,
        diagnostics::Failure &failure) const {
        if (!source) {
            return true;
        }
        const auto &h = *source->height_source;
        const auto half = h.bounds_half_size[0], width = 2 * half, left = h.bounds_midpoint[0] - half,
                   bottom = h.bounds_midpoint[1] - half;
        const auto &eye = view.source_eye;
        const auto ground = elevation(view);
        const auto above = std::max(eye[2] - ground, 0.f);
        // 预览使用已确认的 R=128 和零偏移，投影缩放有下限以限制最细层的驻留范围。
        float k = 127.f / (128 * std::numbers::sqrt2_v<float>)*std::clamp(view.tan_half_fov / 0.5f, 0.4f, 1.f);
        std::vector<Patch> patches, selected;
        const auto limit = side << depth_limit;
        // 预算不足时整体扩大过渡系数再选，不能截断兄弟组。
        const auto visit = [&](this auto &&self, float x, float y, float w, unsigned divisions, unsigned id) -> bool {
            const float dx = std::clamp(eye[0], x, x + w) - eye[0], dy = std::clamp(eye[1], y, y + w) - eye[1];
            if (divisions < limit && std::sqrt(dx * dx + dy * dy + above * above) * k <= w) {
                for (unsigned i = 0; i < 4; ++i) {
                    if (!self(x + (i & 1) * w * .5f, y + (i >> 1) * w * .5f, w * .5f, divisions * 2, id * 4 + i)) {
                        return false;
                    }
                }
                return true;
            }
            if (divisions >= side) {
                // 已进入单个 L0 块。末级特殊记录在几何、主色和灯空间一致排除。
                const unsigned units = divisions / side;
                const unsigned col = std::min(unsigned(std::round((x - left) / w)), divisions - 1);
                const unsigned row = std::min(unsigned(std::round((y - bottom) / w)), divisions - 1);
                const auto record = coverage[2 + (row / units) * side + col / units];
                if (record == 1) {
                    return true;
                }
                if (record > 1) {
                    const auto size = 32 / units;
                    const auto start = record + (row % units) * size;
                    const auto bits = (UINT32_MAX >> (32 - size)) << ((col % units) * size);
                    bool any = false;
                    for (unsigned n = start; n < start + size; ++n) {
                        if ((coverage[n] & ~coverage[n + 32] & bits) != 0) {
                            any = true;
                            break;
                        }
                    }
                    if (!any) {
                        return true;
                    }
                }
            }
            if (patches.size() == capacity) {
                return false;
            }
            patches.push_back({x, y, w, id});
            return true;
        };
        while (!visit(left, bottom, width, 1, 1)) {
            patches.clear();
            k *= 1.25f;
        }
        Parameters params{};
        params.model = frame.model;
        params.eye = {eye[0], eye[1], above, k};
        params.domain = {left, bottom, width, float(pages)};
        params.height = {
            h.height_bias, h.height_scale, pages == 1 ? float(h.pages[page_ids.front()].width) : 260.f, float(side)};
        params.options = {snapshot.lighting.material_view, unsigned(snapshot.mode), 0, 0};
        if (auto i = snapshot.lighting.sun_light; i && *i < snapshot.lighting.count) {
            const auto &light = snapshot.lighting.lights[*i];
            for (unsigned j = 0; j < 3; ++j) {
                params.light[j] = light.source[j];
                params.radiance[j] = light.radiance[j];
            }
        }
        const auto upload = [&](const std::string &name, const Matrix &clip, bool cull) {
            selected.clear();
            params.clip = clip;
            if (clip != Matrix{}) {
                for (const auto &p : patches) {
                    if (!cull || visible(clip, p, h.height_bias, h.height_scale)) {
                        selected.push_back(p);
                    }
                }
            }
            return execution.write_buffer(name + "/params", std::as_bytes(std::span(&params, 1)), failure) &&
                execution.write_buffer(name + "/patches", std::as_bytes(std::span(selected)), failure);
        };
        if (!upload(prefix, view.source_clip, view.cull_frustum)) {
            return false;
        }
        observations.terrain_patches = static_cast<unsigned>(selected.size());
        observations.terrain_shadow_patches.clear();
        unsigned level = 0;
        for (const auto &projection : shadows) {
            const auto &clip = projection.spot ? *projection.spot : sun[level++];
            if (!upload(projection.name, combine(clip, frame.model), true)) {
                return false;
            }
            observations.terrain_shadow_patches.push_back(static_cast<unsigned>(selected.size()));
        }
        return true;
    }
}
