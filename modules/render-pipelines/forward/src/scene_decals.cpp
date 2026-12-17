#include <qcodex/forward/scene_decals.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/image/pixels.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>

namespace qcodex::pipeline {
    namespace {
        using Format = render::DecalAtlasFormat;
        using Row = std::array<float, 4>;
        constexpr auto format_count = static_cast<std::size_t>(Format::count);

        struct AtlasFormat {
            VkFormat vulkan;
            std::uint32_t dxgi;
            std::uint32_t block_size;
        };
        constexpr std::array<AtlasFormat, format_count> formats{{{VK_FORMAT_BC4_UNORM_BLOCK, 80, 4},
            {VK_FORMAT_BC1_RGBA_SRGB_BLOCK, 72, 4},
            {VK_FORMAT_BC7_SRGB_BLOCK, 99, 4},
            {VK_FORMAT_R8G8B8A8_SRGB, 29, 1},
            {VK_FORMAT_BC3_SRGB_BLOCK, 78, 4},
            {VK_FORMAT_R8_UNORM, 61, 1},
            {VK_FORMAT_BC7_UNORM_BLOCK, 98, 4},
            {VK_FORMAT_R8G8B8A8_UNORM, 28, 1}}};

        struct Texture {
            std::uint32_t format, layer, width, height;
        };
        struct Volume {
            std::array<Row, 3> projection;
            Row facing, edge_fade, mask_range, color_modulation;
            std::array<Row, 2> surface_uv, mask_uv;
            Row reflectance, gloss_normal;
            std::array<Texture, 5> textures;
        };
        struct Grid {
            Row minimum{}, inverse_cell_size{};
            std::array<std::uint32_t, 4> dimensions{};
        };
        static_assert(sizeof(Grid) == 48 && sizeof(Volume) == 288);

        struct Atlas {
            std::vector<const asset::ImageData *> images;
            std::uint32_t width = 0, height = 0;
        };

        std::optional<Format> atlas_format(const asset::ImageData &source) {
            switch (source.dxgi_format) {
            case 80:
                return Format::bc4;
            case 71:
            case 72:
                return source.srgb ? std::optional(Format::bc1_srgb) : std::nullopt;
            case 98:
            case 99:
                return source.srgb ? Format::bc7_srgb : Format::bc7_linear;
            case 28:
            case 29:
                return source.srgb ? Format::rgba8_srgb : Format::rgba8_linear;
            case 77:
            case 78:
                return source.srgb ? std::optional(Format::bc3_srgb) : std::nullopt;
            case 61:
                return Format::r8;
            default:
                return {};
            }
        }

        template<class T>
        void append_buffer(
            render::StaticDecalInputs &result, std::size_t key, VkBufferUsageFlags usage, std::span<const T> values) {
            const auto bytes = std::as_bytes(values);
            render::PassBuffer buffer{bytes.size(), usage, {bytes.begin(), bytes.end()}};
            result.resources.emplace_back(std::string(render::map_decal_resource_keys[key]), std::move(buffer), true);
        }

        Row row(const asset::Vec3 &xyz, float w = 0.0f) {
            return {xyz[0], xyz[1], xyz[2], w};
        }

        struct Bounds {
            asset::Vec3 min, max;
        };

        Bounds projection_bounds(const asset::SceneDecalProjection &source) {
            // 前两行将平面全宽映射到 [0, 1]，第三行将有符号半深映射到 [-1, 1]。
            asset::Vec3 radius{};
            for (std::size_t s = 0; s < source.projection_rows.size(); ++s) {
                const auto &axis = source.projection_rows[s];
                const float squared = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
                const float half = (s == 2 ? 1.0f : 0.5f) / squared;
                for (std::size_t n = 0; n < radius.size(); ++n) {
                    radius[n] += std::abs(axis[n]) * half;
                }
            }
            Bounds bounds;
            for (std::size_t n = 0; n < radius.size(); ++n) {
                const float padding = 0.001f + std::abs(source.center[n]) * 0.000001f;
                bounds.min[n] = source.center[n] - radius[n] - padding;
                bounds.max[n] = source.center[n] + radius[n] + padding;
            }
            return bounds;
        }

