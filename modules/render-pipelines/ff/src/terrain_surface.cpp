#include "terrain.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset_readers/iw_fastfile/terrain.hpp>
#include <qcodex/image/pixels.hpp>
#include <bit>
#include <cstring>
#include <cmath>
#include <unordered_map>

namespace qcodex::pipeline::ff {
    using namespace render;

    namespace {
        /// @brief 相同压缩格式共享一个数组。把小图按整块周期平铺，原始 UV 的重复周期不变。
        struct TileArray {
            std::uint32_t format;
            VkFormat vulkan_format;
            unsigned width = 4, height = 4;
            std::vector<const asset::ImageData *> images;
            std::unordered_map<const asset::ImageData *, unsigned> indices;

            unsigned add(const asset::ImageData &image) {
                const auto [it, added] = indices.emplace(&image, static_cast<unsigned>(images.size()));
                if (added) {
                    images.push_back(&image);
                    width = std::max(width, image.width >> *image.selected_mip);
                    height = std::max(height, image.height >> *image.selected_mip);
                }
                return it->second;
            }

            bool publish(ModelDraws &model,
                const std::string &name,
                diagnostics::Failure &failure,
                std::stop_token stop,
                unsigned rows = 1) const {
                image::SurfaceLayout layout;
                if (!image::surface_layout(width, height, format, layout, failure)) {
                    return false;
                }
                const auto count = std::max(1u, static_cast<unsigned>(images.size()));
                PassImage result;
                result.description = {{width, height * rows},
                    vulkan_format,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
                result.description.array_layers = (count + rows - 1) / rows;
                result.description.array_view = true;
                result.required_features = VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT;
                for (unsigned layer = 0; layer < count; ++layer) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (layer % rows == 0) {
                        auto &upload = result.uploads.emplace_back();
                        upload.first_layer = layer / rows;
                        upload.data.resize(layout.slice_bytes * rows);
                    }
                    if (images.empty()) {
                        continue;
                    }
                    const auto &tile = *images[layer];
                    const auto w = std::max(1u, tile.width >> *tile.selected_mip);
                    const auto h = std::max(1u, tile.height >> *tile.selected_mip);
                    image::SurfaceLayout src;
                    if (!image::surface_layout(w, h, format, src, failure)) {
                        return false;
                    }
                    const auto &raw = tile.native_payload();
                    if (raw.size() != src.slice_bytes || width % w || height % h) {
                        failure = {"invalid_image", "Terrain tile layout does not match its selected mip"};
                        return false;
                    }
                    for (std::size_t y = 0; y < layout.rows; ++y) {
                        for (std::size_t x = 0; x < layout.row_bytes; x += src.row_bytes) {
                            std::memcpy(result.uploads.back().data.data() + (layer % rows) * layout.slice_bytes +
                                    y * layout.row_bytes + x,
                                raw.data() + (y % src.rows) * src.row_bytes,
                                src.row_bytes);
                        }
                    }
                }
                model.plan.resources.push_back({name, std::move(result), true});
                return true;
            }
        };

        unsigned dimensions(const asset::ImageData &tile) {
            const auto mip = *tile.selected_mip;
            return (tile.width >> mip) | ((tile.height >> mip) << 16);
        }