        bool append_atlas(const Atlas &atlas,
            std::size_t index,
            render::StaticDecalInputs &result,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &format = formats[index];
            const auto aligned = [&](std::uint32_t length) {
                return (length + format.block_size - 1) / format.block_size * format.block_size;
            };
            vulkan::ImageDescription description{{aligned(atlas.width), aligned(atlas.height)},
                format.vulkan,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            description.array_layers = static_cast<std::uint32_t>(atlas.images.size());
            description.array_view = true;
            image::SurfaceLayout layer;
            if (!image::surface_layout(description.size.width, description.size.height, format.dxgi, layer, failure)) {
                return false;
            }
            render::PassImage upload{description, {}};
            upload.uploads.reserve(atlas.images.size());
            for (std::uint32_t n = 0; n < atlas.images.size(); ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &source = *atlas.images[n];
                const auto width = (std::max)(1u, source.width >> *source.selected_mip);
                const auto height = (std::max)(1u, source.height >> *source.selected_mip);
                image::SurfaceLayout layout;
                if (!image::surface_layout(width, height, source.dxgi_format, layout, failure)) {
                    return false;
                }
                const auto &native = source.native_payload();
                if (native.size() != layout.slice_bytes) {
                    failure = {"invalid_image", "Static decal image differs from its selected source mip"};
                    return false;
                }
                render::PassImageUpload pixels{0, n, 1, std::vector<std::byte>(layer.slice_bytes)};
                for (std::size_t line = 0; line < layout.rows; ++line) {
                    std::memcpy(pixels.data.data() + line * layer.row_bytes,
                        native.data() + line * layout.row_bytes,
                        layout.row_bytes);
                }
                upload.uploads.push_back(std::move(pixels));
            }
            result.resources.emplace_back(
                std::string(render::map_decal_resource_keys[4 + index]), std::move(upload), true);
            return true;
        }
    }

    bool prepare_static_decals(std::span<const asset::SceneDecals> partitions,
        std::shared_ptr<const render::StaticDecalInputs> &operation_output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::array<Atlas, format_count> atlases;
        std::map<std::string, std::pair<const asset::SceneDecalTexture *, Texture>> textures;
        std::vector<Volume> volumes;
        std::vector<Bounds> bounds;
        for (const auto &source : partitions) {
            bool sources_match = true;
            const auto bind = [&](const asset::AssetRef &reference) -> std::optional<Texture> {
                const auto input = std::ranges::find(source.textures, reference, &asset::SceneDecalTexture::source);
                if (input == source.textures.end() || !input->image) {
                    return {};
                }
                const auto &image = *input->image;
                if (const auto prepared = textures.find(reference.asset_id); prepared != textures.end()) {
                    const auto &[previous, texture] = prepared->second;
                    if (previous->source != input->source || previous->image->source_sha256 != image.source_sha256 ||
                        previous->image->selected_mip != image.selected_mip) {
                        sources_match = false;
                        return {};
                    }
                    return texture;
                }
                const auto format = atlas_format(image);
                if (!format || !image.selected_mip || *image.selected_mip >= 32) {
                    return {};
                }
                const auto index = static_cast<std::uint32_t>(*format);
                auto &atlas = atlases[index];
                const auto width = (std::max)(1u, image.width >> *image.selected_mip);
                const auto height = (std::max)(1u, image.height >> *image.selected_mip);
                const Texture prepared{index, static_cast<std::uint32_t>(atlas.images.size()), width, height};
                atlas.images.push_back(&image);
                atlas.width = (std::max)(atlas.width, width);
                atlas.height = (std::max)(atlas.height, height);
                textures.emplace(reference.asset_id, std::pair{&*input, prepared});
                return prepared;
            };

            std::vector<std::optional<std::array<Texture, 5>>> image_sets;
            image_sets.reserve(source.images.size());
            for (const auto &input : source.images) {
                const auto color =
                    input.color_image.asset_id.empty() ? std::optional(Texture{}) : bind(input.color_image);
                const auto coverage = bind(input.coverage_image);
                const auto modulation =
                    input.modulation_image.asset_id.empty() ? std::optional(Texture{}) : bind(input.modulation_image);
                const auto mask = bind(input.mask_image);
                const auto surface =
                    input.surface_image.asset_id.empty() ? Texture{} : bind(input.surface_image).value_or(Texture{});
                if (!sources_match) {
                    failure = {"source_changed", "Static decal partitions have inconsistent texture sources"};
                    return false;
                }
                if (color && coverage && modulation && mask && (color->width || surface.width)) {
                    image_sets.emplace_back(std::array{*color, *coverage, *modulation, *mask, surface});
                } else {
                    image_sets.emplace_back();
                }
            }
            for (const auto &input : source.volumes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (const auto &set = image_sets[input.images]) {
                    const auto extent = projection_bounds(input);
                    const auto finite = [](const auto &values) {
                        return std::ranges::all_of(values, [](float value) {
                            return std::isfinite(value);
                        });
                    };
                    if (!finite(extent.min) || !finite(extent.max)) {
                        failure = {"invalid_content", "Static decal projection has an invalid extent"};
                        return false;
                    }
                    const auto &images = source.images[input.images];
                    const auto specular = images.projected_reflectance_range.value_or(asset::Vec2{});
                    const auto gloss = images.projected_gloss_range.value_or(asset::Vec2{});
                    volumes.push_back({input.projection_rows,
                        row(input.facing, input.opacity),
                        row(input.edge_fade),
                        row(input.mask_range),
                        row(images.modulation_color),
                        {row(input.surface_uv[0]), row(input.surface_uv[1])},
                        {row(input.mask_uv[0]), row(input.mask_uv[1])},
                        {specular[0],
                            specular[1],
                            images.projected_reflectance_range ? 1.0f : 0.0f,
                            static_cast<float>(input.normal_mode)},
                        {gloss[0],
                            gloss[1],
                            images.projected_normal_strength,
                            images.projected_gloss_range ? 1.0f : 0.0f},
                        *set});
                    bounds.push_back(extent);
                }
            }
        }
        if (volumes.empty()) {
            operation_output.reset();
            return true;
        }

        Grid grid;
        // 限制每轴的网格数量，平面范围较小的地图也保持紧凑布局。
        constexpr float minimum_cell_size = 128.0f;
        constexpr std::uint32_t max_axis_cells = 32;
        std::size_t cell_count = 1;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            float low = bounds.front().min[axis], high = bounds.front().max[axis];
            for (const auto &bound : bounds) {
                low = (std::min)(low, bound.min[axis]);
                high = (std::max)(high, bound.max[axis]);
            }
            const float range = high - low;
            if (!std::isfinite(range)) {
                failure = {"invalid_content", "Static decal grid has an invalid source range"};
                return false;
            }
            const float cell = (std::max)(minimum_cell_size, range / (max_axis_cells - 1));
            grid.minimum[axis] = low;
            grid.inverse_cell_size[axis] = 1.0f / cell;
            grid.dimensions[axis] = (std::min)(max_axis_cells, static_cast<std::uint32_t>(range / cell) + 1);
            cell_count *= grid.dimensions[axis];
        }
        std::vector<std::vector<std::uint32_t>> cells(cell_count);
        const auto grid_index = [&](float position, std::size_t axis) {
            const float cell = (std::max)(0.0f, (position - grid.minimum[axis]) * grid.inverse_cell_size[axis]);
            return (std::min)(static_cast<std::uint32_t>(cell), grid.dimensions[axis] - 1);
        };
        for (std::uint32_t n = 0; n < bounds.size(); ++n) {
            const auto &extent = bounds[n];
            for (auto z = grid_index(extent.min[2], 2); z <= grid_index(extent.max[2], 2); ++z) {
                for (auto y = grid_index(extent.min[1], 1); y <= grid_index(extent.max[1], 1); ++y) {
                    for (auto x = grid_index(extent.min[0], 0); x <= grid_index(extent.max[0], 0); ++x) {
                        cells[x + grid.dimensions[0] * (y + grid.dimensions[1] * z)].push_back(n);
                    }
                }
            }
        }
        using Span = std::array<std::uint32_t, 2>;
        std::vector<Span> ranges;
        std::vector<std::uint32_t> indices;
        ranges.reserve(cells.size());
        for (const auto &cell : cells) {
            if (cell.size() > UINT32_MAX - indices.size()) {
                failure = {"invalid_content", "Static decal grid exceeds its index range"};
                return false;
            }
            ranges.push_back({static_cast<std::uint32_t>(indices.size()), static_cast<std::uint32_t>(cell.size())});
            indices.insert(indices.end(), cell.begin(), cell.end());
        }
        render::StaticDecalInputs result;
        result.volume_count = static_cast<std::uint32_t>(volumes.size());
        result.projected_normal_count =
            static_cast<std::uint32_t>(std::ranges::count_if(volumes, [](const Volume &volume) {
            return volume.textures.back().width != 0;
        }));
        append_buffer(result, 0, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, std::span<const Grid>(&grid, 1));
        append_buffer(result, 1, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::span<const Span>(ranges));
        append_buffer(result, 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::span<const std::uint32_t>(indices));
        append_buffer(result, 3, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::span<const Volume>(volumes));
        for (std::size_t n = 0; n < atlases.size(); ++n) {
            if (!atlases[n].images.empty() && !append_atlas(atlases[n], n, result, failure, stop)) {
                return false;
            }
        }
        operation_output = std::make_shared<const render::StaticDecalInputs>(std::move(result));
        return true;
    }
}