        const asset::ImageData *image_at(
            const asset::SceneTerrainTextureBindings &source, std::optional<std::uint16_t> index) {
            if (!index || *index >= source.surface_textures.size()) {
                return nullptr;
            }
            const auto *tile = source.surface_textures[*index].get();
            if (!tile || tile->diagnostic || !tile->selected_mip || *tile->selected_mip >= 32) {
                return nullptr;
            }
            const auto w = tile->width >> *tile->selected_mip;
            const auto h = tile->height >> *tile->selected_mip;
            return w >= 4 && h >= 4 && w <= 16384 && h <= 16384 && std::has_single_bit(w) && std::has_single_bit(h)
                ? tile
                : nullptr;
        }
        /// @brief 将半轴逆变换和材质编号写入地图表，以格子目录限制每个片元的贴花候选。
        bool append_decals(std::vector<unsigned> &table,
            const asset::SceneTerrainTextureBindings &source,
            const std::array<float, 2> &minimum,
            const std::array<float, 2> &extent,
            std::span<const unsigned> controls,
            TileArray &color,
            TileArray &color7,
            TileArray &nog,
            TileArray &masks,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // 每个格子只索引相交的平面贴花，保留原有绘制顺序。页投影不使用平面半轴。
            constexpr unsigned grid_side = 32;
            std::vector<std::vector<unsigned>> cells(grid_side * grid_side);
            const auto bits = [](float x) {
                return std::bit_cast<unsigned>(x);
            };

            if (source.projected_decal_regions) {
                for (const auto &region : *source.projected_decal_regions) {
                    for (const auto &placement : region.groups[0].placements) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        const auto &u = placement.half_axis_u;
                        const auto &v = placement.half_axis_v;
                        const auto &center = placement.center;
                        const float det = u[0] * v[1] - u[1] * v[0];
                        if (placement.page || placement.blend_selector || !std::isfinite(det) ||
                            std::abs(det) < 1e-8f) {
                            continue;
                        }
                        const auto &slots = source.projected_decals[placement.definition];
                        const auto *albedo = image_at(source, slots[0]);
                        const auto *normal = image_at(source, slots[1]);
                        const auto *mask = image_at(source, slots[2]);
                        if (!mask || mask->dxgi_format != masks.format || !albedo ||
                            (albedo->dxgi_format != color.format && albedo->dxgi_format != color7.format)) {
                            continue;
                        }
                        const auto id = albedo->dxgi_format == color.format ? color.add(*albedo)
                                                                            : color7.add(*albedo) | 0x80000000u;
                        const bool packed = normal && normal->dxgi_format == nog.format;
                        const auto start = static_cast<unsigned>(table.size());
                        const float sx = (placement.flip_u ? -0.5f : 0.5f) / det;
                        const float sy = (placement.flip_v ? -0.5f : 0.5f) / det;
                        const auto &t = placement.tint;
                        table.insert(table.end(),
                            {bits(center[0]),
                                bits(center[1]),
                                bits(-u[1] * sx),
                                bits(u[0] * sx),
                                bits(v[1] * sy),
                                bits(-v[0] * sy),
                                id,
                                dimensions(*albedo),
                                masks.add(*mask),
                                dimensions(*mask),
                                bits(t[0]),
                                bits(t[1]),
                                bits(t[2]),
                                bits(t[3]),
                                bits(placement.saturation),
                                packed ? nog.add(*normal) : UINT32_MAX,
                                packed ? dimensions(*normal) : 0,
                                controls[placement.definition],
                                bits(v[0]),
                                bits(v[1]),
                                unsigned(placement.flip_u) | (unsigned(placement.flip_v) << 1)});
                        const auto cell = [&](unsigned axis, float sign) {
                            const float position = center[axis] + sign * (std::abs(u[axis]) + std::abs(v[axis]));
                            return static_cast<unsigned>(std::clamp(
                                (position - minimum[axis]) / extent[axis] * grid_side, 0.f, float(grid_side - 1)));
                        };
                        for (unsigned y = cell(1, -1); y <= cell(1, 1); ++y) {
                            for (unsigned x = cell(0, -1); x <= cell(0, 1); ++x) {
                                cells[y * grid_side + x].push_back(start);
                            }
                        }
                    }
                }
            }
            table[7] = static_cast<unsigned>(table.size());
            table.resize(table.size() + cells.size() + 1);
            for (unsigned i = 0; i < cells.size(); ++i) {
                table[table[7] + i] = static_cast<unsigned>(table.size());
                table.insert(table.end(), cells[i].begin(), cells[i].end());
            }
            table[table[7] + cells.size()] = static_cast<unsigned>(table.size());
            return true;
        }
    }

    bool Terrain::prepare_surface(
        ModelDraws &model, std::span<const unsigned> parameters, diagnostics::Failure &failure, std::stop_token stop) {
        const auto &vt = model.draft.source->terrain_pages;
        if (!vt || vt->sets.size() != 1 || source->surface_textures.empty() || source->layers.empty()) {
            return true;
        }
        const auto &set = vt->sets.front();
        if (set.selector != std::array<std::uint8_t, 2>{255, 0} || set.pages.empty()) {
            return true;
        }
        unsigned grid = 1;
        while (grid < 1024 && (grid * grid * 4 - 1) / 3 < set.pages.size()) {
            grid *= 2;
        }
        if ((grid * grid * 4 - 1) / 3 != set.pages.size()) {
            return true;
        }
        TileArray colors{71, VK_FORMAT_BC1_RGBA_UNORM_BLOCK}, ids{61, VK_FORMAT_R8_UNORM};
        TileArray color{72, VK_FORMAT_BC1_RGBA_SRGB_BLOCK}, color7{99, VK_FORMAT_BC7_SRGB_BLOCK};
        TileArray nog{98, VK_FORMAT_BC7_UNORM_BLOCK};
        std::vector<unsigned> table = {std::bit_cast<unsigned>(vt->minimum[0]),
            std::bit_cast<unsigned>(vt->minimum[1]),
            std::bit_cast<unsigned>(vt->extent[0]),
            std::bit_cast<unsigned>(vt->extent[1]),
            grid,
            static_cast<unsigned>(source->layers.size()),
            0,
            0};
        // 缺页保留原行号，片元沿父级逐层回退。编号和颜色始终来自同一页。
        const auto rows = terrain_page_rows(static_cast<unsigned>(std::min<size_t>(set.pages.size(), 16384)));
        for (const auto &row : set.pages) {
            if (row.empty()) {
                table.push_back(UINT32_MAX);
                continue;
            }
            const auto &pair = row.front().decoded_layers;
            if (pair.size() == 2 && pair[0] && pair[1] && pair[0]->dxgi_format == 71 && pair[1]->dxgi_format == 61 &&
                pair[0]->width == 260 && pair[0]->height == 260 && pair[1]->width == 260 && pair[1]->height == 260 &&
                pair[0]->selected_mip == 0 && pair[1]->selected_mip == 0) {
                if (colors.images.size() >= rows * 2048) {
                    table.push_back(UINT32_MAX);
                    continue;
                }
                table.push_back(terrain_page_address(static_cast<unsigned>(colors.images.size()), rows));
                colors.images.push_back(&*pair[0]);
                ids.images.push_back(&*pair[1]);
                colors.width = colors.height = ids.width = ids.height = 260;
            } else {
                table.push_back(UINT32_MAX);
            }
        }
        if (colors.images.empty()) {
            return true;
        }
        table[6] = static_cast<unsigned>(table.size());
        for (std::size_t i = 0; i < source->layers.size(); ++i) {
            const auto &row = source->layers[i];
            const auto *albedo = image_at(*source, row[0]);
            const auto *normal = image_at(*source, row[1]);
            const auto p = parameters.subspan(i * asset_readers::iw_fastfile::terrain_layer_words);
            unsigned ci = UINT32_MAX, ni = UINT32_MAX;
            if (albedo && albedo->dxgi_format == color.format) {
                ci = color.add(*albedo);
            } else if (albedo && albedo->dxgi_format == color7.format) {
                ci = color7.add(*albedo) | 0x80000000u;
            }
            if (normal && normal->dxgi_format == nog.format) {
                ni = nog.add(*normal);
            }
            table.insert(table.end(),
                {p[0],
                    p[1],
                    p[4],
                    p[5],
                    p[8],
                    p[9],
                    p[21],
                    p[22],
                    ci,
                    ni,
                    albedo ? dimensions(*albedo) : 0,
                    normal ? dimensions(*normal) : 0});
        }
        TileArray masks{80, VK_FORMAT_BC4_UNORM_BLOCK};
        const auto controls =
            parameters.subspan(source->layers.size() * asset_readers::iw_fastfile::terrain_layer_words);
        if (!append_decals(
                table, *source, vt->minimum, vt->extent, controls, color, color7, nog, masks, failure, stop)) {
            return false;
        }
        if (!masks.publish(model, prefix + "/decal-mask", failure, stop) ||
            !colors.publish(model, prefix + "/page-colors", failure, stop, rows) ||
            !ids.publish(model, prefix + "/page-ids", failure, stop, rows) ||
            !color.publish(model, prefix + "/color", failure, stop) ||
            !color7.publish(model, prefix + "/color7", failure, stop) ||
            !nog.publish(model, prefix + "/nog", failure, stop)) {
            return false;
        }
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        model.plan.resources.push_back({prefix + "/wrap", sampler, true});
        PassBuffer data;
        data.size = table.size() * sizeof(unsigned);
        data.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        const auto bytes = std::as_bytes(std::span(table));
        data.initial.assign(bytes.begin(), bytes.end());
        model.plan.resources.push_back({prefix + "/surface", std::move(data), true});
        has_surface = true;
        return true;
    }
}
