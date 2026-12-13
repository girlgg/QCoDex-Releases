#include <qcodex/render/camera.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/render/image_upload.hpp>
#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/preview/scene_geometry.hpp>
#include "display_geometry.hpp"
#include "scene_decals.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <ranges>
#include <set>
#include <cstring>

namespace qcodex::preview {
    using namespace materials;

    namespace {
        using V = asset::Vec3;
        V add(V a, V b) {
            return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
        }
        V sub(V a, V b) {
            return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        }
        V scale(V a, float s) {
            return {a[0] * s, a[1] * s, a[2] * s};
        }
        float dot(V a, V b) {
            return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2];
        }
        V cross(V a, V b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        bool finite(V v) {
            return std::ranges::all_of(v, [](float f) {
                return std::isfinite(f);
            });
        }
        std::optional<V> normalized(V v) {
            const auto reciprocal = 1.f / std::sqrt(dot(v, v));
            if (std::isfinite(reciprocal) && reciprocal > 0) {
                return scale(v, reciprocal);
            }
            return {};
        }
        /** @brief 将已验证的原始线性二维图交给 Render，保留选中的原始 mip 字节。 */
        bool prepare_linear_scene_image(const asset::ImageData &data,
            render::PreparedImageUpload &upload,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const render::ImageUploadRequest request{data.width,
                data.height,
                data.depth,
                data.array_layers,
                data.dxgi_format,
                data.mip_count,
                data.selected_mip,
                render::ImageDimension::d2,
                false,
                false,
                {},
                data.native_payload()};
            return render::prepare_image_upload(request, upload, failure, stop);
        }
        /** @brief 准备无作者区域天气体的静态世界切片。当前调用只消费分类槽 25。
         * @note 区域天气体有效的原行保留到区域页生产得到支持时处理。旧归档缺少原计数时不推断。
         */
        /** @brief 将已解释的正方形天气深度树按实际来源网格打包为不可变 GPU 输入。 */
        bool prepare_map_weather_depth(const asset::SceneWeatherDepthSetup &source,
            std::shared_ptr<const render::MapWeatherDepth> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (source.tiles.empty()) {
                return true;
            }
            auto minimum = source.tiles.front().minimum_xy, maximum = minimum;
            const auto extent = source.tiles.front().extent;
            std::size_t nodes_count = 0;
            for (const auto &tile : source.tiles) {
                if (tile.extent != extent ||
                    tile.nodes.size() > std::numeric_limits<std::uint32_t>::max() - nodes_count) {
                    failure = {"invalid_content", "Weather depth tiles do not share a grid or exceed the node index range"};
                    return false;
                }
                nodes_count += tile.nodes.size();
                for (std::uint32_t axis = 0; axis < 2; ++axis) {
                    minimum[axis] = std::min(minimum[axis], tile.minimum_xy[axis]);
                    maximum[axis] = std::max(maximum[axis], tile.minimum_xy[axis]);
                }
            }
            const auto cells_x = (double(maximum[0]) - minimum[0]) / extent + 1.0;
            const auto cells_y = (double(maximum[1]) - minimum[1]) / extent + 1.0;
            const auto height_min = std::floor(source.authored_height_range[0]);
            const auto height_max = std::floor(source.authored_height_range[1] + 1.f);
            if (cells_x * cells_y > std::numeric_limits<std::uint32_t>::max() ||
                cells_x != std::floor(cells_x) || cells_y != std::floor(cells_y) ||
                !(height_max > height_min) || source.cascade_steps.size() > 4) {
                failure = {"invalid_content", "Weather depth projection cannot be prepared from the archived grid"};
                return false;
            }
            const auto width = static_cast<std::uint32_t>(cells_x), height = static_cast<std::uint32_t>(cells_y);
            const auto empty = std::numeric_limits<std::uint32_t>::max();
            std::vector<std::uint32_t> tiles(std::size_t(width) * height, empty);
            std::vector<std::byte> nodes(nodes_count * sizeof(asset::SceneWeatherDepthNode));
            static_assert(sizeof(asset::SceneWeatherDepthNode) == 8);
            std::size_t node_base = 0;
            for (const auto &tile : source.tiles) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto x = (double(tile.minimum_xy[0]) - minimum[0]) / extent;
                const auto y = (double(tile.minimum_xy[1]) - minimum[1]) / extent;
                if (x != std::floor(x) || y != std::floor(y)) {
                    failure = {"invalid_content", "Weather depth tile is outside the archived source lattice"};
                    return false;
                }
                auto &root = tiles[std::size_t(y) * width + std::size_t(x)];
                if (root != empty) {
                    failure = {"invalid_content", "Weather depth lattice has more than one prepared tile at a position"};
                    return false;
                }
                root = static_cast<std::uint32_t>(node_base);
                const auto data = std::as_bytes(std::span(tile.nodes));
                std::memcpy(nodes.data() + node_base * sizeof(asset::SceneWeatherDepthNode), data.data(), data.size());
                node_base += tile.nodes.size();
            }
            std::array<float, 4> steps{};
            std::ranges::copy(source.cascade_steps, steps.begin());
            const auto lattice = std::as_bytes(std::span(tiles));
            const auto depth = render::MapWeatherDepth{
                {"map-weather-depth-tiles",
                    render::PassBuffer{lattice.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        {lattice.begin(), lattice.end()}, false},
                    true},
                {"map-weather-depth-nodes",
                    render::PassBuffer{nodes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::move(nodes), false},
                    true},
                {minimum[0], minimum[1], extent, height_min},
                {width, height, source.edge_texels, static_cast<std::uint32_t>(source.cascade_steps.size())},
                1.f / (height_max - height_min),
                steps};
            output = std::make_shared<const render::MapWeatherDepth>(std::move(depth));
            return true;
        }

        bool has_regional_rain_inputs(const asset::SceneWeatherRow &row);

        bool uses_regional_rain_projection(const asset::SceneWeatherRow &row) {
            return has_regional_rain_inputs(row) && std::ranges::any_of(row.regional_rain, [](const auto &rain) {
                return rain.nearest_page->precipitation_projection.has_value();
            });
        }

        /** @brief 为天气页准备有向区域。按各通道的原投影可用性分别发布。 */
        bool prepare_weather_regions(const asset::SceneWeather &weather,
            const asset::SceneWeatherRow &row,
            bool classified_ready,
            bool puddles_ready,
            bool wetness_ready,
            std::shared_ptr<const render::MapClassifiedWeatherRegions> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!row.spatial_volume_count || *row.spatial_volume_count != row.spatial_volumes.size()) {
                return true;
            }
            std::vector<render::MapSpatialWeatherVolume> volumes;
            std::vector<std::byte> masks;
            std::map<std::pair<std::size_t, std::uint8_t>, std::array<std::uint32_t, 3>> mask_locations;
            const auto prepare_mask = [&](const asset::AssetRef &reference, std::uint8_t channel,
                                          std::array<std::uint32_t, 4> &mask) {
                const auto texture = std::ranges::find(
                    weather.surface_layer_textures, reference, &asset::SceneImageSource::source);
                if (texture == weather.surface_layer_textures.end() || texture->image.selected_mip != 0 ||
                    texture->image.srgb) {
                    return true;
                }
                const auto key = std::pair{std::size_t(texture - weather.surface_layer_textures.begin()), channel};
                if (const auto found = mask_locations.find(key); found != mask_locations.end()) {
                    std::ranges::copy(found->second, mask.begin());
                    return true;
                }
                const auto &source = texture->image;
                // 保留选定通道的实际线性纹素，再由 GPU 执行双线性采样。
                switch (source.dxgi_format) {
                case 28:
                case 49:
                case 61:
                case 71:
                case 74:
                case 77:
                case 80:
                case 83:
                case 98:
                    break;
                default:
                    return true;
                }
                const auto mip = std::ranges::find(source.native_mips(), 0u, &asset::ImageMip::level);
                if (mip == source.native_mips().end()) {
                    return true;
                }
                image::PixelBuffer decoded;
                if (!image::decode_surface({mip->width, mip->height, source.dxgi_format, mip->bytes},
                        decoded, failure, stop)) {
                    return false;
                }
                const auto channels = decoded.dxgi_format == 61 ? 1u : decoded.dxgi_format == 49 ? 2u : 4u;
                const auto pixels = std::size_t(decoded.width) * decoded.height;
                if (pixels > std::numeric_limits<std::uint32_t>::max() - 3u - masks.size() ||
                    decoded.bytes.size() != pixels * channels) {
                    return true;
                }
                const auto offset = static_cast<std::uint32_t>(masks.size());
                for (std::size_t index = 0; index < pixels; ++index) {
                    const auto value = channel < channels ? decoded.bytes[index * channels + channel] : 0u;
                    masks.push_back(static_cast<std::byte>(value));
                }
                const auto &location = mask_locations.emplace(key, std::array{offset, decoded.width, decoded.height})
                                           .first->second;
                std::ranges::copy(location, mask.begin());
                return true;
            };
            const auto has_projection_view = [](const auto &extent) {
                return extent[0] > 0.f && extent[1] > 0.f;
            };
            const auto selects_empty_projection = [](bool empty, const auto &extent) {
                return empty && (extent[0] == 0.f || extent[1] == 0.f);
            };
            std::uint32_t secondary_count = 0;
            std::uint32_t projected_puddle_count = 0, projected_wetness_count = 0, projected_rain_count = 0;
            bool precipitation_ready = uses_regional_rain_projection(row);
            std::optional<std::uint32_t> white_mask;
            const bool spatial_puddles = puddles_ready && row.uses_spatial_puddles();
            volumes.reserve(row.spatial_volumes.size());
            for (const auto &volume : row.spatial_volumes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!volume.classified_input) {
                    return true;
                }
                const auto &input = *volume.classified_input;
                const auto &bounds = volume.bounds;
                const auto axis = [](const auto &direction, float extent) {
                    return std::array{direction[0], direction[1], direction[2], extent};
                };
                const bool authors_reduction = input.contributes_base && input.subtracts_projection &&
                    input.projection_image_index != 0xffff;
                if (!input.secondary_projection_image_index ||
                    (authors_reduction && !input.projection_image && !input.projection_slot_empty)) {
                    classified_ready = false;
                }
                const bool reduction = authors_reduction && (input.projection_image ||
                    selects_empty_projection(input.projection_slot_empty, input.projection_extent));
                render::MapSpatialWeatherVolume prepared{axis(bounds.center, volume.classified_layer_amount),
                    axis(bounds.axes[0], bounds.extents[0]), axis(bounds.axes[1], bounds.extents[1]),
                    axis(bounds.axes[2], bounds.extents[2]),
                    {input.projection_scale[0], input.projection_scale[1], input.projection_offset[0],
                        input.projection_offset[1]},
                    {input.edge_reciprocal_width, reduction ? input.projection_border[0] : 0.f,
                        input.contributes_base ? 1.f : 0.f, static_cast<float>(input.priority)}};
                const auto bind_projection = [&](const auto &extent, const auto &reference, std::uint8_t channel,
                                                 auto &mask, bool &ready) {
                    if (!has_projection_view(extent)) {
                        return true;
                    }
                    if (reference && !prepare_mask(*reference, channel, mask)) {
                        return false;
                    }
                    ready = mask[1] != 0;
                    return true;
                };
                if (classified_ready && reduction &&
                    !bind_projection(input.projection_extent, input.projection_image, 0, prepared.mask, classified_ready)) {
                    return false;
                }
                if (classified_ready && !input.contributes_base && *input.secondary_projection_image_index != 0xffff) {
                    if (!input.secondary_projection) {
                        classified_ready = false;
                    } else {
                        const auto &second = *input.secondary_projection;
                        // MP 08a362aa / SP 088a215a：零范围的空槽最终使用原边界。
                        const bool active = second.image || selects_empty_projection(second.slot_empty, second.extent);
                        classified_ready = active || second.slot_empty;
                        if (active) {
                            if (!bind_projection(second.extent, second.image, 0, prepared.second_mask, classified_ready)) {
                                return false;
                            }
                            prepared.second_transform =
                                {second.scale[0], second.scale[1], second.offset[0], second.offset[1]};
                            prepared.second_projection = {second.border[0], 1.f, 0.f, 0.f};
                            ++secondary_count;
                        }
                    }
                }
                if (puddles_ready) {
                    const auto &puddle = *volume.puddle_input;
                    prepared.puddle[0] = *puddle.amount;
                    if (puddle.projection_channel && *puddle.amount != 0.f) {
                        const auto channel = *puddle.projection_channel;
                        const bool active = input.projection_image ||
                            selects_empty_projection(input.projection_slot_empty, input.projection_extent);
                        puddles_ready = active || input.projection_slot_empty;
                        if (active) {
                            if (!bind_projection(input.projection_extent, input.projection_image, channel,
                                    prepared.puddle_mask, puddles_ready)) {
                                return false;
                            }
                            prepared.puddle[1] = input.projection_border[channel];
                            prepared.puddle[2] = 1.f;
                            ++projected_puddle_count;
                        }
                    }
                }
                if (wetness_ready && volume.nearest_wetness->amounts[0] != 0.f &&
                    volume.nearest_wetness->projection_channel) {
                    const auto channel = *volume.nearest_wetness->projection_channel;
                    const bool active = input.projection_image ||
                        selects_empty_projection(input.projection_slot_empty, input.projection_extent);
                    wetness_ready = active || input.projection_slot_empty;
                    if (active) {
                        if (!bind_projection(input.projection_extent, input.projection_image, channel,
                                prepared.wetness_mask, wetness_ready)) {
                            return false;
                        }
                        prepared.wetness_projection = {input.projection_border[channel], 1.f, 0.f, 0.f};
                        ++projected_wetness_count;
                    }
                }
                if (precipitation_ready) {
                    const auto &precipitation = row.regional_rain[volumes.size()].nearest_page->precipitation_projection;
                    if (precipitation) {
                        prepared.precipitation_transform = {precipitation->scale[0], precipitation->scale[1],
                            precipitation->offset[0], precipitation->offset[1]};
                        prepared.precipitation_projection = {precipitation->border, 1.f, 0.f, 0.f};
                        if (precipitation->image) {
                            if (!bind_projection(precipitation->extent, precipitation->image, 0,
                                    prepared.precipitation_mask, precipitation_ready)) {
                                return false;
                            }
                        } else if (has_projection_view(precipitation->extent)) {
                            if (!white_mask) {
                                white_mask = static_cast<std::uint32_t>(masks.size());
                                masks.push_back(std::byte{255});
                            }
                            prepared.precipitation_mask = {*white_mask, 1, 1, 0};
                        }
                        ++projected_rain_count;
                    }
                }
                volumes.push_back(prepared);
            }
            if (volumes.empty() || (!classified_ready && !puddles_ready && !wetness_ready && !precipitation_ready)) {
                return true;
            }
            masks.resize(std::max<std::size_t>(4, (masks.size() + 3) & ~std::size_t{3}));
            const auto volume_bytes = std::as_bytes(std::span(volumes));
            output = std::make_shared<const render::MapClassifiedWeatherRegions>(render::MapClassifiedWeatherRegions{
                {"classified-weather-volumes", render::PassBuffer{volume_bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    {volume_bytes.begin(), volume_bytes.end()}, false}, true},
                {"classified-weather-masks", render::PassBuffer{masks.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    std::move(masks), false}, true},
                classified_ready ? static_cast<std::uint32_t>(volumes.size()) : 0u,
                classified_ready ? secondary_count : 0u,
                puddles_ready && spatial_puddles ? static_cast<std::uint32_t>(volumes.size()) : 0u,
                puddles_ready && !spatial_puddles ? static_cast<std::uint32_t>(volumes.size()) : 0u,
                puddles_ready && !spatial_puddles ? projected_puddle_count : 0u,
                wetness_ready ? static_cast<std::uint32_t>(volumes.size()) : 0u,
                wetness_ready ? projected_wetness_count : 0u,
                precipitation_ready ? static_cast<std::uint32_t>(volumes.size()) : 0u,
                precipitation_ready ? projected_rain_count : 0u});
            return true;
        }

        /** @brief 为分类天气的三维表保留可共享的连续上传字节。 */
        class SparseWeatherUpload final : public render::BufferSource {
        public:
            explicit SparseWeatherUpload(std::vector<std::byte> data) : data(std::move(data)) {}
            std::size_t size() const override {
                return data.size();
            }
            bool read(std::size_t offset,
                std::span<std::byte> output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (offset > data.size() || output.size() > data.size() - offset) {
                    failure = {"invalid_content", "Sparse weather upload exceeds its packed byte range"};
                    return false;
                }
                std::ranges::copy(std::span(data).subspan(offset, output.size()), output.begin());
                return true;
            }

        private:
            std::vector<std::byte> data;
        };

        /** @brief 将两种原生三维纹素按原位值和 XY/Z 顺序装入单个着色器缓冲区。 */
        bool prepare_classified_weather_sparse(const asset::SceneWeatherSparseTiles &source,
            std::uint32_t variant_index,
            std::optional<render::MapClassifiedWeatherSparse> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!source.author_enabled() || source.grid_selector == 0 || source.grid_selector > 6) {
                return true;
            }
            // 着色器读取原分辨率选择、1024 个槽地址，以及每个有效槽的两组 8 字描述符。
            const std::uint32_t selector = source.grid_selector;
            std::vector<std::byte> packed((1 + 1024) * sizeof(std::uint32_t));
            std::memcpy(packed.data(), &selector, sizeof(selector));
            std::uint32_t count = 0;
            for (const auto &tile : source.tiles) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (variant_index >= tile.variants.size() || !tile.variants[variant_index]) {
                    continue;
                }
                const auto &variant = *tile.variants[variant_index];
                const std::array textures{&variant.index_image.image, &variant.lookup_image.image};
                std::array<std::uint32_t, 16> descriptors{};
                const auto tile_at = packed.size();
                if (tile_at + sizeof(descriptors) + textures[0]->native_payload().size() +
                        textures[1]->native_payload().size() >
                    (std::numeric_limits<std::uint32_t>::max)()) {
                    failure = {"invalid_content", "Sparse weather exceeds its GPU address range"};
                    return false;
                }
                const auto slot_address = static_cast<std::uint32_t>(tile_at);
                std::memcpy(
                    packed.data() + (1u + tile.slot) * sizeof(std::uint32_t), &slot_address, sizeof(slot_address));
                packed.resize(tile_at + sizeof(descriptors));
                for (std::size_t pass = 0; pass < textures.size(); ++pass) {
                    const auto &texture = *textures[pass];
                    const auto &texels = texture.native_payload();
                    const auto stride = pass == 0 ? 4u : 8u;
                    const std::uint64_t pixels_xy = std::uint64_t(texture.width) * texture.height;
                    const std::uint64_t texel_count = texels.size() / stride;
                    if (texels.size() % stride != 0 || !pixels_xy || texel_count % pixels_xy != 0 ||
                        texel_count / pixels_xy != texture.depth) {
                        failure = {"invalid_content", "Sparse weather texture bytes differ from its original extent"};
                        return false;
                    }
                    const auto &scale = variant.coordinate_scales[pass];
                    const auto at = 8 * pass;
                    descriptors[at] = std::bit_cast<std::uint32_t>(scale[0]);
                    descriptors[at + 1] = std::bit_cast<std::uint32_t>(scale[1]);
                    descriptors[at + 2] = std::bit_cast<std::uint32_t>(scale[2]);
                    descriptors[at + 3] = static_cast<std::uint32_t>(packed.size());
                    descriptors[at + 4] = texture.width;
                    descriptors[at + 5] = texture.height;
                    descriptors[at + 6] = texture.depth;
                    const auto data = std::as_bytes(std::span(texels));
                    packed.insert(packed.end(), data.begin(), data.end());
                }
                std::memcpy(packed.data() + tile_at, descriptors.data(), sizeof(descriptors));
                ++count;
            }
            if (count != 0) {
                const auto size = packed.size();
                render::PassBuffer buffer{.size = size,
                    .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    .host_visible = false,
                    .source = std::make_shared<SparseWeatherUpload>(std::move(packed))};
                output =
                    render::MapClassifiedWeatherSparse{{"classified-weather-sparse", std::move(buffer), true}, count};
            }
            return true;
        }

        bool prepare_surface_weather(const asset::SceneGeometry &scene,
            SceneGeometry &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!scene.weather) {
                return true;
            }
            const auto &weather = *scene.weather;
            output.classified_weather_rows.resize(weather.rows.size());
            output.weather_region_rows.resize(weather.rows.size());
            std::vector<std::optional<render::PassResource>> uploaded(weather.surface_layer_textures.size());
            if (scene.cloud_jitter) {
                const auto &noise_source = scene.cloud_jitter->texture.image;
                render::PreparedImageUpload noise;
                const render::ImageUploadRequest noise_request{noise_source.width,
                    noise_source.height,
                    noise_source.depth,
                    noise_source.array_layers,
                    noise_source.dxgi_format,
                    noise_source.mip_count,
                    noise_source.selected_mip,
                    render::ImageDimension::d2_array,
                    false,
                    false,
                    {},
                    noise_source.native_payload()};
                if (!render::prepare_image_upload(noise_request, noise, failure, stop)) {
                    return false;
                }
                output.map_weather_noise.emplace("classified-weather-noise", std::move(noise.image), true);
            }
            for (const auto &row : weather.rows) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto layer = std::ranges::find(
                    row.spatial_layers, 25u, &asset::SceneWeatherSpatialLayer::frame_slot);
                const bool classified = scene.cloud_jitter && row.surface_enabled == true &&
                    row.spatial_volume_count && row.spatial_defaults && layer != row.spatial_layers.end() && layer->author_enabled && layer->sampling &&
                    layer->surface_weights.size() == 10 &&
                    std::ranges::all_of(layer->surface_weights, [](const auto &surface) {
                        return surface.local_mask_ramps.has_value() && surface.occlusion_bias.has_value();
                    });
                const bool puddles = scene.cloud_jitter && row.has_prepared_puddles() &&
                    (row.uses_spatial_puddles() || row.uses_projected_nearest_puddles());
                const bool wetness = row.has_nearest_wetness();
                auto &regions = output.weather_region_rows[row.row];
                const bool precipitation = uses_regional_rain_projection(row);
                if ((puddles || wetness || precipitation) && !classified &&
                    !prepare_weather_regions(weather, row, false, puddles, wetness, regions, failure, stop)) {
                    return false;
                }
                if (!classified) {
                    continue;
                }
                const auto references = layer->images.image_sources();
                std::array<std::optional<std::size_t>, 4> source_indices;
                for (std::size_t index = 0; index < references.size(); ++index) {
                    if (!*references[index]) {
                        continue;
                    }
                    auto found = std::ranges::find(
                        weather.surface_layer_textures, **references[index], &asset::SceneImageSource::source);
                    if (found != weather.surface_layer_textures.end()) {
                        source_indices[index] = std::size_t(found - weather.surface_layer_textures.begin());
                    }
                }
                const bool classify_textures = source_indices[0] && source_indices[1] && source_indices[2] &&
                    (!layer->images.emission || source_indices[3]);
                if (*row.spatial_volume_count != 0 && (classify_textures || puddles || wetness || precipitation) &&
                    !prepare_weather_regions(weather, row, classify_textures, puddles, wetness, regions, failure, stop)) {
                    return false;
                }
                if (!classify_textures || (*row.spatial_volume_count != 0 && (!regions || regions->count == 0))) {
                    continue;
                }
                render::MapClassifiedWeather prepared;
                // SP 087f838f 与 087fa69b 分别用同一活动编号选择 224 B 天气行和 40 B 变体。
                if (weather.sparse_tiles &&
                    !prepare_classified_weather_sparse(*weather.sparse_tiles, row.row, prepared.sparse, failure, stop)) {
                    return false;
                }
                if (*row.spatial_volume_count == 0 && row.spatial_defaults->classified_layer_amount < 1.f / 255.f &&
                    !prepared.sparse) {
                    continue;
                }
                for (std::size_t index = 0; index < source_indices.size(); ++index) {
                    if (!source_indices[index]) {
                        continue;
                    }
                    auto &resource = uploaded[*source_indices[index]];
                    if (!resource) {
                        const auto &source = weather.surface_layer_textures[*source_indices[index]].image;
                        std::vector<image::MipView> mips;
                        for (const auto &mip : source.native_mips()) {
                            mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
                        }
                        render::PreparedImageUpload texture;
                        const render::ImageUploadRequest request{source.width,
                            source.height,
                            source.depth,
                            source.array_layers,
                            source.dxgi_format,
                            source.mip_count,
                            source.selected_mip,
                            render::ImageDimension::d2,
                            source.srgb,
                            false,
                            mips,
                            source.native_payload()};
                        if (!render::prepare_image_upload(request, texture, failure, stop)) {
                            return false;
                        }
                        resource.emplace("classified-weather-image", std::move(texture.image), true);
                    }
                    prepared.images[index] = resource;
                }
                const auto &sampling = *layer->sampling;
                prepared.parameters[0] = {std::clamp(row.spatial_defaults->classified_layer_amount, 0.f, 1.f),
                    layer->world_uv_scale,
                    layer->coverage_transition_width,
                    row.spatial_defaults->height_mask_amount};
                prepared.parameters[1] = {sampling.reflectance[0], sampling.reflectance[1],
                    sampling.smoothness[0], sampling.smoothness[1]};
                prepared.parameters[2] = {sampling.normal_scale, sampling.emission_scale,
                    sampling.emission_rgb ? 1.f : 0.f, layer->images.emission ? 1.f : 0.f};
                prepared.parameters[3] = {layer->coverage_ramp[0], layer->coverage_ramp[1], 0.f, 0.f};
                for (std::size_t index = 0; index < layer->surface_weights.size(); ++index) {
                    const auto &surface = layer->surface_weights[index];
                    const auto &ramps = *surface.local_mask_ramps;
                    prepared.parameters[4 + 2 * index] = {surface.slope_bias, surface.smoothness_exponent,
                        ramps.slope_only[0], ramps.slope_only[1]};
                    prepared.parameters[5 + 2 * index] = {ramps.smoothness_weighted[0], ramps.smoothness_weighted[1],
                        *surface.occlusion_bias, 0.f};
                }
                output.classified_weather_rows[row.row] =
                    std::make_shared<const render::MapClassifiedWeather>(std::move(prepared));
            }
            return true;
        }
        /** @brief 生成来源已核验的 512 项 UNORM 球面角度表。 */
        bool prepare_sky_angle_lookup(
            render::PreparedImageUpload &upload, diagnostics::Failure &failure, std::stop_token stop) {
            constexpr std::uint32_t samples = 512;
            constexpr float cosine_step = 0.003913894295692444f;
            constexpr double unorm_scale = 20860.43839105534;
            std::vector<std::uint8_t> pixels(samples * 2);
            for (std::uint32_t i = 0; i < samples; ++i) {
                const auto input = static_cast<float>(double(i) * cosine_step) - 1.f;
                const auto value = static_cast<std::uint16_t>(std::acos(double(input)) * unorm_scale);
                pixels[i * 2] = static_cast<std::uint8_t>(value);
                pixels[i * 2 + 1] = static_cast<std::uint8_t>(value >> 8);
            }
            const render::ImageUploadRequest request{
                samples, 1, 1, 1, 56, 1, 0, render::ImageDimension::d2, false, false, {}, pixels};
            return render::prepare_image_upload(request, upload, failure, stop);
        }
        /** @brief 将离散类型图和垂直剖面作为线性标量纹理准备。 */
        bool prepare_cloud_profile(const asset::SceneCloudOpticalImage &type_map,
            const asset::SceneCloudOpticalImage &profile_map,
            std::optional<render::CloudProfile> &operation_output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            render::PreparedImageUpload types, profiles;
            if (!prepare_linear_scene_image(type_map.image, types, failure, stop) ||
                !prepare_linear_scene_image(profile_map.image, profiles, failure, stop)) {
                return false;
            }
            operation_output.emplace(
                render::CloudProfile{render::PassResource{"map-cloud-type-map", std::move(types.image), true},
                    render::PassResource{"map-cloud-profiles", std::move(profiles.image), true}});
            return true;
        }

        /** @brief 保持原 BC4 体的 Z 切片顺序，解码为设备可采样的线性 R8。 */
        bool prepare_water_hg_phase(const asset::ImageData &image,
            render::PreparedImageUpload &upload,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::size_t plane_bytes;
            if (!image::encoded_size(image.width, image.height, image.dxgi_format, plane_bytes, failure)) {
                return false;
            }
            std::vector<std::uint8_t> red;
            const std::span<const std::uint8_t> bytes = image.native_payload();
            red.reserve(std::size_t(image.width) * image.height * image.depth);
            for (std::uint32_t z = 0; z < image.depth; ++z) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                image::PixelBuffer plane;
                if (!image::decode_surface({image.width,
                                               image.height,
                                               image.dxgi_format,
                                               bytes.subspan(std::size_t(z) * plane_bytes, plane_bytes)},
                        plane,
                        failure,
                        stop)) {
                    return false;
                }
                if (plane.dxgi_format != 61) {
                    failure = {"invalid_image", "Water HG surface was not decoded as linear R8"};
                    return false;
                }
                red.insert(red.end(), plane.bytes.begin(), plane.bytes.end());
            }
            const render::ImageUploadRequest request{
                image.width, image.height, image.depth, 1, 61, 1, 0, render::ImageDimension::d3, false, false, {}, red};
            return render::prepare_image_upload(request, upload, failure, stop);
        }
        /** @brief 将线性 BC7 噪声的连续原生 mip 解码为设备可采样的 RGBA8 体。 */
        bool prepare_cloud_noise(const asset::ImageData &volume,
            render::PreparedImageUpload &noise,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<image::MipView> original_mips;
            for (const auto &mip : volume.native_mips()) {
                original_mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
            }
            if (original_mips.empty()) {
                original_mips.push_back({0, volume.width, volume.height, volume.depth, 1, volume.native_payload()});
            }
            std::vector<std::vector<std::uint8_t>> decoded;
            std::vector<image::MipView> prepared_mips;
            decoded.reserve(original_mips.size());
            prepared_mips.reserve(original_mips.size());
            for (const auto &mip : original_mips) {
                std::size_t plane_size;
                if (!image::encoded_size(mip.width, mip.height, volume.dxgi_format, plane_size, failure)) {
                    return false;
                }
                if (mip.depth > mip.bytes.size() / plane_size || plane_size * mip.depth != mip.bytes.size()) {
                    failure = {"invalid_image", "Cloud noise bytes differ from the frozen dimensions"};
                    return false;
                }
                auto &bytes = decoded.emplace_back();
                bytes.reserve(std::size_t(mip.width) * mip.height * mip.depth * 4);
                for (std::uint32_t slice = 0; slice < mip.depth; ++slice) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    image::PixelBuffer plane;
                    if (!image::decode_surface({mip.width,
                                                   mip.height,
                                                   volume.dxgi_format,
                                                   mip.bytes.subspan(std::size_t(slice) * plane_size, plane_size)},
                            plane,
                            failure,
                            stop)) {
                        return false;
                    }
                    if (plane.dxgi_format != 28) {
                        failure = {"invalid_image", "Cloud noise was not decoded as linear RGBA8"};
                        return false;
                    }
                    bytes.insert(bytes.end(), plane.bytes.begin(), plane.bytes.end());
                }
                prepared_mips.push_back({mip.level, mip.width, mip.height, mip.depth, 1, bytes});
            }
            const render::ImageUploadRequest request{volume.width,
                volume.height,
                volume.depth,
                1,
                28,
                volume.mip_count,
                0,
                render::ImageDimension::d3,
                false,
                false,
                prepared_mips,
                {}};
            return render::prepare_image_upload(request, noise, failure, stop);
        }

        V neutral_tangent(V n) {
            // Same neutral Duff et al. basis column used by the original glam helper.
            // https://graphics.pixar.com/library/OrthonormalB/paper.pdf
            const auto sign = std::copysign(1.f, n[2]), a = -1.f / (sign + n[2]), b = n[0] * n[1] * a;
            return {b, sign + n[1] * n[1] * a, -n[1]};
        }
        struct Frames {
            std::vector<V> normals;
            std::vector<asset::Vec4> tangents;
            std::vector<std::uint8_t> flags;
        };
        bool frames(const asset::MeshData &mesh,
            Frames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            const auto count = mesh.positions.size();
            std::vector<V> generated(count), tangents(count), bitangents(count);
            const bool generate_tangents = !mesh.tangents && mesh.uvs;
            if (!mesh.normals || generate_tangents) {
                for (std::size_t i = 0; i < mesh.triangles.size(); ++i) {
                    if ((i & 1023) == 0) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    const auto face = mesh.triangles[i];
                    const auto e1 = sub(mesh.positions[face[1]], mesh.positions[face[0]]);
                    const auto e2 = sub(mesh.positions[face[2]], mesh.positions[face[0]]);
                    const auto normal = cross(e1, e2);
                    if (!mesh.normals) {
                        for (const auto v : face) {
                            generated[v] = add(generated[v], normal);
                        }
                    }
                    if (generate_tangents) {
                        const auto &uv = *mesh.uvs;
                        const asset::Vec2 d1{uv[face[1]][0] - uv[face[0]][0], uv[face[1]][1] - uv[face[0]][1]},
                            d2{uv[face[2]][0] - uv[face[0]][0], uv[face[2]][1] - uv[face[0]][1]};
                        const auto determinant = d1[0] * d2[1] - d1[1] * d2[0];
                        const auto area = dot(normal, normal);
                        if (std::abs(determinant) <= 1e-12f || area <= 1e-20f) {
                            continue;
                        }
                        const auto weight = std::sqrt(area);
                        const auto tangent =
                            scale(scale(sub(scale(e1, d2[1]), scale(e2, d1[1])), 1.f / determinant), weight);
                        const auto bitangent =
                            scale(scale(sub(scale(e2, d1[0]), scale(e1, d2[0])), 1.f / determinant), weight);
                        if (!finite(tangent) || !finite(bitangent)) {
                            continue;
                        }
                        for (const auto v : face) {
                            tangents[v] = add(tangents[v], tangent);
                            bitangents[v] = add(bitangents[v], bitangent);
                        }
                    }
                }
            }
            Frames out;
            out.normals.reserve(count);
            out.tangents.reserve(count);
            out.flags.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if ((i & 4095) == 0) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                const auto direction = normalized(mesh.normals ? (*mesh.normals)[i] : generated[i]);
                const auto n = direction.value_or(V{0, 0, 1});
                auto flags = direction ? render::direction_normal : std::uint8_t(0);
                out.normals.push_back(n);
                if (mesh.tangents) {
                    const auto t = (*mesh.tangents)[i];
                    out.tangents.push_back(t);
                    if (normalized(V{t[0], t[1], t[2]})) {
                        flags |= render::direction_tangent;
                    }
                } else {
                    const auto generated_tangent = normalized(sub(tangents[i], scale(n, dot(n, tangents[i]))));
                    if (generated_tangent && direction) {
                        flags |= render::direction_tangent;
                    }
                    const auto t = generated_tangent.value_or(neutral_tangent(n));
                    const auto sign = dot(cross(n, t), bitangents[i]) < 0 ? -1.f : 1.f;
                    out.tangents.push_back({t[0], t[1], t[2], sign});
                }
                out.flags.push_back(flags);
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    namespace {
        render::SceneVertex packed_vertex(const asset::MeshData &source,
            const material::VertexMaterialInputs &inputs,
            const Frames &basis,
            std::size_t i) {
            render::SceneVertex value;
            value.position = inputs.positions ? (*inputs.positions)[i] : source.positions[i];
            value.normal = basis.normals[i];
            value.tangent = basis.tangents[i];
            const auto uv = [&](std::size_t layer) {
                return layer < inputs.texcoords.size() ? inputs.texcoords[layer][i]
                    : layer == 0 && source.uvs         ? (*source.uvs)[i]
                                                       : asset::Vec2{};
            };
            const auto uv0 = uv(0), uv1 = uv(1), uv2 = uv(2), uv3 = uv(3);
            value.texcoords_01 = {uv0[0], uv0[1], uv1[0], uv1[1]};
            value.texcoords_23 = {uv2[0], uv2[1], uv3[0], uv3[1]};
            value.color = std::visit([&](const auto &colors) -> asset::Vec4 {
                if constexpr (std::is_same_v<std::decay_t<decltype(colors)>, asset::Vec4>) {
                    return colors;
                } else {
                    return colors[i];
                }
            }, inputs.colors);
            if (source.skin && !source.skin->reference_pose_only) {
                if (source.skin->weight_blend) {
                    value.weight_blend = source.skin->weight_blend->blend[i];
                } else if (source.skin->uses_dual_quaternion_skinning()) {
                    value.weight_blend = 0;
                }
                for (std::size_t j = 0; j < 4; ++j) {
                    value.joints[j] =
                        std::uint32_t(source.skin->joints[i][j]) | (std::uint32_t(source.skin->joints[i][j + 4]) << 16);
                    value.weights0[j] = source.skin->weights[i][j];
                    value.weights1[j] = source.skin->weights[i][j + 4];
                }
            }
            for (std::size_t layer = 0; layer < 3; ++layer) {
                value.normal_transforms[layer] = layer < inputs.normal_transforms.size()
                    ? inputs.normal_transforms[layer][i]
                    : asset::Vec4{1, 0, 0, 1};
            }
            return value;
        }
        render::SceneVertex subdivision_vertex(
            const asset::SurfaceSubdivision &source, const asset::Vec4 &color, std::size_t i) {
            render::SceneVertex value;
            value.position = source.positions[i];
            value.normal = source.normals[i];
            value.tangent = source.tangents[i];
            value.texcoords_01 = {source.uvs[i][0], source.uvs[i][1], 0, 0};
            value.color = color;
            value.normal_transforms.fill({1, 0, 0, 1});
            return value;
        }
        class NativeVertexSource final : public render::GeometryVertexSource {
        public:
            NativeVertexSource(std::shared_ptr<const void> owner,
                const asset::MeshData &source,
                const material::VertexMaterialInputs *inputs,
                Frames basis,
                bool refine,
                std::shared_ptr<const asset::AppearanceData> appearance,
                std::shared_ptr<const asset::MaterialVertexPreparation> projection)
                : owner(std::move(owner)), source(&source), inputs(inputs), basis(std::move(basis)), refine(refine),
                  appearance(std::move(appearance)), projection(std::move(projection)) {}
            std::size_t size() const override {
                return this->source->positions.size() + (refine ? source->subdivision->positions.size() : 0);
            }
            render::SceneVertex at(std::size_t n) const override {
                const auto &vertex_inputs = inputs ? *inputs : empty;
                if (refine && n >= source->positions.size()) {
                    return subdivision_vertex(*source->subdivision,
                        std::get<asset::Vec4>(vertex_inputs.colors),
                        n - source->positions.size());
                }
                return packed_vertex(*source, vertex_inputs, basis, n);
            }

        private:
            std::shared_ptr<const void> owner;
            const asset::MeshData *source;
            const material::VertexMaterialInputs *inputs;
            Frames basis;
            bool refine;
            std::shared_ptr<const asset::AppearanceData> appearance;
            std::shared_ptr<const asset::MaterialVertexPreparation> projection;
            material::VertexMaterialInputs empty;
        };
        /** @brief 以整个纹理块复制原层，逻辑层号和每层原 UV 均保持不变。 */
        bool pack_water_layer_pages(render::PassImage &image,
            std::array<std::uint32_t, 4> &packing,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // 使用 Vulkan 核心最低图像尺寸和层数，几何可在实际 Context 装配前准备。
            constexpr std::uint32_t page_limit = 256, extent_limit = 4096;
            auto &description = image.description;
            const auto width = description.size.width;
            const auto height = description.size.height;
            const auto layer_count = description.array_layers;
            packing = {width, height, 1, 1};
            if (layer_count <= page_limit) {
                return true;
            }
            const auto requested_per_page = 1 + (layer_count - 1) / page_limit;
            const auto columns = std::min(
                extent_limit / width, static_cast<std::uint32_t>(std::ceil(std::sqrt(double(requested_per_page)))));
            const auto rows = columns ? 1 + (requested_per_page - 1) / columns : 0;
            if (!columns || !rows || rows > extent_limit / height) {
                failure = {"resource_limit", "Water source layers exceed the portable image page layout"};
                return false;
            }
            packing[2] = columns;
            packing[3] = rows;
            const auto per_page = columns * rows;
            const auto page_count = 1 + (layer_count - 1) / per_page;
            const auto block_extent = description.format == VK_FORMAT_BC4_UNORM_BLOCK ? 4u : 1u;
            const auto block_bytes = description.format == VK_FORMAT_BC4_UNORM_BLOCK ? 8u : 2u;
            if (width % block_extent || height % block_extent) {
                failure = {"invalid_content", "Water image layer dimensions are not aligned to its texel blocks"};
                return false;
            }
            const auto row_bytes = std::size_t(width / block_extent) * block_bytes;
            const auto block_rows = height / block_extent;
            const auto page_row_bytes = row_bytes * columns;
            const auto layer_bytes = row_bytes * block_rows;
            render::PassImageUpload packed{
                0, 0, page_count, std::vector<std::byte>(layer_bytes * per_page * page_count)};
            for (const auto &upload : image.uploads) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (upload.first_layer > layer_count || upload.layer_count > layer_count - upload.first_layer ||
                    upload.data.size() != layer_bytes * upload.layer_count) {
                    failure = {"invalid_content", "Water image upload differs from its declared layer range"};
                    return false;
                }
                for (std::uint32_t layer = 0; layer < upload.layer_count; ++layer) {
                    const auto original = upload.first_layer + layer;
                    const auto page = original / per_page;
                    const auto tile = original % per_page;
                    const auto page_offset = std::size_t(page) * layer_bytes * per_page +
                        std::size_t(tile / columns) * block_rows * page_row_bytes + (tile % columns) * row_bytes;
                    for (std::uint32_t row = 0; row < block_rows; ++row) {
                        std::memcpy(packed.data.data() + page_offset + row * page_row_bytes,
                            upload.data.data() + layer * layer_bytes + row * row_bytes,
                            row_bytes);
                    }
                }
            }
            description.size = {width * columns, height * rows};
            description.array_layers = page_count;
            image.uploads.clear();
            image.uploads.push_back(std::move(packed));
            return true;
        }

        /** @brief 按原图层次序合并相同布局的水面图像，并记录每张原图的起始逻辑层。 */
        bool prepare_water_layers(std::span<const asset::SceneWaterImage> images,
            VkFormat format,
            render::PassImage &combined,
            std::vector<std::uint32_t> &first_layers,
            std::array<std::uint32_t, 4> &packing,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            const auto is_constant = [format](const asset::SceneWaterImage &source) {
                if (source.constant_red()) {
                    return true;
                }
                const auto &image = source.image;
                const auto &bytes = image.native_payload();
                return format == VK_FORMAT_BC4_UNORM_BLOCK && image.dxgi_format == 80 && !image.srgb &&
                    image.width == 4 && image.height == 4 && image.depth == 1 && image.array_layers == 1 &&
                    image.selected_mip == 0 && bytes.size() == 8 &&
                    std::ranges::all_of(bytes | std::views::drop(2), [](std::uint8_t bits) {
                    return bits == 0;
                });
            };
            const auto reference = std::ranges::find_if_not(images, is_constant);
            const auto anchor =
                reference == images.end() ? std::size_t{0} : static_cast<std::size_t>(reference - images.begin());
            first_layers.resize(images.size());
            for (std::size_t order = 0; order < images.size(); ++order) {
                const auto index = (anchor + order) % images.size();
                const auto &source = images[index];
                const auto &image = source.image;
                render::ImageUploadRequest request{image.width,
                    image.height,
                    image.depth,
                    image.array_layers,
                    image.dxgi_format,
                    image.mip_count,
                    image.selected_mip,
                    image.dimension == asset::ImageDimension::d2_array ? render::ImageDimension::d2_array
                                                                       : render::ImageDimension::d2,
                    image.srgb,
                    false,
                    {},
                    image.native_payload()};
                std::array<std::uint8_t, 8> constant_block{};
                if (const auto red = source.constant_red()) {
                    // BC4 的两个端点相等，R16 用同字节扩展，两种上传格式都精确保留原 UNORM 红值。
                    constant_block[0] = constant_block[1] = *red;
                    if (format == VK_FORMAT_BC4_UNORM_BLOCK) {
                        request.width = request.height = 4;
                        request.dxgi_format = 80;
                        request.selected_bytes = constant_block;
                    } else {
                        request.dxgi_format = 56;
                        request.selected_bytes = std::span(constant_block).first(2);
                    }
                }
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, failure, cancel)) {
                    return false;
                }
                const auto &description = upload.image.description;
                if (order == 0) {
                    combined.description = description;
                    combined.description.array_view = true;
                    combined.description.array_layers = 0;
                }
                if (description.format != format || description.mip_levels != 1 ||
                    upload.logical_extent.width != description.size.width ||
                    upload.logical_extent.height != description.size.height) {
                    failure = {"unsupported_layout", "Water texture array layers have different layouts"};
                    return false;
                }
                if (description.size.width != combined.description.size.width ||
                    description.size.height != combined.description.size.height) {
                    if (!is_constant(source)) {
                        failure = {"unsupported_layout", "Water texture array layers have different layouts"};
                        return false;
                    }
                    // 将源常量扩展到实际图层宽高，保持任意 UV 下的原值。
                    auto &layer = upload.image.uploads.front();
                    const auto block = layer.data;
                    const auto &reference_upload = combined.uploads.front();
                    layer.data.resize(reference_upload.data.size() / reference_upload.layer_count);
                    for (std::size_t offset = 0; offset < layer.data.size(); offset += block.size()) {
                        std::ranges::copy(block, layer.data.begin() + offset);
                    }
                }
                const auto first = combined.description.array_layers;
                first_layers[index] = first;
                for (auto &layer : upload.image.uploads) {
                    layer.first_layer += first;
                    combined.uploads.push_back(std::move(layer));
                }
                combined.description.array_layers += description.array_layers;
            }
            return pack_water_layer_pages(combined, packing, failure, cancel);
        }
        /** @brief 合并相同上传布局的水面图像数组，逐层保留实际可用的原 mip。 */
        bool prepare_water_image_array(std::span<const asset::SceneWaterImage *const> sources,
            render::PassImage &output,
            std::vector<std::uint32_t> &first_layers,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            bool use_source_color_space = false) {
            first_layers.reserve(sources.size());
            for (const auto *source : sources) {
                const auto &data = source->image;
                std::vector<image::MipView> mips;
                mips.reserve(data.native_mips().size());
                for (const auto &mip : data.native_mips()) {
                    mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
                }
                const render::ImageUploadRequest request{data.width,
                    data.height,
                    data.depth,
                    data.array_layers,
                    data.dxgi_format,
                    data.mip_count,
                    data.selected_mip,
                    data.dimension == asset::ImageDimension::d2_array ? render::ImageDimension::d2_array
                                                                      : render::ImageDimension::d2,
                    use_source_color_space && data.srgb,
                    false,
                    mips,
                    data.native_payload()};
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, failure, cancel)) {
                    return false;
                }
                auto &image = upload.image;
                const auto &description = image.description;
                if (first_layers.empty()) {
                    output.description = description;
                    output.description.array_view = true;
                    output.description.array_layers = 0;
                }
                const auto first_layer = output.description.array_layers;
                first_layers.push_back(first_layer);
                for (auto &span : image.uploads) {
                    span.first_layer += first_layer;
                    output.uploads.push_back(std::move(span));
                }
                output.description.array_layers += description.array_layers;
            }
            return true;
        }

        /** @brief 将只含相同 BC5 选择值的原驻留层保留为无需纹理过滤的 RG 常量。 */
        std::optional<asset::Vec2> constant_water_flow(const asset::SceneWaterImage &texture, std::uint32_t layer) {
            if (texture.constant_red()) {
                const auto &bytes = texture.image.native_payload();
                return asset::Vec2{float(bytes[0]) / 255.0f, float(bytes[1]) / 255.0f};
            }
            const auto &image = texture.image;
            const auto &bytes = image.native_payload();
            if (image.dxgi_format != 83 || image.width != 4 || image.height != 4 || image.mip_count != 1 ||
                bytes.size() != std::size_t(image.array_layers) * 16 || layer >= image.array_layers) {
                return std::nullopt;
            }
            const auto block = std::span(bytes).subspan(std::size_t(layer) * 16, 16);
            const auto all_select_first = [](std::span<const std::uint8_t> selectors) {
                return std::ranges::all_of(selectors, [](std::uint8_t value) {
                    return value == 0;
                });
            };
            if (all_select_first(block.subspan(2, 6)) && all_select_first(block.subspan(10, 6))) {
                return asset::Vec2{float(block[0]) / 255.0f, float(block[8]) / 255.0f};
            }
            return std::nullopt;
        }

        /** @brief 按原 CPU 的中点进位和有限饱和规则编码 World 回退探针。 */
        std::uint32_t encode_world_probe_half(float value) {
            const auto bits = std::bit_cast<std::uint32_t>(value);
            const auto sign = (bits >> 16) & 0x8000u;
            const auto magnitude = bits & 0x7fffffffu;
            if (magnitude < 0x33000000u) {
                return sign;
            }
            if (magnitude >= 0x477fd000u) {
                return sign | 0x7bffu;
            }
            const auto normalized = magnitude < 0x38800000u
                ? ((magnitude & 0x7fffffu) | 0x800000u) >> (113 - (magnitude >> 23))
                : magnitude - 0x38000000u;
            return sign | ((normalized + 0x1000u) >> 13);
        }

        /** @brief 选择 World 光照状态行。只有状态表非空时调用。 */
        std::size_t select_fallback_probe_state(const asset::SceneFallbackProbes &probes, std::size_t state) {
            const auto selected = state < probes.lighting_state_limit.value_or(1) ? state : 0;
            const auto mask = std::uint64_t{1} << selected;
            // MP 087bee99–087beee3 / SP 0862fbe9–0862fc33 使用首个匹配行，缺省取行 0。
            const auto row = std::ranges::find_if(probes.states, [mask](const auto &candidate) {
                return (candidate.selection_mask.value_or(0) & mask) != 0;
            });
            return row == probes.states.end() ? 0 : static_cast<std::size_t>(row - probes.states.begin());
        }

        /** @brief 准备天空间接光帧资源，状态行共用遮罩、高度与块图集。 */
        bool prepare_map_sky_irradiance(const asset::SceneSkySvd &source,
            const std::optional<asset::SceneFallbackProbes> &fallback,
            SceneGeometry &output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            if ((source.variants.empty() && !source.boundary_coefficients && !source.boundary_projection) ||
                (source.blocks && !source.blocks->secondary_distance)) {
                return true;
            }
            auto result = std::make_shared<render::MapSkyIrradiance>();
            const auto upload = [&](const asset::ImageData &image, std::shared_ptr<const render::PassImage> &resource) {
                auto dimension = render::ImageDimension::d2;
                if (image.dimension == asset::ImageDimension::d3) {
                    dimension = render::ImageDimension::d3;
                } else if (image.dimension == asset::ImageDimension::d2_array) {
                    dimension = render::ImageDimension::d2_array;
                }
                render::PreparedImageUpload prepared;
                if (!render::prepare_image_upload({image.width,
                                                      image.height,
                                                      image.depth,
                                                      image.array_layers,
                                                      image.dxgi_format,
                                                      image.mip_count,
                                                      image.selected_mip,
                                                      dimension,
                                                      false,
                                                      false,
                                                      {},
                                                      image.native_payload(),
                                                      image.dxgi_format == 42},
                        prepared,
                        failure,
                        cancel)) {
                    return false;
                }
                resource = std::make_shared<render::PassImage>(std::move(prepared.image));
                return true;
            };
            if (!upload(source.detail_mask.image, result->detail_mask) ||
                !upload(source.height_map.image, result->height)) {
                return false;
            }
            auto &params = result->parameters;
            params.bounds = {source.minimum_xy[0], source.minimum_xy[1], source.maximum_xy[0], source.maximum_xy[1]};
            params.height_ranges = source.column_height_ranges;
            params.height_uv = source.height_uv;
            params.basis_uv = source.basis_uv;
            params.depth_and_normal = {source.depth_uv[0], source.depth_uv[1], source.normal_offset, 0.f};
            params.direct_world = source.source_layout == asset::SceneSkySvd::SourceLayout::direct_world;
            params.baked_volume_blend_radius = source.baked_volume_blend_radius.value_or(0);
            for (std::size_t index = 0; index < params.color.size(); ++index) {
                std::ranges::copy(source.lighting_colors[index], params.color[index].begin());
            }
            if (source.blocks) {
                const auto &blocks = *source.blocks;
                if (!upload(blocks.indirection.image, result->indirection) ||
                    !upload(blocks.atlas.image, result->blocks)) {
                    return false;
                }
                params.block_scale = {blocks.cell_scale[0],
                    blocks.cell_scale[1],
                    blocks.indirection_scale[0],
                    blocks.indirection_scale[1]};
                params.block_extent_distance = {blocks.atlas_inv_extent[0],
                    blocks.atlas_inv_extent[1],
                    (*blocks.secondary_distance)[0],
                    (*blocks.secondary_distance)[1]};
            }
            const auto pack_probe = [](const asset::SceneFallbackProbe &probe) {
                render::MapSkyIrradiance::FallbackCoefficients packed;
                for (std::size_t channel = 0; channel < packed.size(); ++channel) {
                    std::ranges::copy(std::span(probe).subspan(channel * 9, 4), packed[channel].begin());
                }
                return packed;
            };
            if (fallback) {
                if (params.direct_world) {
                    // 0571be53–0571be89 默认视图从原变体 0 读取，越界时改用内联行。
                    params.depth_and_normal[3] = 1.f;
                    params.fallback = pack_probe(
                        fallback->variants.empty() ? fallback->inline_probe : fallback->variants.front());
                } else if (fallback->variants.empty()) {
                    params.depth_and_normal[3] = 1.f;
                    params.fallback = pack_probe(fallback->inline_probe);
                } else if (fallback->root_view_regions && !fallback->root_view_regions->rows.empty()) {
                    auto views = std::make_shared<render::MapSkyIrradiance::ViewFallback>();
                    views->first_on_miss = fallback->root_view_regions->first_on_miss;
                    views->inline_probe = pack_probe(fallback->inline_probe);
                    for (const auto &region : fallback->root_view_regions->rows) {
                        views->regions.push_back(region ? std::optional{render::MapSkyIrradiance::ViewRegion{
                                                              region->center, region->half_extent}}
                                                        : std::nullopt);
                    }
                    std::ranges::transform(fallback->variants, std::back_inserter(views->variants), pack_probe);
                    result->view_fallback = std::move(views);
                }
            }
            if (source.boundary_projection && !result->view_fallback && params.depth_and_normal[3] == 0.f) {
                return true;
            }
            result->boundary_projection = source.boundary_projection;
            struct PreparedFallback {
                std::uint64_t mask = 0;
                std::uint32_t row = 0;
                std::shared_ptr<const render::PassImage> dc, bands;
                std::optional<render::MapSkyIrradiance::StateFallback> state_probe;
            };
            std::vector<PreparedFallback> fallback_states;
            if (fallback && !fallback->states.empty()) {
                // MP 086e055f–086e05de / SP 08559da9–08559e2a 优先用有效的多视区单状态原变体。
                const bool use_state_probe =
                    result->view_fallback && (fallback->states.size() > 1 || fallback->variants.size() < 2);
                std::vector<std::uint64_t> masks(fallback->states.size());
                for (std::size_t state = 0; state < 64; ++state) {
                    masks[select_fallback_probe_state(*fallback, state)] |= std::uint64_t{1} << state;
                }
                for (std::uint32_t index = 0; index < fallback->states.size(); ++index) {
                    const auto &state = fallback->states[index];
                    if ((!state.sky_textures && !use_state_probe) || !masks[index]) {
                        continue;
                    }
                    auto &prepared = fallback_states.emplace_back(PreparedFallback{masks[index], index, {}, {}, {}});
                    if (state.sky_textures) {
                        const auto &textures = *state.sky_textures;
                        if (!upload(textures.dc, prepared.dc) || !upload(textures.bands, prepared.bands)) {
                            return false;
                        }
                    }
                    if (use_state_probe && (source.boundary_projection || !state.sky_textures)) {
                        prepared.state_probe = render::MapSkyIrradiance::StateFallback{
                            index, state.scale_exponent, pack_probe(state.coefficients)};
                    }
                }
            }
            const auto bind_fallback = [](render::MapSkyIrradiance &resources, const PreparedFallback &prepared) {
                resources.state_fallback = prepared.state_probe;
                if (prepared.dc) {
                    resources.fallback_dc = prepared.dc;
                    resources.fallback_bands = prepared.bands;
                    resources.fallback_source_row = prepared.row;
                    resources.parameters.depth_and_normal[3] = 2.f;
                }
            };
            const auto prepare_state = [&](const auto &state,
                                           std::optional<std::uint32_t> row,
                                           std::shared_ptr<render::MapSkyIrradiance> &target) {
                if (!state.boundary_coefficients && !source.boundary_projection) {
                    return true;
                }
                auto resources = std::make_shared<render::MapSkyIrradiance>(*result);
                if (!upload(state.coefficients.image, resources->coefficients) ||
                    !upload(state.basis.image, resources->basis)) {
                    return false;
                }
                resources->source_row = row;
                auto &state_parameters = resources->parameters;
                std::ranges::copy(state.coefficient_bias, state_parameters.coefficient_bias.begin());
                std::ranges::copy(state.coefficient_scale, state_parameters.coefficient_scale.begin());
                state_parameters.basis_bias = state.basis_bias;
                if (state.boundary_coefficients) {
                    state_parameters.boundary = *state.boundary_coefficients;
                }
                target = std::move(resources);
                return true;
            };
            if (source.variants.empty()) {
                std::shared_ptr<render::MapSkyIrradiance> resources;
                if (!prepare_state(source, std::nullopt, resources)) {
                    return false;
                }
                const auto prepared = std::ranges::find_if(fallback_states, [](const auto &candidate) {
                    return (candidate.mask & 1u) != 0;
                });
                if (resources && prepared != fallback_states.end()) {
                    bind_fallback(*resources, *prepared);
                }
                output.map_sky_irradiance = std::move(resources);
                return true;
            }
            for (std::uint32_t index = 0; index < source.variants.size(); ++index) {
                const auto &state = source.variants[index];
                std::shared_ptr<render::MapSkyIrradiance> resources;
                if (!prepare_state(state, index, resources)) {
                    return false;
                }
                auto remaining = state.mask;
                if (resources) {
                    for (const auto &prepared : fallback_states) {
                        const auto matched = remaining & prepared.mask;
                        if (!matched) {
                            continue;
                        }
                        auto selected = std::make_shared<render::MapSkyIrradiance>(*resources);
                        bind_fallback(*selected, prepared);
                        output.map_sky_irradiance_variants.push_back({matched, std::move(selected)});
                        remaining &= ~matched;
                    }
                }
                if (remaining || !state.mask) {
                    output.map_sky_irradiance_variants.push_back({remaining, std::move(resources)});
                }
            }
            return true;
        }

        /** @brief 为普通静态探针合并 BC6H 页，逐 mip 保持原探针内的块顺序。 */
        bool prepare_reflection_lighting(const asset::SceneReflectionProbes &source,
            std::shared_ptr<const render::MapReflectionLighting> &output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            const bool linear_sampling = !source.environment_brdf && source.angular_lut.source.asset_id.empty() &&
                source.roughness_lut.source.asset_id.empty();
            if (!source.environment_brdf && !linear_sampling) {
                return true;
            }
            std::vector<const asset::SceneReflectionProbe *> ordered;
            for (const auto &partition : source.partitions) {
                for (const auto &probe : partition.probes) {
                    if (!probe.statically_disabled && probe.octahedron && probe.response &&
                        !probe.response->runtime_selection) {
                        ordered.push_back(&probe);
                    }
                }
            }
            if (ordered.empty()) {
                return true;
            }
            std::ranges::sort(ordered, {}, &asset::SceneReflectionProbe::candidate);
            auto result = std::make_shared<render::MapReflectionLighting>(
                render::MapReflectionLighting{{}, {"", render::PassImage{}, true}, {}});
            std::vector<const asset::ImageData *> layers;
            std::map<std::uint32_t, std::uint32_t> layer_indices;
            for (const auto *probe : ordered) {
                const auto &response = *probe->response;
                const auto [found, added] =
                    layer_indices.try_emplace(*probe->octahedron, static_cast<std::uint32_t>(layers.size()));
                if (added) {
                    layers.push_back(&source.octahedra[*probe->octahedron].image);
                }
                auto &row = result->probes.emplace_back();
                const float radiance =
                    linear_sampling ? response.radiance[0] : std::min(65504.f, std::abs(response.radiance[0]));
                row.center_radiance = {probe->center[0], probe->center[1], probe->center[2], radiance};
                row.origin_parallax = {
                    probe->origin[0], probe->origin[1], probe->origin[2], response.bypass_parallax ? 0.f : 1.f};
                row.orientation = response.orientation;
                row.planes = probe->parallax_planes;
                row.indices[0] = found->second;
                row.indices[1] = probe->priority;
                // FF24 线性采样使用原 bit 15。FF25 MP 086f12ac / SP 0856a89b 使用盒边缘宽度 5 的倒数。
                if (response.directional_edge_fade) {
                    row.inverse_fade_positive[3] = linear_sampling ? 1.f : 1.f / 5.f;
                }
                row.inverse_fade_negative[3] = response.limit_to_scene_irradiance ? 1.f : 0.f;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const auto &direction = probe->axes[axis];
                    row.axes[axis] = {direction[0], direction[1], direction[2], probe->half_extent[axis]};
                    row.inverse_fade_positive[axis] = 1.f / probe->positive_fade_width[axis];
                    row.inverse_fade_negative[axis] = 1.f / probe->negative_fade_width[axis];
                }
            }

            // 将探针分组到不超过 Vulkan 最小保证容量的 256 个数组层，保留各个源 mip。
            const auto count = static_cast<std::uint32_t>(layers.size());
            std::uint32_t tiles_per_axis = 1;
            while (count > 256u * tiles_per_axis * tiles_per_axis) {
                tiles_per_axis *= 2;
            }
            const auto layers_per_page = tiles_per_axis * tiles_per_axis;
            const auto pages = (count - 1) / layers_per_page + 1;
            constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            render::PassImage octahedra{
                {{256u * tiles_per_axis, 256u * tiles_per_axis}, VK_FORMAT_BC6H_UFLOAT_BLOCK, usage}, {}};
            octahedra.description.mip_levels = 6;
            octahedra.description.array_layers = pages;
            octahedra.description.array_view = true;
            for (std::uint32_t mip = 0; mip < octahedra.description.mip_levels; ++mip) {
                const std::size_t block_rows = 64u >> mip, bytes_per_row = block_rows * 16u;
                const auto page_stride = bytes_per_row * tiles_per_axis;
                const auto page_bytes = page_stride * block_rows * tiles_per_axis;
                auto &upload = octahedra.uploads.emplace_back(
                    render::PassImageUpload{mip, 0, pages, std::vector<std::byte>(page_bytes * pages)});
                for (std::uint32_t i = 0; i < count; ++i) {
                    if (cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto tile = i % layers_per_page;
                    const auto page = i / layers_per_page;
                    const auto base = page * page_bytes + tile / tiles_per_axis * block_rows * page_stride +
                        tile % tiles_per_axis * bytes_per_row;
                    const auto &data = layers[i]->native_mips()[mip].bytes;
                    for (std::size_t row = 0; row < block_rows; ++row) {
                        std::memcpy(upload.data.data() + base + row * page_stride,
                            data.data() + row * bytes_per_row,
                            bytes_per_row);
                    }
                }
            }
            for (auto &row : result->probes) {
                row.indices[2] = tiles_per_axis;
            }
            if (source.environment_brdf) {
                const auto &ggx = source.environment_brdf->image;
                render::PreparedImageUpload ggx_upload;
                if (!render::prepare_image_upload({ggx.width,
                                                      ggx.height,
                                                      1,
                                                      1,
                                                      ggx.dxgi_format,
                                                      1,
                                                      0,
                                                      render::ImageDimension::d2,
                                                      false,
                                                      false,
                                                      {},
                                                      ggx.native_payload()},
                        ggx_upload,
                        failure,
                        cancel)) {
                    return false;
                }
                result->surface_ggx = render::PassResource{"", std::move(ggx_upload.image), true};
            }
            result->octahedra = {"", std::move(octahedra), true};
            output = std::move(result);
            return true;
        }

        /** @brief 准备已核验普通视图流向分支所需的原生纹理和层索引。 */
        bool prepare_water_moving_normals(const asset::SceneWater &source,
            std::optional<render::WaterMovingNormals> &output,
            std::vector<std::uint32_t> &profile_indices,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            if (!source.moving_normal_distance || !source.flow_velocity_scale || *source.flow_velocity_scale == 0 ||
                !source.optics || source.optics->moving_normals.empty() || source.flow_maps.empty()) {
                return true;
            }
            const auto compatible = [](std::span<const asset::SceneWaterImage *const> images) {
                const auto &first = images.front()->image;
                const auto &first_mips = first.native_mips();
                if (first_mips.empty()) {
                    return false;
                }
                return std::ranges::all_of(images, [&](const asset::SceneWaterImage *source_image) {
                    const auto &image = source_image->image;
                    const auto &mips = image.native_mips();
                    return mips.size() == first_mips.size() && image.dxgi_format == first.dxgi_format &&
                        mips.front().width == first_mips.front().width &&
                        mips.front().height == first_mips.front().height;
                });
            };
            std::vector<const asset::SceneWaterImage *> flow_sources, normal_sources;
            std::vector<std::uint32_t> flow_batches(source.flow_maps.size(), UINT32_MAX);
            std::vector<render::WaterFlowTile> tiles(source.tiles.size());
            bool active = false;
            for (std::size_t i = 0; i < source.tiles.size(); ++i) {
                const auto &tile = source.tiles[i];
                if (!tile.flow || tile.flow->uses_alternate ||
                    !std::ranges::any_of(tile.optical_layers, [&](const asset::SceneWaterOpticalLayer &layer) {
                    const auto &normal = source.optics->profiles[layer.profile].moving_normal;
                    return normal && normal->texture.has_value();
                })) {
                    continue;
                }
                const auto &flow = source.flow_maps[tile.flow->image];
                auto &row = tiles[i];
                if (const auto value = constant_water_flow(flow, tile.flow->layer)) {
                    row.constant_rg = *value;
                    row.kind = 2;
                } else {
                    auto &batch = flow_batches[tile.flow->image];
                    if (batch == UINT32_MAX) {
                        batch = static_cast<std::uint32_t>(flow_sources.size());
                        flow_sources.push_back(&flow);
                    }
                    row.layer = tile.flow->layer;
                    row.kind = 1;
                }
                active = true;
            }
            if (!active) {
                return true;
            }
            for (const auto &image : source.optics->moving_normals) {
                normal_sources.push_back(&image);
            }
            if (flow_sources.empty()) {
                // 只有原常量流向时，保持一张真实源图完成静态资源布局。着色只读取常量分支。
                flow_sources.push_back(&source.flow_maps.front());
            }
            if (!compatible(flow_sources) || !compatible(normal_sources)) {
                return true;
            }
            render::PassImage flow_atlas, normal_atlas;
            std::vector<std::uint32_t> flow_layers, normal_layers;
            if (!prepare_water_image_array(flow_sources, flow_atlas, flow_layers, failure, cancel) ||
                !prepare_water_image_array(normal_sources, normal_atlas, normal_layers, failure, cancel)) {
                return false;
            }
            for (std::size_t i = 0; i < tiles.size(); ++i) {
                if (tiles[i].kind == 1) {
                    tiles[i].layer += flow_layers[flow_batches[source.tiles[i].flow->image]];
                }
            }
            profile_indices.resize(source.optics->profiles.size(), UINT32_MAX);
            std::vector<render::WaterMovingNormalLayer> layers;
            for (std::size_t i = 0; i < source.optics->profiles.size(); ++i) {
                const auto &normal = source.optics->profiles[i].moving_normal;
                if (!normal || !normal->texture) {
                    continue;
                }
                profile_indices[i] = static_cast<std::uint32_t>(layers.size());
                layers.push_back({{normal->uv_scale[0],
                                      normal->uv_scale[1],
                                      normal->velocity_scale_bias[0],
                                      normal->velocity_scale_bias[1]},
                    {normal->world_frequency, normal->speed_multiplier, normal->cell_frequency, normal->cell_uv_scale},
                    normal->flow_mip_floor,
                    normal->slope_scale,
                    normal_layers[*normal->texture]});
            }
            output = render::WaterMovingNormals{{"water-flow-images", std::move(flow_atlas), true},
                {"water-moving-normal-images", std::move(normal_atlas), true},
                std::move(tiles),
                std::move(layers),
                {*source.flow_velocity_scale,
                    (*source.moving_normal_distance)[0],
                    (*source.moving_normal_distance)[1],
                    float(source.texture_extent)}};
            return true;
        }

        /** @brief 同布局的原水面图像共用数组，保留原分辨率、颜色空间和 mip 链。 */
        struct WaterImageAtlas {
            std::vector<const asset::SceneWaterImage *> sources;
            std::map<const asset::SceneWaterImage *, std::uint32_t> layers;
            std::uint32_t layer_count = 0;

            std::optional<std::uint32_t> insert(const asset::SceneWaterImage &source) {
                if (const auto known = layers.find(&source); known != layers.end()) {
                    return known->second;
                }
                const auto &image = source.image;
                if (!sources.empty()) {
                    const auto &first = sources.front()->image;
                    if (image.dxgi_format != first.dxgi_format || image.srgb != first.srgb ||
                        image.width != first.width || image.height != first.height || image.selected_mip != first.selected_mip ||
                        image.mip_count != first.mip_count || image.native_mips().size() != first.native_mips().size()) {
                        return std::nullopt;
                    }
                }
                if (image.array_layers > UINT32_MAX - layer_count) {
                    return std::nullopt;
                }
                sources.push_back(&source);
                const auto first_layer = layer_count;
                layers.emplace(&source, first_layer);
                layer_count += image.array_layers;
                return first_layer;
            }

            bool prepare(std::string id,
                std::optional<render::PassResource> &output,
                diagnostics::Failure &failure,
                std::stop_token cancel) const {
                if (sources.empty()) {
                    return true;
                }
                render::PassImage image;
                std::vector<std::uint32_t> unused_first_layers;
                if (!prepare_water_image_array(sources, image, unused_first_layers, failure, cancel, true)) {
                    return false;
                }
                output = render::PassResource{std::move(id), std::move(image), true};
                return true;
            }
        };

        /** @brief 按原尺寸和 mip 布局为水面纹理分组，返回固定图集和原层号。 */
        void bind_water_image_atlas(std::vector<WaterImageAtlas> &atlases,
            const asset::SceneWaterImage &image,
            std::uint32_t &atlas_index,
            std::uint32_t &layer_index) {
            for (std::size_t atlas = 0; atlas < atlases.size(); ++atlas) {
                if (const auto layer = atlases[atlas].insert(image)) {
                    atlas_index = static_cast<std::uint32_t>(atlas);
                    layer_index = *layer;
                    return;
                }
            }
            atlas_index = static_cast<std::uint32_t>(atlases.size());
            layer_index = *atlases.emplace_back().insert(image);
        }

        /** @brief 原代码纹素只读一次。RGB 按采样视图解码，alpha 保持线性。 */
        std::optional<std::array<float, 4>> water_foam_constant(const asset::ImageData &image) {
            const auto &bytes = image.native_payload();
            if ((image.dxgi_format != 28 && image.dxgi_format != 29) || image.width != 1 || image.height != 1 ||
                image.array_layers != 1 || image.selected_mip != 0 || bytes.size() != 4) {
                return std::nullopt;
            }
            std::array<float, 4> values;
            for (std::size_t channel = 0; channel < values.size(); ++channel) {
                const float v = float(bytes[channel]) / 255.0f;
                values[channel] = image.srgb && channel < 3
                    ? (v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f))
                    : v;
            }
            return values;
        }

        /** @brief 从原单纹素数组或代码回退图取得有效层的 alpha，并应用原剖面仿射系数。 */
        bool water_foam_base_alpha(const asset::SceneWaterOptics &optics,
            const asset::SceneWaterOpticalProfile &profile,
            const asset::SceneWaterLocalFoam &local,
            std::array<float, 4> &output) {
            if (local.texture_coverage_scale_bias[0] == 0.0f) {
                return true;
            }
            if (!profile.base_surface_layers || !profile.base_surface_alpha_scale_bias || !optics.base_surface ||
                !optics.base_surface->texture) {
                return false;
            }
            const auto &image = optics.base_surface->texture->image;
            const auto &bytes = image.native_payload();
            if ((image.dxgi_format != 28 && image.dxgi_format != 29) || image.width != 1 || image.height != 1 ||
                bytes.size() != std::size_t(image.array_layers) * 4) {
                return false;
            }
            for (std::size_t band = 0; band < output.size(); ++band) {
                const auto layer = (*profile.base_surface_layers)[band];
                if (layer != std::trunc(layer) || layer < 0 || layer >= float(image.array_layers)) {
                    return false;
                }
                const auto &coefficients = (*profile.base_surface_alpha_scale_bias)[band];
                const float alpha = bytes[static_cast<std::size_t>(layer) * 4 + 3] * (1.0f / 255.0f);
                output[band] = alpha * coefficients[0] + coefficients[1];
            }
            return true;
        }

        /** @brief 准备已核验的局部动画支路，按剖面与瓦片保留各自的原输入。 */
        bool prepare_water_local_foam(const asset::SceneWater &source,
            std::optional<render::WaterLocalFoam> &output,
            std::vector<std::uint32_t> &profile_indices,
            WaterImageAtlas &depths,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            const auto &optics = *source.optics;
            const auto &format = optics.source.identity.format_version;
            if (!optics.local_foam_phase || !source.texture_extent ||
                (format != "24" && format != "25")) {
                return true;
            }
            std::vector<WaterImageAtlas> masks, details;
            WaterImageAtlas directions, flows;
            std::vector<render::WaterLocalFoamProfile> profiles;
            profile_indices.resize(optics.profiles.size(), UINT32_MAX);
            for (std::size_t index = 0; index < optics.profiles.size(); ++index) {
                const auto &profile = optics.profiles[index];
                if (!profile.surface_response || !profile.surface_response->foam) {
                    continue;
                }
                const auto &local = profile.surface_response->foam->local;
                // FF24 普通视图 036c9ec0 清零 cb5[17].zw，036c8da0 上传时保留原值。
                // 因此原 PS8 %1365 关闭细节采样，已知的主遮罩仍正常参与 %1472。
                if (!local || !local->motion || !local->motion->animated_mask.texture) {
                    continue;
                }
                const auto &motion = *local->motion;
                if (motion.phase_period <= 0.0f || motion.phase_frequency <= 0.0f) {
                    continue;
                }
                render::WaterLocalFoamProfile row{};
                if (!water_foam_base_alpha(optics, profile, *local, row.base_alpha)) {
                    continue;
                }
                const auto &mask = optics.projected_foam_masks[*motion.animated_mask.texture];
                if (const auto constant = water_foam_constant(mask.image)) {
                    row.constant_mask = (*constant)[0];
                } else {
                    bind_water_image_atlas(masks, mask, row.mask_atlas, row.mask_layer);
                }
                if (motion.phase_speed != 0.0f && motion.direction_strength != 0.0f) {
                    if (!motion.direction.texture) {
                        continue;
                    }
                    const auto &direction = optics.local_foam_images[*motion.direction.texture];
                    if (const auto constant = water_foam_constant(direction.image)) {
                        std::ranges::copy_n(constant->begin(), 3, row.constant_direction.begin());
                    } else if (const auto layer = directions.insert(direction)) {
                        row.direction_layer = *layer;
                    } else {
                        continue;
                    }
                }
                row.coverage_scale_bias = {local->depth_coverage_scale_bias[0], local->depth_coverage_scale_bias[1],
                    local->texture_coverage_scale_bias[0], local->texture_coverage_scale_bias[1]};
                row.coordinates = {motion.mask_direction_frequency[0], motion.mask_direction_frequency[1],
                    motion.coordinate_offset_scale, motion.direction_strength};
                row.phase = {motion.phase_speed, motion.phase_period, motion.phase_frequency, motion.phase_variation_frequency};
                row.response = {motion.tile_flow_mix, motion.mask_scale_bias[0], motion.mask_scale_bias[1], 0};
                row.drive = motion.drive_scale_bias;
                row.remap_width = local->coverage_remap_width.value_or(-1.0f);
                // FF24 cb5[17].zw 保持零。FF25 普通视图上传非零的细节淡出。
                if (format == "25" && local->detail && local->detail->image.texture &&
                    local->detail->red_scale_bias_slope && local->detail->coverage_scale != 0.0f) {
                    const auto &detail = *local->detail;
                    const auto &image = optics.local_foam_images[*detail.image.texture];
                    bind_water_image_atlas(details, image, row.detail_atlas, row.detail_layer);
                    row.detail_sampling = {detail.uv_scale[0], detail.uv_scale[1],
                        detail.edge_width_power[0], detail.edge_width_power[1]};
                    const auto &decode = *detail.red_scale_bias_slope;
                    row.detail_response = {decode[0], decode[1], decode[2], detail.coverage_scale};
                }
                profile_indices[index] = static_cast<std::uint32_t>(profiles.size());
                profiles.push_back(row);
            }
            if (profiles.empty()) {
                return true;
            }
            std::vector<render::WaterFlowTile> tiles(source.tiles.size());
            for (std::size_t index = 0; index < source.tiles.size(); ++index) {
                const auto &tile = source.tiles[index];
                if (!std::ranges::any_of(tile.optical_layers, [&](const auto &layer) {
                        return profile_indices[layer.profile] != UINT32_MAX;
                    })) {
                    continue;
                }
                auto &row = tiles[index];
                if (tile.depth && tile.depth->image && !tile.depth->code_image) {
                    // 共用图集先保留原泡沫片段的深度图布局，再接收波浪顶点的其他瓦片。
                    depths.insert(source.depth_maps[*tile.depth->image]);
                }
                if (tile.flow && !tile.flow->uses_alternate && source.flow_velocity_scale) {
                    const auto &image = source.flow_maps[tile.flow->image];
                    if (const auto flow = constant_water_flow(image, tile.flow->layer)) {
                        row.kind = 2;
                        row.constant_rg = *flow;
                    } else if (const auto layer = flows.insert(image)) {
                        row.kind = 1;
                        row.layer = *layer + tile.flow->layer;
                    }
                }
            }
            render::PreparedImageUpload phase;
            if (!prepare_linear_scene_image(optics.local_foam_phase->image, phase, failure, cancel)) {
                return false;
            }
            render::WaterLocalFoam prepared{{"water-foam-phase", std::move(phase.image), true}};
            for (std::size_t index = 0; index < masks.size(); ++index) {
                std::optional<render::PassResource> atlas;
                if (!masks[index].prepare("water-foam-mask/" + std::to_string(index), atlas, failure, cancel)) {
                    return false;
                }
                prepared.masks.push_back(std::move(*atlas));
            }
            for (std::size_t index = 0; index < details.size(); ++index) {
                std::optional<render::PassResource> atlas;
                if (!details[index].prepare("water-foam-detail/" + std::to_string(index), atlas, failure, cancel)) {
                    return false;
                }
                prepared.details.push_back(std::move(*atlas));
            }
            if (!directions.prepare("water-foam-direction", prepared.directions, failure, cancel) ||
                !flows.prepare("water-foam-flow", prepared.flows, failure, cancel)) {
                return false;
            }
            prepared.profiles = std::move(profiles);
            prepared.tiles = std::move(tiles);
            prepared.tile_extent = float(source.texture_extent);
            prepared.flow_scale = source.flow_velocity_scale.value_or(0.0f);
            output = std::move(prepared);
            return true;
        }


        /** @brief 准备水面原始遮罩及显式高度图，供前向检查通道复用。 */
        bool prepare_water_coverage(const asset::SceneWater &source,
            bool native_water_sunlight,
            std::shared_ptr<const render::WaterCoverage> &output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            render::PassImage masks;
            std::vector<std::uint32_t> mask_layers, height_layers;
            std::array<std::array<std::uint32_t, 4>, 3> layer_pages{};
            if (!prepare_water_layers(
                    source.masks, VK_FORMAT_BC4_UNORM_BLOCK, masks, mask_layers, layer_pages[0], failure, cancel)) {
                return false;
            }
            std::optional<render::PassResource> heights;
            if (!source.height_maps.empty()) {
                render::PassImage image;
                if (!prepare_water_layers(source.height_maps,
                        VK_FORMAT_R16_UNORM,
                        image,
                        height_layers,
                        layer_pages[1],
                        failure,
                        cancel)) {
                    return false;
                }
                heights = render::PassResource{"water-heights", std::move(image), true};
            }
            render::WaterCoverage water{
                render::PassResource{"water-masks", std::move(masks), true}, std::move(heights), {}};
            std::vector<std::uint32_t> optical_mask_layers;
            std::vector<std::uint32_t> moving_normal_profiles;
            std::vector<std::uint32_t> foam_color_layers;
            std::vector<std::uint32_t> local_foam_profiles;
            WaterImageAtlas depths;
            std::vector<WaterImageAtlas> wave_depth_atlases, thin_film_depths, thin_film_masks;
            bool has_thin_film = false;
            if (source.optics) {
                render::PassImage optical_masks;
                if (!prepare_water_layers(source.optics->masks,
                        VK_FORMAT_BC4_UNORM_BLOCK,
                        optical_masks,
                        optical_mask_layers,
                        layer_pages[2],
                        failure,
                        cancel)) {
                    return false;
                }
                water.transmission.emplace(render::WaterTransmission{
                    render::PassResource{"water-optical-masks", std::move(optical_masks), true}, {}});
                water.transmission->native_water_sunlight = native_water_sunlight;
                water.transmission->depth_reference_extent = source.texture_extent;
                if (const auto &shadow = source.optics->static_sun_depth) {
                    using Words = std::array<std::uint32_t, 4>;
                    const auto extent = shadow->extent;
                    const auto tile_extent = shadow->tile_extent;
                    const auto grid = tile_extent ? (std::uint64_t(extent) + tile_extent - 1) / tile_extent : 0;
                    if (!grid || grid * grid != shadow->tiles.size() || shadow->nodes.empty() ||
                        shadow->tiles.size() + shadow->nodes.size() > UINT32_MAX - 4u) {
                        failure = {"invalid_content", "Water sun depth has inconsistent tile or node dimensions"};
                        return false;
                    }
                    const std::array header{std::bit_cast<Words>(shadow->projection[0]),
                        std::bit_cast<Words>(shadow->projection[1]),
                        std::bit_cast<Words>(shadow->projection[2]),
                        Words{extent, tile_extent, static_cast<std::uint32_t>(grid),
                            static_cast<std::uint32_t>(4 + shadow->tiles.size())}};
                    const auto roots = std::as_bytes(std::span(shadow->tiles));
                    const auto nodes = std::as_bytes(std::span(shadow->nodes));
                    std::vector<std::byte> bytes(sizeof(header) + roots.size() + nodes.size());
                    std::memcpy(bytes.data(), header.data(), sizeof(header));
                    std::memcpy(bytes.data() + sizeof(header), roots.data(), roots.size());
                    std::memcpy(bytes.data() + sizeof(header) + roots.size(), nodes.data(), nodes.size());
                    water.transmission->static_sun_depth = render::PassResource{"water-static-sun-depth",
                        render::PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, std::move(bytes), false},
                        true};
                }
                if (!prepare_water_moving_normals(
                        source, water.transmission->moving_normals, moving_normal_profiles, failure, cancel)) {
                    return false;
                }
                if (!prepare_water_local_foam(
                        source, water.transmission->local_foam, local_foam_profiles, depths, failure, cancel)) {
                    return false;
                }
                const auto &colors = source.optics->surface_colors;
                if (!colors.empty() && colors.size() <= 256 &&
                    (water.transmission->local_foam || std::ranges::any_of(source.tiles, [](const auto &tile) {
                        return tile.wave_fade_distance.has_value();
                    }))) {
                    const auto &layout = colors.front().image;
                    if (std::ranges::all_of(colors, [&](const asset::SceneWaterImage &color) {
                            const auto &image = color.image;
                            return image.width == layout.width && image.height == layout.height &&
                                image.dxgi_format == layout.dxgi_format && image.selected_mip == 0 &&
                                image.native_mips().size() <= 1 && image.array_layers == 1;
                        })) {
                        std::vector<const asset::SceneWaterImage *> textures;
                        textures.reserve(colors.size());
                        for (const auto &color : colors) {
                            textures.push_back(&color);
                        }
                        render::PassImage atlas;
                        if (!prepare_water_image_array(textures, atlas, foam_color_layers, failure, cancel)) {
                            return false;
                        }
                        water.transmission->foam_colors = render::PassResource{"water-foam-colors", std::move(atlas), true};
                    }
                }
                if (source.optics->environment_brdf) {
                    render::PreparedImageUpload upload;
                    if (!prepare_linear_scene_image(source.optics->environment_brdf->image, upload, failure, cancel)) {
                        return false;
                    }
                    water.transmission->environment_brdf =
                        render::PassResource{"water-environment-brdf", std::move(upload.image), true};
                }
                if (source.optics->hg_phase) {
                    render::PreparedImageUpload upload;
                    if (!prepare_water_hg_phase(source.optics->hg_phase->image, upload, failure, cancel)) {
                        return false;
                    }
                    water.transmission->hg_phase =
                        render::PassResource{"water-hg-phase", std::move(upload.image), true};
                }
            }
            water.layer_pages = layer_pages;
            std::vector<std::optional<std::uint32_t>> wave_offsets;
            if (water.transmission) {
                wave_offsets.resize(source.optics->profiles.size());
            }
            const auto bind_depth = [&](const asset::SceneWaterTileDepth &depth,
                                        WaterImageAtlas &atlas,
                                        std::uint32_t &layer,
                                        std::uint32_t &kind) {
                if (!depth.image) {
                    return false;
                }
                if (depth.code_image) {
                    kind = 2;
                    return true;
                }
                if (const auto base = atlas.insert(source.depth_maps[*depth.image])) {
                    kind = 1;
                    layer = *base + depth.layer;
                    return true;
                }
                return false;
            };
            water.tiles.reserve(source.tiles.size());
            for (const auto &tile : source.tiles) {
                const auto height_layer = tile.height ? height_layers[tile.height->image] + tile.height->layer : 0u;
                const float height_scale = tile.height ? tile.height->scale : 0.0f;
                const float height_delta = height_scale != 0.0f && source.texture_extent != 0
                    ? 1.0f / float(source.texture_extent)
                    : 0.0f;
                render::WaterCoverageTile prepared{{tile.origin[0], tile.origin[1], tile.origin[2], source.tile_size},
                    mask_layers[tile.mask] + tile.layer,
                    height_layer,
                    height_scale,
                    height_delta,
                    source.height_uv,
                    tile.wave_fade_distance.value_or(asset::Vec2{})};
                if (water.transmission && !tile.optical_layers.empty()) {
                    const auto needs_depth = (tile.wave_fade_distance && !tile.wave_depth) ||
                        (water.transmission->local_foam &&
                            std::ranges::any_of(tile.optical_layers, [&](const auto &layer) {
                                return local_foam_profiles[layer.profile] != UINT32_MAX;
                            }));
                    if (needs_depth && tile.depth) {
                        prepared.depth_scale_bias = tile.depth->scale_bias;
                        bind_depth(*tile.depth, depths, prepared.depth_layer, prepared.depth_type);
                    }
                    const bool draw_waves = tile.wave_fade_distance.has_value();
                    if (draw_waves && tile.wave_shore) {
                        prepared.wave_shore_range = {tile.wave_shore->first, tile.wave_shore->count};
                        if (water.transmission->wave_shore_segments.empty()) {
                            const auto &[distance, segments] = *source.wave_shore;
                            const float scale = 1.0f / (distance[1] - distance[0]);
                            water.transmission->wave_shore_segments = segments;
                            water.transmission->wave_shore_scale_bias = {scale, -distance[0] * scale};
                        }
                    }
                    if (draw_waves && tile.wave_depth) {
                        prepared.wave_depth_type = 2;
                        prepared.wave_depth_scale_bias = tile.wave_depth->scale_bias;
                        if (tile.wave_depth->image && tile.wave_depth->code_image) {
                            prepared.wave_depth_type = 1;
                        } else if (tile.wave_depth->image) {
                            const auto &image = source.depth_maps[*tile.wave_depth->image];
                            for (std::size_t index = 0; index < wave_depth_atlases.size(); ++index) {
                                if (const auto base = wave_depth_atlases[index].insert(image)) {
                                    prepared.wave_depth_type = static_cast<std::uint32_t>(index) + 3;
                                    prepared.wave_depth_layer = *base + tile.wave_depth->layer;
                                    break;
                                }
                            }
                            if (prepared.wave_depth_type == 2u) {
                                prepared.wave_depth_type = static_cast<std::uint32_t>(wave_depth_atlases.size()) + 3;
                                prepared.wave_depth_layer = tile.wave_depth->layer;
                                wave_depth_atlases.emplace_back().insert(image);
                            }
                        }
                    }
                    auto &layers = water.transmission->layers;
                    if (layers.size() + tile.optical_layers.size() > UINT32_MAX) {
                        failure = {"resource_limit", "Map water optical layer table exceeds shader index range"};
                        return false;
                    }
                    prepared.optical_first = static_cast<std::uint32_t>(layers.size());
                    prepared.optical_count = static_cast<std::uint32_t>(tile.optical_layers.size());
                    prepared.optical_uv = source.optics->mask_uv;
                    if (source.optics->thin_film_lut && tile.thin_film_depth && tile.thin_film_depth->image) {
                        const auto &depth = *tile.thin_film_depth;
                        const bool constant = depth.code_image || depth.scale_bias[0] == 0.0f;
                        const bool has_film_input = std::ranges::any_of(tile.optical_layers, [&](const auto &input) {
                            const auto &film = source.optics->profiles[input.profile].thin_film;
                            return film && film->source_ready() &&
                                (!constant || depth.scale_bias[1] != 0.0f || film->tile_depth_affine);
                        });
                        if (has_film_input) {
                            prepared.thin_film_depth_extent = static_cast<float>(source.texture_extent);
                            prepared.thin_film_depth_scale_bias = depth.scale_bias;
                            prepared.thin_film_depth_type = 1u;
                            if (!constant) {
                                std::uint32_t atlas, layer;
                                bind_water_image_atlas(thin_film_depths, source.depth_maps[*depth.image], atlas, layer);
                                prepared.thin_film_depth_type = atlas + 2u;
                                prepared.thin_film_depth_layer = layer + depth.layer;
                            }
                            has_thin_film = true;
                        }
                    }
                    for (const auto &source_layer : tile.optical_layers) {
                        const auto &profile = source.optics->profiles[source_layer.profile];
                        render::WaterOpticalLayer layer{{profile.scattering[0] + profile.absorption[0],
                                                            profile.scattering[1] + profile.absorption[1],
                                                            profile.scattering[2] + profile.absorption[2]},
                            optical_mask_layers[source_layer.mask] + source_layer.layer,
                            profile.scattering,
                            profile.phase};
                        if (const auto &film = profile.thin_film;
                            prepared.thin_film_depth_type != 0 && film && film->source_ready()) {
                            layer.thin_film_sampling = {film->scale_bias[0], film->scale_bias[1], film->world_frequency, 0.0f};
                            if (film->tile_depth_affine) {
                                layer.thin_film_atlas = UINT32_MAX;
                            } else {
                                const auto &mask = source.optics->thin_film_masks[*film->texture];
                                if (const auto red = mask.constant_red()) {
                                    layer.thin_film_sampling[3] = float(*red) * (1.0f / 255.0f);
                                } else {
                                    bind_water_image_atlas(
                                        thin_film_masks, mask, layer.thin_film_atlas, layer.thin_film_layer);
                                }
                            }
                        }
                        if (!moving_normal_profiles.empty()) {
                            layer.moving_normal = moving_normal_profiles[source_layer.profile];
                        }
                        if (profile.surface_response) {
                            const auto &response = *profile.surface_response;
                            if (response.smoothness) {
                                const auto &curve = response.smoothness->distance_curve;
                                if (response.smoothness->base >= 0 && (curve[2] == 0 || curve[3] > 1)) {
                                    layer.smoothness = response.smoothness->base;
                                    layer.smoothness_distance_curve = curve;
                                }
                            }
                            if (response.reflectance >= 0.0f) {
                                layer.surface_response = {
                                    response.color[0], response.color[1], response.color[2], response.reflectance};
                            }
                            if (response.foam) {
                                const auto &foam = *response.foam;
                                const bool can_sample = foam.texture_row && response.color_texture &&
                                    !foam_color_layers.empty();
                                if (!response.textured || can_sample) {
                                    layer.foam_response = {foam.constant_color[0], foam.constant_color[1],
                                        foam.constant_color[2], foam.constant_reflectance};
                                    layer.foam_sampling[3] = foam.vertex ? foam.vertex->surface_smoothness.value_or(-1.f) : -1.f;
                                    if (can_sample) {
                                        layer.foam_color_layer = foam_color_layers[*response.color_texture];
                                        layer.foam_sampling[0] = response.texture_reflectance[0];
                                        layer.foam_sampling[1] = response.texture_reflectance[1];
                                        layer.foam_sampling[2] = *foam.texture_row;
                                    }
                                    if (draw_waves && foam.vertex && foam.vertex->crest_phase_widths) {
                                        const auto &vertex = *foam.vertex;
                                        layer.vertex_foam = {vertex.wave_response_scale_bias[0],
                                            vertex.wave_response_scale_bias[1],
                                            (*vertex.crest_phase_widths)[0],
                                            (*vertex.crest_phase_widths)[1]};
                                        layer.foam_flags = 1u | (vertex.multiply_inverse_mask ? 2u : 0u) |
                                            (vertex.clamp_profile_response ? 4u : 0u);
                                        water.transmission->vertex_foam = true;
                                    }
                                    if (water.transmission->local_foam) {
                                        const auto candidate = local_foam_profiles[source_layer.profile];
                                        if (candidate != UINT32_MAX) {
                                            const auto &local = *water.transmission->local_foam;
                                            const auto &inputs = local.profiles[candidate];
                                            const auto &tile_inputs = local.tiles[water.tiles.size()];
                                            if ((inputs.coverage_scale_bias[0] == 0.0f || prepared.depth_type != 0u) &&
                                                ((inputs.drive[0] == 0.0f && inputs.phase[0] * inputs.response[0] == 0.0f) ||
                                                    tile_inputs.kind != 0u)) {
                                                layer.local_foam = candidate;
                                            }
                                        }
                                    }
                                }
                            }
                            water.transmission->constant_surface_response |= layer.surface_response[3] >= 0.0f;
                        }
                        if (draw_waves && profile.waves && !profile.waves->empty()) {
                            if (profile.wave_response) {
                                const auto &response = *profile.wave_response;
                                layer.wave_distance = response.distance;
                                layer.wave_depth_scale = response.vertical_depth_scale;
                                if (response.multiply_inverse_mask) {
                                    layer.foam_flags |= 2u;
                                }
                            }
                            auto &waves = water.transmission->waves;
                            auto &offset = wave_offsets[source_layer.profile];
                            if (!offset) {
                                if (waves.size() + profile.waves->size() > UINT32_MAX) {
                                    failure = {"resource_limit", "Map water wave table exceeds shader index range"};
                                    return false;
                                }
                                offset = static_cast<std::uint32_t>(waves.size());
                                for (const auto &wave : *profile.waves) {
                                    waves.push_back({{wave.wave_number,
                                                         wave.amplitude,
                                                         wave.angular_speed,
                                                         wave.horizontal_strength},
                                        {wave.direction[0], wave.direction[1], wave.phase, 0}});
                                }
                            }
                            layer.wave_first = *offset;
                            layer.wave_count = static_cast<std::uint32_t>(profile.waves->size());
                        }
                        layers.push_back(layer);
                    }
                }
                water.tiles.push_back(prepared);
            }
            if (water.transmission) {
                if (has_thin_film) {
                    const auto &lut = source.optics->thin_film_lut->image;
                    const render::ImageUploadRequest upload{lut.width,
                        lut.height,
                        lut.depth,
                        lut.array_layers,
                        lut.dxgi_format,
                        lut.mip_count,
                        lut.selected_mip,
                        render::ImageDimension::d2,
                        lut.srgb,
                        false,
                        {},
                        lut.native_payload()};
                    render::PreparedImageUpload table;
                    if (!render::prepare_image_upload(upload, table, failure, cancel)) {
                        return false;
                    }
                    auto &film = water.transmission->thin_film.emplace(
                        render::PassResource{"water-thin-film-lut", std::move(table.image), true});
                    const auto prepare_film_atlases = [&](const std::vector<WaterImageAtlas> &sources,
                                                          std::string_view role,
                                                          std::vector<render::PassResource> &output) {
                        for (std::size_t index = 0; index < sources.size(); ++index) {
                            std::optional<render::PassResource> atlas;
                            if (!sources[index].prepare(std::string(role) + "/" + std::to_string(index),
                                    atlas, failure, cancel)) {
                                return false;
                            }
                            output.push_back(std::move(*atlas));
                        }
                        return true;
                    };
                    if (!prepare_film_atlases(thin_film_masks, "water-thin-film-mask", film.masks) ||
                        !prepare_film_atlases(thin_film_depths, "water-thin-film-depth", film.depths)) {
                        return false;
                    }
                }
                if (!depths.prepare("water-primary-depth", water.transmission->depths, failure, cancel)) {
                    return false;
                }
                for (std::size_t index = 0; index < wave_depth_atlases.size(); ++index) {
                    std::optional<render::PassResource> atlas;
                    if (!wave_depth_atlases[index].prepare(
                            "water-wave-depth/" + std::to_string(index), atlas, failure, cancel)) {
                        return false;
                    }
                    water.transmission->wave_depths.push_back(std::move(*atlas));
                }
            }
            if (water.transmission && water.transmission->local_foam &&
                std::ranges::none_of(water.transmission->layers, [](const auto &layer) {
                    return layer.local_foam != UINT32_MAX;
                })) {
                water.transmission->local_foam.reset();
            }
            output = std::make_shared<const render::WaterCoverage>(std::move(water));
            return true;
        }
        bool prepare_geometry(std::span<const asset::MeshData> meshes,
            const asset::SkeletonData *skeleton,
            const PreparedMaterials &materials,
            std::optional<render::Matrix> display_model,
            const asset::SceneGeometry *scene,
            float source_units_per_meter,
            asset::SourceUpAxis source_up_axis,
            SceneGeometry &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            std::shared_ptr<const void> owner) {
            if (materials.meshes.size() != meshes.size()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.scene-geometry.prepared_geometry_material_mesh_counts_differ")};
                return false;
            }
            SceneGeometry result;
            result.source_units_per_meter = source_units_per_meter;
            result.source_up_axis = source_up_axis;
            result.diagnostic_material = materials.diagnostic_material;
            result.inspection_material = materials.inspection_material;
            result.wire_material = materials.wire_material;
            result.facing_material = materials.facing_material;
            result.model_slots = scene == nullptr;
            const auto prepare_directional = [](const asset::SceneDirectionalLight &light) {
                const auto &direction = light.direction;
                const auto &rgb = light.linear_rgb;
                const auto intensity = light.intensity * light.preview_radiance_scale;
                render::SceneLight prepared;
                prepared.source = {direction[0], direction[1], direction[2], 0};
                prepared.radiance = {rgb[0] * intensity, rgb[1] * intensity, rgb[2] * intensity, 0};
                if (light.disk) {
                    prepared.axis_u = {std::cos(light.disk->angular_radius),
                        std::sin(light.disk->angular_radius),
                        light.disk->specular_scale,
                        1};
                }
                return prepared;
            };
            if (scene && scene->directional_light) {
                result.map_directional_light = prepare_directional(*scene->directional_light);
            }
            if (scene && scene->directional_lighting) {
                for (const auto &source : scene->directional_lighting->rows) {
                    auto &row = result.map_directional_light_rows.emplace_back();
                    row.selector = source.selector;
                    if (source.light) {
                        row.light = prepare_directional(*source.light);
                    }
                    if (row.light && scene->water && scene->water->optics &&
                        scene->water->optics->center_half_smoothness_scale) {
                        row.water_sunlight = render::WaterSunlight{
                            std::nullopt, *scene->water->optics->center_half_smoothness_scale};
                    } else if (row.light && source.sun_angular_diameter_degrees && source.water_sun_smoothness_scale) {
                        // 原普通相机将 ColMap 的角直径换算为弧度半径，下限为 0.001。
                        constexpr float half_degrees_to_radians = std::numbers::pi_v<float> / 360.0f;
                        row.water_sunlight = render::WaterSunlight{
                            std::max(*source.sun_angular_diameter_degrees * half_degrees_to_radians, 0.001f),
                            *source.water_sun_smoothness_scale};
                    }
                }
            }
            struct BakedPlacement {
                std::uint32_t volume = 0, sample = 0;
            };
            std::vector<BakedPlacement> baked_placements;
            if (scene && !scene->baked_lighting.empty()) {
                const auto upload_volume = [&](const asset::ImageData &image, render::PreparedImageUpload &upload) {
                    const render::ImageUploadRequest request{image.width,
                        image.height,
                        image.depth,
                        image.array_layers,
                        image.dxgi_format,
                        image.mip_count,
                        image.selected_mip,
                        render::ImageDimension::d3,
                        false,
                        false,
                        {},
                        image.native_payload()};
                    return render::prepare_image_upload(request, upload, operation_failure, cancel);
                };
                baked_placements.resize(scene->model_instances.size());
                for (const auto &source : scene->baked_lighting) {
                    if (source.placements.empty()) {
                        continue;
                    }
                    render::PreparedImageUpload lighting, high_bands;
                    if (!upload_volume(source.lighting, lighting) || !upload_volume(source.high_bands, high_bands)) {
                        return false;
                    }
                    render::BakedVolumeLighting volume{
                        render::PassResource{"map-baked-lighting", std::move(lighting.image), true},
                        render::PassResource{"map-baked-high-bands", std::move(high_bands.image), true},
                        std::vector<render::BakedVolumeSample>(source.samples.size() + 1)};
                    for (std::size_t index = 0; index < source.samples.size(); ++index) {
                        if (const auto &sample = source.samples[index]) {
                            auto &prepared = volume.samples[index + 1];
                            prepared.rows = sample->rows;
                            std::copy(sample->origin.begin(), sample->origin.end(), prepared.origin.begin());
                            std::copy(sample->span.begin(), sample->span.end(), prepared.span.begin());
                            prepared.span[3] =
                                source.bands == asset::SceneBakedBandEncoding::explicit_quadratic ? 1.0f : 0.0f;
                        }
                    }
                    result.baked_volumes.push_back(
                        std::make_shared<const render::BakedVolumeLighting>(std::move(volume)));
                    const auto instance_volume = static_cast<std::uint32_t>(result.baked_volumes.size());
                    for (const auto &placement : source.placements) {
                        baked_placements[placement.instance] = {instance_volume, placement.sample + 1};
                    }
                }
            }
            struct LightmapReceiver {
                std::span<const asset::Vec2> coordinates;
                std::uint32_t atlas = 0;
            };
            std::vector<LightmapReceiver> lightmap_receivers;
            if (scene && scene->fallback_probes && !scene->fallback_probes->states.empty()) {
                const auto &probes = *scene->fallback_probes;
                for (std::size_t state = 0; state < result.light_state_exponents.size(); ++state) {
                    const auto exponent = probes.states[select_fallback_probe_state(probes, state)].scale_exponent;
                    if (exponent && *exponent >= -126 && *exponent <= 127) {
                        result.light_state_exponents[state] = exponent;
                    }
                }
            }
            if (scene && !scene->surface_lightmaps.empty()) {
                const auto upload = [&](const asset::ImageData &image, render::PreparedImageUpload &out) {
                    const render::ImageUploadRequest request{image.width,
                        image.height,
                        image.depth,
                        image.array_layers,
                        image.dxgi_format,
                        image.mip_count,
                        image.selected_mip,
                        render::ImageDimension::d2,
                        false,
                        false,
                        {},
                        image.native_payload()};
                    return render::prepare_image_upload(request, out, operation_failure, cancel);
                };
                lightmap_receivers.resize(meshes.size());
                for (const auto &source : scene->surface_lightmaps) {
                    render::PreparedImageUpload weight, lighting, direction;
                    if (!upload(source.weight, weight) || !upload(source.lighting, lighting) ||
                        !upload(source.direction, direction)) {
                        return false;
                    }
                    const auto atlas = static_cast<std::uint32_t>(result.surface_lightmaps.size());
                    for (const auto &receiver : source.receivers) {
                        lightmap_receivers[receiver.mesh] = {receiver.coordinates, atlas};
                    }
                    result.surface_lightmaps.push_back(
                        {render::PassResource{"map-lightmap-weight", std::move(weight.image), true},
                            render::PassResource{"map-lightmap-lighting", std::move(lighting.image), true},
                            render::PassResource{"map-lightmap-direction", std::move(direction.image), true}});
                }
            }
            if (scene && !scene->decals.empty() &&
                !prepare_static_decals(scene->decals, result.decals, operation_failure, cancel)) {
                return false;
            }
            if (scene && scene->water) {
                const bool native_water_sunlight = std::ranges::any_of(result.map_directional_light_rows,
                    [](const PreparedDirectionalLightSelection &row) {
                        return row.water_sunlight.has_value();
                    });
                if (!prepare_water_coverage(
                        *scene->water, native_water_sunlight, result.water_coverage, operation_failure, cancel)) {
                    return false;
                }
            }
            if (scene && scene->projected_weather) {
                const auto &weather = *scene->projected_weather;
                std::optional<render::PassResource> rain_resource;
                if (weather.rain) {
                    render::PreparedImageUpload rain;
                    if (!prepare_linear_scene_image(weather.rain->image, rain, operation_failure, cancel)) {
                        return false;
                    }
                    rain_resource.emplace("weather-projection-rain", std::move(rain.image), true);
                }
                result.projected_weather_regions.reserve(weather.regions.size());
                for (std::uint32_t i = 0; i < weather.regions.size(); ++i) {
                    const auto &region = weather.regions[i];
                    PreparedProjectedWeatherRegion prepared{i, region.bounds, region.has_geometry};
                    if (region.projection) {
                        const auto &source = *region.projection;
                        render::PreparedImageUpload depth;
                        if (!prepare_linear_scene_image(source.depth.image, depth, operation_failure, cancel)) {
                            return false;
                        }
                        render::ProjectedWeather projected{
                            .depth = render::PassResource{"weather-projection-depth", std::move(depth.image), true},
                            .rain = rain_resource,
                            .projection = source.projection,
                            .sampling = {source.depth_jitter, source.radius, 1.f, weather.rain ? 1.f : 0.f},
                            .wetness = weather.wetness,
                            .rain_strength = weather.rain_strength};
                        prepared.projection = std::make_shared<const render::ProjectedWeather>(std::move(projected));
                        result.projected_surface_weather = SceneSurfaceWeather{weather.wetness, weather.rain_strength};
                    }
                    result.projected_weather_regions.push_back(std::move(prepared));
                }
            }
            if (scene && scene->global_wind) {
                const auto &wind = *scene->global_wind;
                render::PreparedImageUpload flow, ripple;
                if (!prepare_linear_scene_image(wind.flow.image, flow, operation_failure, cancel) ||
                    !prepare_linear_scene_image(wind.ripple.image, ripple, operation_failure, cancel)) {
                    return false;
                }
                result.global_wind = std::make_shared<const render::GlobalWindResources>(render::GlobalWindResources{
                    render::PassResource{"weather-wind-flowmap", std::move(flow.image), true},
                    render::PassResource{"weather-wind-ripple", std::move(ripple.image), true},
                    {std::array{wind.direction[0], wind.direction[1], wind.speed, wind.cell_size},
                        std::array{wind.noise_frequency, wind.angular_noise_radians, wind.speed_encoding_scale, 0.f}}});
            }
            if (scene && scene->weather) {
                if (!prepare_surface_weather(*scene, result, operation_failure, cancel) ||
                    (scene->weather->dynamic_depth && !prepare_map_weather_depth(*scene->weather->dynamic_depth,
                        result.map_weather_depth, operation_failure, cancel))) {
                    return false;
                }
                result.map_weather = scene->weather;
            }
            if (scene && scene->veil && scene->veil->weight > 0) {
                result.veil = render::VeilConfiguration{scene->veil->weight, scene->veil->clamp_hdr_input};
            }
            if (scene && scene->local_exposure && scene->local_exposure->weight > 0) {
                const auto &exposure = *scene->local_exposure;
                result.local_exposure = render::LocalExposureConfiguration{exposure.weight,
                    exposure.log_luminance_deadzone,
                    exposure.blend == asset::SceneLocalExposureBlend::logarithmic_gain,
                    exposure.pyramid_guide};
            }
            if (scene && scene->color_grade) {
                const auto &image = scene->color_grade->image;
                const render::ImageUploadRequest request{image.width,
                    image.height,
                    image.depth,
                    image.array_layers,
                    image.dxgi_format,
                    image.mip_count,
                    image.selected_mip,
                    render::ImageDimension::d3,
                    false,
                    false,
                    {},
                    image.native_payload()};
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, operation_failure, cancel)) {
                    return false;
                }
                result.color_grade = std::make_shared<const render::PassResource>(
                    render::PassResource{"map-color-grade", std::move(upload.image), true});
            }
            const auto prepare_atmospheric_fog = [&](const asset::SceneAtmosphericFog &source,
                                                     std::shared_ptr<const render::AtmosphericFog> &output) {
                const auto &curve = source.curve;
                const render::ImageUploadRequest request{curve.width,
                    curve.height,
                    curve.depth,
                    curve.array_layers,
                    curve.dxgi_format,
                    curve.mip_count,
                    curve.selected_mip,
                    render::ImageDimension::d2,
                    curve.srgb,
                    false,
                    {},
                    curve.native_payload()};
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, operation_failure, cancel)) {
                    return false;
                }
                render::AtmosphericFog fog{render::PassResource{"map-fog-curve", std::move(upload.image), true}};
                fog.direction_start = {
                    source.direction[0], source.direction[1], source.direction[2], source.start_distance};
                fog.extinction_inverse_range[3] = 1 / source.range;
                fog.rayleigh_phase[3] = source.rayleigh_phase_scale;
                fog.mie_anisotropy[3] = source.mie_anisotropy;
                fog.height = {source.height_base,
                    source.height_half_distance > 0 ? std::numbers::ln2_v<float> / source.height_half_distance : 0,
                    source.height_clamp_depth,
                    source.height_density_add};
                const auto density = std::numbers::ln2_v<float> / source.half_distance;
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    const auto rayleigh = density * source.rayleigh_albedo[channel] * (1 - source.mie_blend);
                    const auto mie = density * source.mie_albedo[channel] * source.mie_blend;
                    const auto extinction =
                        (std::max)(std::lerp(rayleigh + mie, density, source.extinction_neutral_blend),
                            std::numeric_limits<float>::epsilon());
                    fog.extinction_inverse_range[channel] = extinction * (source.range * std::numbers::log2e_v<float>);
                    fog.rayleigh_phase[channel] = (source.scattering_radiance / extinction) * rayleigh;
                    fog.mie_anisotropy[channel] = (source.scattering_radiance / extinction) * mie;
                }
                output = std::make_shared<const render::AtmosphericFog>(std::move(fog));
                return true;
            };
            if (scene) {
                if (scene->atmospheric_fog &&
                    !prepare_atmospheric_fog(*scene->atmospheric_fog, result.atmospheric_fog)) {
                    return false;
                }
                for (const auto &state : scene->atmospheric_fog_states) {
                    std::shared_ptr<const render::AtmosphericFog> fog;
                    if (!prepare_atmospheric_fog(state, fog)) {
                        return false;
                    }
                    result.atmospheric_fog_states.push_back(std::move(fog));
                }
            }
            std::optional<render::PassResource> cloud_jitter;
            const auto prepare_cloud_scattering =
                [&](const asset::SceneCloudDirectLight &source, const asset::Vec3 &color, render::CloudOptics &optics) {
                const auto &phase = source.phase_table.image;
                const render::ImageUploadRequest request{phase.width,
                    phase.height,
                    phase.depth,
                    phase.array_layers,
                    phase.dxgi_format,
                    phase.mip_count,
                    phase.selected_mip,
                    render::ImageDimension::d3,
                    false,
                    false,
                    {},
                    phase.native_payload()};
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, operation_failure, cancel)) {
                    return false;
                }
                optics.directional_scattering = render::CloudDirectionalScattering{
                    render::PassResource{"map-cloud-phase", std::move(upload.image), true},
                    {source.gain, source.anisotropy, source.shadow_density_scale, source.shadow_distance},
                    color,
                    source.phase_coefficients,
                    source.jittered_shadow};
                return true;
            };
            const auto prepare_cloud_shape = [&](const asset::SceneCloudShape &source,
                                                 std::shared_ptr<const render::CloudShape> &output) -> bool {
                const auto &image = source.distance_field;
                const render::ImageUploadRequest request{image.width,
                    image.height,
                    image.depth,
                    image.array_layers,
                    image.dxgi_format,
                    image.mip_count,
                    image.selected_mip,
                    render::ImageDimension::d3,
                    false,
                    false,
                    {},
                    image.native_payload()};
                render::PreparedImageUpload upload;
                if (!render::prepare_image_upload(request, upload, operation_failure, cancel)) {
                    return false;
                }
                const auto &extent = source.extent;
                const auto &minimum = source.minimum;
                // 实际有符号距离使用三轴最小长度。检查路径的最短步长取半个最小体素。
                const auto code_scale = (std::min)({extent[0], extent[1], extent[2]});
                const auto voxel =
                    (std::min)({extent[0] / image.width, extent[1] / image.height, extent[2] / image.depth});
                render::CloudShape cloud{render::PassResource{"map-cloud-distance", std::move(upload.image), true},
                    {minimum[0], minimum[1], minimum[2], code_scale},
                    {extent[0], extent[1], extent[2], voxel * 0.5f}};
                if (source.optics) {
                    const auto &optics = *source.optics;
                    render::PreparedImageUpload noise;
                    if (!prepare_cloud_profile(
                            optics.type_map, optics.profiles, cloud.profile, operation_failure, cancel) ||
                        !prepare_cloud_noise(optics.noise_volume.image, noise, operation_failure, cancel)) {
                        return false;
                    }
                    cloud.optics =
                        render::CloudOptics{render::PassResource{"map-cloud-noise", std::move(noise.image), true},
                            optics.density,
                            {optics.noise[0], optics.noise[1], optics.noise[2], 0}};
                    if (optics.linear_noise) {
                        const auto &linear = *optics.linear_noise;
                        cloud.optics->linear_noise =
                            std::array{linear.offset[0], linear.offset[1], linear.offset[2], linear.center};
                    }
                }
                if (source.profile &&
                    !prepare_cloud_profile(
                        source.profile->type_map, source.profile->profiles, cloud.profile, operation_failure, cancel)) {
                    return false;
                }
                if (source.rgb_noise) {
                    const auto &optics = *source.rgb_noise;
                    render::PreparedImageUpload noise;
                    if (!prepare_cloud_noise(optics.noise_volume.image, noise, operation_failure, cancel)) {
                        return false;
                    }
                    cloud.optics =
                        render::CloudOptics{render::PassResource{"map-cloud-noise", std::move(noise.image), true},
                            optics.density,
                            {optics.frequencies[0], optics.frequencies[1], optics.frequencies[2], optics.exponent},
                            optics.lod_scale};
                    if (optics.direct_light &&
                        !prepare_cloud_scattering(*optics.direct_light, optics.color, *cloud.optics)) {
                        return false;
                    }
                }
                if (cloud.optics && scene->cloud_probe_gain && scene->cloud_probe_gain->world_fallback_partition &&
                    scene->fallback_probes) {
                    const auto &gain = *scene->cloud_probe_gain;
                    const auto &fallback = *scene->fallback_probes;
                    const asset::SceneFallbackProbe *coefficients = nullptr;
                    render::CloudWorldProbe probe;
                    if (source.rgb_noise && gain.camera_phase && fallback.variants.size() == 1) {
                        const auto &color = source.rgb_noise->color;
                        coefficients = &fallback.variants.front();
                        probe.color_phase = {color[0], color[1], color[2], *gain.camera_phase};
                        probe.gain = gain.gain;
                    } else if (source.optics && !gain.camera_phase && fallback.states.size() == 1 &&
                        fallback.states.front().scale_exponent) {
                        const auto &optics = *source.optics;
                        const auto &state = fallback.states.front();
                        coefficients = &state.coefficients;
                        probe.color_phase = {
                            optics.color[0], optics.color[1], optics.color[2], optics.phase_anisotropy};
                        probe.gain = std::ldexp(gain.gain, *state.scale_exponent);
                    }
                    if (coefficients) {
                        if (!std::isfinite(probe.gain)) {
                            operation_failure = {
                                "invalid_content", "Cloud fallback probe gain exceeds the finite range"};
                            return false;
                        }
                        for (std::size_t lane = 0; lane < 27; ++lane) {
                            probe.packed[lane / 2] |= std::uint32_t((*coefficients)[lane]) << ((lane % 2) * 16);
                        }
                        cloud.optics->world_probe = probe;
                    }
                }
                if (source.optics && source.optics->ambient_occlusion_scale && cloud.optics && scene->cloud_jitter &&
                    (source.optics->direct_light ||
                        (cloud.optics->world_probe && cloud.optics->world_probe->gain > 0))) {
                    if (!cloud_jitter) {
                        const auto &jitter = scene->cloud_jitter->texture.image;
                        const render::ImageUploadRequest request{jitter.width,
                            jitter.height,
                            jitter.depth,
                            jitter.array_layers,
                            jitter.dxgi_format,
                            jitter.mip_count,
                            jitter.selected_mip,
                            render::ImageDimension::d2_array,
                            false,
                            false,
                            {},
                            jitter.native_payload()};
                        render::PreparedImageUpload jitter_upload;
                        if (!render::prepare_image_upload(request, jitter_upload, operation_failure, cancel)) {
                            return false;
                        }
                        cloud_jitter = render::PassResource{"map-cloud-jitter", std::move(jitter_upload.image), true};
                    }
                    cloud.optics->ambient_occlusion =
                        render::CloudAmbientOcclusion{*cloud_jitter, *source.optics->ambient_occlusion_scale};
                    if (source.optics->direct_light &&
                        !prepare_cloud_scattering(*source.optics->direct_light, source.optics->color, *cloud.optics)) {
                        return false;
                    }
                }
                output = std::make_shared<const render::CloudShape>(std::move(cloud));
                return true;
            };
            if (scene && scene->cloud_shape && !prepare_cloud_shape(*scene->cloud_shape, result.cloud_shape)) {
                return false;
            }
            if (scene && scene->cloud_gain_field) {
                result.cloud_gain_field = scene->cloud_gain_field;
            }
            if (scene && scene->weather_clouds) {
                const auto &clouds = *scene->weather_clouds;
                std::vector<std::shared_ptr<const render::CloudShape>> shapes(clouds.shapes.size());
                for (std::size_t i = 0; i < clouds.shapes.size(); ++i) {
                    if (!prepare_cloud_shape(clouds.shapes[i], shapes[i])) {
                        return false;
                    }
                }
                result.weather_cloud_shapes.reserve(clouds.rows.size());
                for (const auto slot : clouds.rows) {
                    result.weather_cloud_shapes.push_back(slot ? shapes.at(*slot) : nullptr);
                }
            }
            const auto prepare_sky = [&](const asset::SceneSky &sky,
                                         std::shared_ptr<const render::SkyAtlas> &output) -> bool {
                const auto upload_image = [&](const asset::ImageData &image,
                                              render::PreparedImageUpload &upload) -> bool {
                    std::vector<image::MipView> mips;
                    for (const auto &mip : image.native_mips()) {
                        mips.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
                    }
                    const render::ImageUploadRequest request{image.width,
                        image.height,
                        image.depth,
                        image.array_layers,
                        image.dxgi_format,
                        image.mip_count,
                        image.selected_mip,
                        render::ImageDimension::d2,
                        image.srgb,
                        false,
                        mips,
                        image.native_payload()};
                    return render::prepare_image_upload(request, upload, operation_failure, cancel);
                };
                render::PreparedImageUpload upload;
                if (!upload_image(sky.image, upload)) {
                    return false;
                }
                const auto extent = upload.image.description.size;
                const std::array<float, 4> sampling{float(upload.logical_extent.width) / float(extent.width),
                    float(upload.logical_extent.height) / float(extent.height),
                    sky.radiance_scale,
                    float(sky.intervals.size())};
                std::optional<render::PassResource> motion_resource;
                std::vector<std::array<float, 4>> motion_coefficients;
                std::optional<render::SkyMaskBlend> mask_blend;
                std::optional<render::SkyDistortion> distortion;
                const bool packed = sky.projection == asset::SceneSkyProjection::packed_hemispheres;
                if (sky.mask_blend) {
                    render::PreparedImageUpload color, mask;
                    if (!upload_image(sky.mask_blend->color, color) || !upload_image(sky.mask_blend->mask, mask)) {
                        return false;
                    }
                    mask_blend = render::SkyMaskBlend{{"sky-blend-color", std::move(color.image), true},
                        {"sky-blend-mask", std::move(mask.image), true},
                        {sky.mask_blend->position_width[0],
                            sky.mask_blend->position_width[1],
                            packed ? 1.f : 0.f,
                            0.f}};
                }
                if (sky.distortion) {
                    render::PreparedImageUpload vectors, blend;
                    if (!upload_image(sky.distortion->vectors, vectors) ||
                        !upload_image(sky.distortion->blend, blend)) {
                        return false;
                    }
                    distortion = render::SkyDistortion{{"sky-distortion-vectors", std::move(vectors.image), true},
                        {"sky-distortion-blend", std::move(blend.image), true},
                        sky.distortion->sampling};
                }
                if (!sky.intervals.empty()) {
                    auto &colors = upload.image;
                    colors.description.array_view = true;
                    colors.description.array_layers = static_cast<std::uint32_t>(sky.intervals.size() + 1);
                    render::PassImage motions;
                    const auto append_layer =
                        [&](render::PreparedImageUpload &value, render::PassImage &array, std::uint32_t index) -> bool {
                        const auto &description = value.image.description;
                        if (description.format != array.description.format ||
                            description.size.width != array.description.size.width ||
                            description.size.height != array.description.size.height || description.mip_levels != 1 ||
                            description.array_layers != 1 || value.image.uploads.size() != 1) {
                            operation_failure = {"unsupported_layout", "Sky sequence image array layer layout differs"};
                            return false;
                        }
                        auto layer = std::move(value.image.uploads.front());
                        layer.first_layer = index;
                        array.uploads.push_back(std::move(layer));
                        return true;
                    };
                    for (const auto &interval : sky.intervals) {
                        render::PreparedImageUpload next, motion;
                        if (!upload_image(interval.next_color, next) || !upload_image(interval.motion, motion)) {
                            return false;
                        }
                        const auto index = static_cast<std::uint32_t>(motion_coefficients.size());
                        if (!index) {
                            motions.description = motion.image.description;
                            motions.description.array_view = true;
                            motions.description.array_layers = static_cast<std::uint32_t>(sky.intervals.size());
                        }
                        if (!append_layer(next, colors, index + 1) || !append_layer(motion, motions, index)) {
                            return false;
                        }
                        motion_coefficients.push_back(interval.displacement);
                    }
                    motion_resource.emplace("sky-motion", std::move(motions), true);
                }
                output = std::make_shared<const render::SkyAtlas>(
                    render::SkyAtlas{render::PassResource{"sky-atlas", std::move(upload.image), true},
                        sampling,
                        std::move(motion_resource),
                        std::move(motion_coefficients),
                        packed,
                        std::move(mask_blend),
                        std::move(distortion)});
                return true;
            };
            if (scene) {
                if (scene->sky && !prepare_sky(*scene->sky, result.sky_atlas)) {
                    return false;
                }
                result.sky_alternatives.resize(scene->sky_alternatives.size());
                for (std::size_t i = 0; i < scene->sky_alternatives.size(); ++i) {
                    if (!prepare_sky(scene->sky_alternatives[i], result.sky_alternatives[i])) {
                        return false;
                    }
                }
                for (const auto &region : scene->sky_regions) {
                    result.sky_regions.push_back({region.row, region.atlas, region.groups});
                }
                result.environment_overrides = scene->environment_overrides;
                if (scene->panorama_sky) {
                    const auto &sky = *scene->panorama_sky;
                    render::PreparedImageUpload gradient, panorama, mask, angles;
                    if (!prepare_linear_scene_image(sky.textures[0], gradient, operation_failure, cancel) ||
                        !prepare_linear_scene_image(sky.textures[1], panorama, operation_failure, cancel) ||
                        !prepare_linear_scene_image(sky.textures[2], mask, operation_failure, cancel) ||
                        !prepare_sky_angle_lookup(angles, operation_failure, cancel)) {
                        return false;
                    }
                    result.sky_atlas = std::make_shared<const render::SkyAtlas>(render::SkyAtlas{
                        render::PassResource{"sky-atlas", std::move(panorama.image), true},
                        {1, 1, 1, 0},
                        {},
                        {},
                        false,
                        {},
                        {},
                        render::SkyPanoramaProjection{render::PassResource{"sky-gradient", std::move(gradient.image), true},
                            render::PassResource{"sky-mask", std::move(mask.image), true},
                            render::PassResource{"sky-angles", std::move(angles.image), true},
                            {sky.panorama_uv, sky.rotation_blend}}});
                }
            }
            result.meshes.reserve(meshes.size());
            std::vector<std::vector<render::SceneInstance>> instance_values;
            std::vector<render::SpatialBounds> local_bounds;
            result.reference_joints.assign(
                (std::max)(std::size_t(1), skeleton ? skeleton->bones.size() : 0), render::identity_matrix);
            if (skeleton) {
                SkeletonDisplay read_1;
                if (!prepare_skeleton_display(*skeleton, read_1, operation_failure, cancel)) {
                    return false;
                }
                result.skeleton = std::move(read_1);
            }
            std::array<double, 3> minimum{INFINITY, INFINITY, INFINITY}, maximum{-INFINITY, -INFINITY, -INFINITY};
            bool any = false;
            for (std::size_t index = 0; index < meshes.size(); ++index) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &source = meshes[index];
                const auto &selected = materials.meshes[index];
                if (selected.placements.empty()) {
                    continue;
                }
                if (selected.mesh != index || selected.slot != source.material_slot || !selected.instance ||
                    source.positions.size() > UINT32_MAX || source.triangles.size() > UINT32_MAX / 3) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.scene-geometry.geometry_mesh_identity_or_native_index_range_differs")};
                    return false;
                }
                const material::VertexMaterialInputs empty;
                const material::VertexMaterialInputs *inputs = &empty;
                const asset::MaterialVertexPreparation *vertex = nullptr;
                if (selected.inputs_prepared) {
                    if (selected.preview_vertex) {
                        vertex = selected.preview_vertex.get();
                    } else {
                        if (!materials.appearance || !selected.vertex_candidate) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.scene-geometry.prepared_geometry_material_has_no_vertex_source")};
                            return false;
                        }
                        const auto binding = std::ranges::find(
                            materials.appearance->model_slots, selected.slot, &asset::ModelMaterialBinding::slot);
                        if (binding == materials.appearance->model_slots.end() ||
                            *selected.vertex_candidate >= binding->vertex_candidates.size()) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.scene-geometry.prepared_geometry_vertex_source_is_absent")};
                            return false;
                        }
                        vertex = &binding->vertex_candidates[*selected.vertex_candidate];
                    }
                    if (!vertex->inputs) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.scene-geometry.prepared_geometry_vertex_values_are_absent")};
                        return false;
                    }
                    if (const auto &depth = vertex->camera_depth_prepass) {
                        const auto &execution = selected.instance->program->execution;
                        if (!std::isfinite(depth->bias.bias_constant) || !std::isfinite(depth->bias.bias_slope) ||
                            execution.deforms_vertices || execution.fragment_depth_output || execution.depth_only ||
                            selected.instance->state.alpha != materials::AlphaMode::opaque) {
                            operation_failure = {
                                "invalid_content", "The shared camera depth pass requires a static opaque surface"};
                            return false;
                        }
                    }
                    inputs = &*vertex->inputs;
                }
                Frames basis;
                if (!frames(source, basis, operation_failure, cancel)) {
                    return false;
                }
                PreparedMeshGeometry mesh;
                mesh.mesh = static_cast<std::uint32_t>(index);
                const auto *color = std::get_if<asset::Vec4>(&inputs->colors);
                const bool refine = source.subdivision && source.skin && color && inputs->material_values.empty() &&
                    inputs->normal_transforms.empty() && inputs->source_buffer.empty() &&
                    (!inputs->positions || *inputs->positions == source.positions) &&
                    (inputs->texcoords.empty() ||
                        (inputs->texcoords.size() == 1 && source.uvs && inputs->texcoords[0] == *source.uvs));
                if (refine) {
                    mesh.subdivision = owner
                        ? std::shared_ptr<const asset::SurfaceSubdivision>(owner, &*source.subdivision)
                        : std::make_shared<const asset::SurfaceSubdivision>(*source.subdivision);
                }
                if (source.skin && (source.skin->frame_rebuild || source.skin->frame_factors || refine)) {
                    mesh.frame_deformation = owner ? std::shared_ptr<const asset::SkinWeights>(owner, &*source.skin)
                                                   : std::make_shared<const asset::SkinWeights>(*source.skin);
                }
                mesh.material = selected.instance;
                mesh.material_diagnostic = selected.diagnostic;
                mesh.material_support = selected.support;
                mesh.material_inputs_prepared = selected.inputs_prepared;
                if (selected.inputs_prepared) {
                    mesh.native_program = selected.instance->program->description.key;
                    mesh.camera_depth_prepass = vertex->camera_depth_prepass;
                }
                mesh.material_slot = selected.slot;
                mesh.projected_weather_receiver = scene && scene->projected_weather && selected.material &&
                    std::ranges::find(scene->projected_weather->receivers, *selected.material) !=
                        scene->projected_weather->receivers.end();
                if (selected.material && materials.appearance) {
                    const auto &native = materials.appearance->materials.at(*selected.material);
                    mesh.material_key = native.logical_key;
                    mesh.native_read_only_blend = native.native_read_only_blend;
                    if (native.adaptation && native.adaptation->selected < native.adaptation->candidates.size()) {
                        const auto &candidate = native.adaptation->candidates[native.adaptation->selected];
                        if (candidate.instance) {
                            const auto &description = *candidate.instance;
                            mesh.native_program.algorithm = description.algorithm;
                            mesh.native_program.program = description.program;
                        }
                    }
                }
                if (!owner) {
                    mesh.vertices.reserve(source.positions.size());
                }
                mesh.direction_flags = std::move(basis.flags);
                if (refine) {
                    mesh.direction_flags.resize(source.positions.size() + source.subdivision->positions.size(),
                        render::direction_normal | render::direction_tangent);
                }
                mesh.source_buffer = inputs->source_buffer;
                mesh.vertex_channels = static_cast<std::uint32_t>(inputs->material_values.size());
                if (mesh.vertex_channels && source.positions.size() > SIZE_MAX / mesh.vertex_channels) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.scene-geometry.geometry_material_stream_size_overflow")};
                    return false;
                }
                mesh.material_values.reserve(source.positions.size() * mesh.vertex_channels);
                const auto requested = selected.instance->program->execution.material_instance_channels;
                std::span<const asset::Vec2> lightmap;
                // 未准备原生输入的网格没有原生 UV1，几何检查仍可消费独立光照坐标。
                if (!lightmap_receivers.empty() &&
                    (!selected.inputs_prepared || selected.instance->program->execution.map_surface_lightmap)) {
                    const auto &receiver = lightmap_receivers[index];
                    lightmap = receiver.coordinates;
                    if (!lightmap.empty()) {
                        mesh.surface_lightmap = receiver.atlas;
                        mesh.lightmap_coordinates.assign(lightmap.begin(), lightmap.end());
                        ++result.surface_lightmap_receivers;
                        if (selected.inputs_prepared) {
                            ++result.native_surface_lightmap_receivers;
                        }
                    }
                }
                qcodex::render::GraphicsState read_4_input_value;
                if (!render::scene_vertex_state(
                        read_4_input_value, operation_failure, mesh.vertex_channels, requested)) {
                    return false;
                }
                auto read_4 = std::move(read_4_input_value);
                mesh.vertex_state = std::move(read_4);
                if (selected.placements.size() > UINT32_MAX) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.scene-geometry.geometry_instance_range_overflow")};
                    return false;
                }
                std::vector<render::SceneInstance> instances;
                instances.reserve(selected.placements.size());
                render::SpatialBounds local{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
                for (std::size_t placement = 0; placement < selected.placements.size(); ++placement) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &source_instance = selected.placements[placement];
                    auto instance = render::make_scene_instance(source_instance.transform);
                    if (!instance) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.scene-geometry.scene_instance_transform_is_invalid")};
                        return false;
                    }
                    instance->material_channels = requested;
                    if (!baked_placements.empty() && source_instance.source == GeometryPlacement::Source::scene_model) {
                        const auto &baked = baked_placements[source_instance.index];
                        instance->baked_volume = baked.volume;
                        instance->baked_sample = baked.sample;
                    }
                    if (!lightmap.empty() && source_instance.source == GeometryPlacement::Source::scene) {
                        instance->baked_sample = render::surface_lightmap_sample;
                    }
                    if (requested) {
                        const auto &values =
                            vertex->instances->at(selected.instance_inputs.at(placement).value()).inputs->values;
                        for (std::uint32_t i = 0; i < requested; ++i) {
                            instance->material_values[i] = values[i];
                        }
                    }
                    instances.push_back(*instance);
                }
                for (std::size_t i = 0; i < source.positions.size(); ++i) {
                    if ((i & 4095) == 0) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    const auto &position = inputs->positions ? (*inputs->positions)[i] : source.positions[i];
                    for (std::size_t a = 0; a < 3; ++a) {
                        local.min[a] = std::min(local.min[a], position[a]);
                        local.max[a] = std::max(local.max[a], position[a]);
                        minimum[a] = (std::min)(minimum[a], double(position[a]));
                        maximum[a] = (std::max)(maximum[a], double(position[a]));
                    }
                    any = true;
                    for (const auto &channel : inputs->material_values) {
                        mesh.material_values.push_back(channel[i]);
                    }
                    if (!owner) {
                        mesh.vertices.push_back(packed_vertex(source, *inputs, basis, i));
                    }
                }
                if (owner) {
                    mesh.vertices.source(std::make_shared<NativeVertexSource>(owner,
                        source,
                        inputs == &empty ? nullptr : inputs,
                        std::move(basis),
                        refine,
                        materials.appearance,
                        selected.preview_vertex));
                } else if (refine) {
                    for (std::size_t i = 0; i < source.subdivision->positions.size(); ++i) {
                        mesh.vertices.push_back(subdivision_vertex(*source.subdivision, *color, i));
                    }
                }
                const auto &faces = refine ? source.subdivision->triangles : source.triangles;
                const auto first_vertex = refine ? static_cast<std::uint32_t>(source.positions.size()) : 0u;
                std::set<std::pair<std::uint32_t, std::uint32_t>> edges;
                mesh.indices.reserve(faces.size() * 3);
                for (std::size_t i = 0; i < faces.size(); ++i) {
                    if ((i & 1023) == 0) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    auto face = faces[i];
                    for (auto &vertex_index : face) {
                        vertex_index += first_vertex;
                    }
                    for (auto v : face) {
                        mesh.indices.push_back(v);
                    }
                    for (std::size_t j = 0; j < 3; ++j) {
                        const auto a = face[j];
                        const auto b = face[(j + 1) % 3];
                        edges.emplace((std::min)(a, b), (std::max)(a, b));
                    }
                }
                if (edges.size() > UINT32_MAX / 2) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.scene-geometry.geometry_wire_index_range_overflow")};
                    return false;
                }
                mesh.wire_indices.reserve(edges.size() * 2);
                for (const auto &[a, b] : edges) {
                    mesh.wire_indices.push_back(a);
                    mesh.wire_indices.push_back(b);
                }
                result.meshes.push_back(std::move(mesh));
                instance_values.push_back(std::move(instances));
                local_bounds.push_back(local);
            }
            if (display_model) {
                result.display_model = *display_model;
            } else if (any) {
                render::SpatialBounds bounds;
                for (std::size_t a = 0; a < 3; ++a) {
                    bounds.min[a] = float(minimum[a]);
                    bounds.max[a] = float(maximum[a]);
                }
                const auto normalized = render::display_normalization(bounds);
                if (!normalized) {
                    operation_failure = diagnostics::Failure{"geometry_unavailable",
                        qcodex::localization::message(
                            "message.geometry-preview.model_has_no_finite_positive_display_bounds")};
                    return false;
                }
                result.display_model = normalized->transform;
            } else if (result.skeleton.bounds) {
                const auto normalized = render::display_normalization(*result.skeleton.bounds);
                if (!normalized) {
                    operation_failure = diagnostics::Failure{"geometry_unavailable",
                        qcodex::localization::message(
                            "message.scene-geometry.skeleton_has_no_finite_positive_display_bounds")};
                    return false;
                }
                result.display_model = normalized->transform;
            }
            if (scene && scene->reflection_probes) {
                if (!prepare_reflection_lighting(
                        *scene->reflection_probes, result.map_reflection_lighting, operation_failure, cancel)) {
                    return false;
                }
            }
            if (scene && scene->sky_svd &&
                !prepare_map_sky_irradiance(
                    *scene->sky_svd, scene->fallback_probes, result, operation_failure, cancel)) {
                return false;
            }
            if (scene && scene->local_lighting) {
                const auto &profiles = scene->local_lighting->profiles;
                if (!profiles.empty()) {
                    std::vector<std::uint8_t> pixels;
                    constexpr auto side = asset::SceneLightProfile::side;
                    pixels.reserve(profiles.size() * side * side * 2);
                    for (const auto &profile : profiles) {
                        pixels.append_range(profile.image.native_payload());
                    }
                    const render::ImageUploadRequest request{side,
                        side,
                        1,
                        static_cast<std::uint32_t>(profiles.size()),
                        54,
                        1,
                        0,
                        render::ImageDimension::d2_array,
                        false,
                        false,
                        {},
                        pixels};
                    render::PreparedImageUpload uploaded;
                    if (!render::prepare_image_upload(request, uploaded, operation_failure, cancel)) {
                        return false;
                    }
                    result.map_light_profiles = std::make_shared<const render::PassResource>(
                        render::PassResource{"", std::move(uploaded.image), true});
                }
                const auto &model = result.display_model;
                const auto scale = std::hypot(model[0], model[1], model[2]);
                const auto linear = [&](const asset::Vec3 &v) {
                    asset::Vec3 direction;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        direction[axis] = model[axis] * v[0] + model[axis + 4] * v[1] + model[axis + 8] * v[2];
                    }
                    return direction;
                };
                for (const auto &spot : scene->local_lighting->spot_lights) {
                    const auto position = render::transform_point(model, spot.position);
                    const auto direction = linear(spot.direction);
                    const auto segment = linear(spot.segment);
                    const auto unit_length = std::hypot(direction[0], direction[1], direction[2]);
                    const auto inverse_radius = 1.0f / (scale * spot.radius);
                    const bool has_cone = spot.cone_scale > 0;
                    if (!std::isfinite(inverse_radius) || inverse_radius <= 0 || !std::isfinite(unit_length) ||
                        (has_cone && unit_length <= 0)) {
                        operation_failure = {"invalid_view", "Map spot lights need an invertible display scale"};
                        return false;
                    }
                    render::MapSpotLight light;
                    light.position_inverse_radius = {position[0], position[1], position[2], inverse_radius};
                    if (has_cone) {
                        light.direction_cone_scale = {direction[0] / unit_length,
                            direction[1] / unit_length,
                            direction[2] / unit_length,
                            spot.cone_scale};
                    }
                    light.segment_cone_bias = {segment[0], segment[1], segment[2], spot.cone_bias};
                    const float radiance_scale = spot.radiance_scale();
                    light.radiance_cone_offset = {(spot.linear_rgb[0] * spot.intensity) * radiance_scale,
                        (spot.linear_rgb[1] * spot.intensity) * radiance_scale,
                        (spot.linear_rgb[2] * spot.intensity) * radiance_scale,
                        spot.cone_axis_offset * scale};
                    if (spot.soft_distance) {
                        const auto &distance = *spot.soft_distance;
                        const float start = distance.camera_fade_start;
                        const float end = start + distance.camera_fade_length;
                        const float minimum = std::min(start, end);
                        const float extent = std::max(start, end) + 0.01f - minimum;
                        light.falloff = {minimum * scale,
                            distance.width * scale,
                            distance.near_offset * scale,
                            (start < 0.0f ? -1.0f : 1.0f) / (extent * scale)};
                        if (light.falloff[1] <= 0.0f || !std::ranges::all_of(light.falloff, [](float value) {
                            return std::isfinite(value);
                        })) {
                            operation_failure = {"invalid_view", "Map local light distances exceed display range"};
                            return false;
                        }
                    } else {
                        light.falloff[0] = 1.0f / spot.fade_fraction;
                    }
                    if (spot.finite_segment) {
                        const auto &emitter = *spot.finite_segment;
                        const float segment_squared = spot.segment[0] * spot.segment[0] +
                            spot.segment[1] * spot.segment[1] + spot.segment[2] * spot.segment[2];
                        const float width = emitter.width * scale;
                        const float near_offset = emitter.near_offset * scale;
                        if (!std::isfinite(width) || width <= 0.0f || !std::isfinite(near_offset)) {
                            operation_failure = {"invalid_view", "Map light segment width exceeds display range"};
                            return false;
                        }
                        light.finite_segment = {width, near_offset, segment_squared >= 0.1f ? 1.0f : 0.0f};
                    }
                    if (spot.camera_window) {
                        const auto &window = *spot.camera_window;
                        const float source_units = 1.0f / scale;
                        if (!std::isfinite(source_units)) {
                            operation_failure = {"invalid_view", "Map local light camera distance exceeds display range"};
                            return false;
                        }
                        light.camera_window = {
                            window.fade_in_start, window.fade_in_end, window.fade_out_start, window.fade_out_end};
                        light.camera_window_scale = {source_units, window.reverse_fade_out ? -1.0f : 1.0f};
                    }
                    result.map_spot_lights.push_back(light);
                }
                for (const auto &point : scene->local_lighting->point_lights) {
                    const auto position = render::transform_point(model, point.position);
                    const auto inverse_radius = 1.0f / (scale * point.radius);
                    const auto meters_per_display_unit = 1.0f / (scale * source_units_per_meter);
                    if (!std::isfinite(inverse_radius) || inverse_radius <= 0 ||
                        !std::isfinite(meters_per_display_unit) || meters_per_display_unit <= 0) {
                        operation_failure = {"invalid_view", "Map point lights need an invertible display scale"};
                        return false;
                    }
                    render::MapSpotLight light;
                    light.position_inverse_radius = {position[0], position[1], position[2], inverse_radius};
                    if (point.cone) {
                        const auto direction = linear(point.cone->direction);
                        const auto length = std::hypot(direction[0], direction[1], direction[2]);
                        if (!std::isfinite(length) || length <= 0) {
                            operation_failure = {
                                "invalid_view", "Map punctual spotlight needs an invertible cone axis"};
                            return false;
                        }
                        light.direction_cone_scale = {
                            direction[0] / length, direction[1] / length, direction[2] / length, point.cone->scale};
                        light.segment_cone_bias[3] = point.cone->bias;
                    }
                    const auto intensity = point.intensity * point.preview_radiance_scale;
                    light.radiance_cone_offset = {point.linear_rgb[0] * intensity,
                        point.linear_rgb[1] * intensity,
                        point.linear_rgb[2] * intensity,
                        0};
                    light.point_meters_per_display_unit = meters_per_display_unit;
                    if (point.profile) {
                        const auto reference = normalized(linear(point.profile->azimuth_reference));
                        const auto tangent = normalized(linear(point.profile->azimuth_tangent));
                        if (!reference || !tangent) {
                            operation_failure = {"invalid_view", "Map light profile needs an invertible azimuth basis"};
                            return false;
                        }
                        light.profile_reference = {
                            (*reference)[0], (*reference)[1], (*reference)[2], float(point.profile->layer + 1)};
                        light.profile_tangent = {(*tangent)[0], (*tangent)[1], (*tangent)[2], 0};
                    }
                    result.map_spot_lights.push_back(light);
                }
                if (const auto &area = scene->local_lighting->area) {
                    auto lights = std::make_shared<render::MapAreaLighting>();
                    lights->lookup.reserve(area->transforms.size() + area->integrals.size());
                    lights->lookup.insert(lights->lookup.end(), area->transforms.begin(), area->transforms.end());
                    lights->lookup.insert(lights->lookup.end(), area->integrals.begin(), area->integrals.end());
                    lights->lights.reserve(area->spot_lights.size() + area->rectangular_lights.size());
                    const auto pack_area_light = [&](const auto &source, render::MapAreaLight &light) {
                        const auto position = render::transform_point(model, source.position);
                        const auto tangent = linear(source.half_tangent);
                        const auto bitangent = linear(source.half_bitangent);
                        const auto inverse_radius = 1.0f / (scale * source.radius);
                        const auto inverse_squared = inverse_radius * inverse_radius;
                        if (!std::isfinite(inverse_squared) || inverse_squared <= 0) {
                            operation_failure = {"invalid_view", "Map area light needs an invertible display scale"};
                            return false;
                        }
                        const auto radiance = source.radiance * source.preview_radiance_scale;
                        light.position_inverse_radius_squared = {
                            position[0], position[1], position[2], inverse_squared};
                        light.half_tangent = {tangent[0], tangent[1], tangent[2], static_cast<float>(source.diffuse)};
                        light.half_bitangent = {
                            bitangent[0], bitangent[1], bitangent[2], static_cast<float>(source.specular)};
                        light.radiance = {source.linear_rgb[0] * radiance,
                            source.linear_rgb[1] * radiance,
                            source.linear_rgb[2] * radiance,
                            1.0f / scale};
                        return true;
                    };
                    for (const auto &source : area->spot_lights) {
                        render::MapAreaLight light{};
                        if (!pack_area_light(source, light)) {
                            return false;
                        }
                        const auto origin = render::transform_point(model, source.cone_origin);
                        const auto direction = linear(source.cone.direction);
                        const auto length = std::hypot(direction[0], direction[1], direction[2]);
                        if (!std::isfinite(length) || length <= 0) {
                            operation_failure = {"invalid_view", "Map area spotlight needs a valid display direction"};
                            return false;
                        }
                        light.cone_origin_scale = {origin[0], origin[1], origin[2], source.cone.scale};
                        light.cone_direction_bias = {
                            direction[0] / length, direction[1] / length, direction[2] / length, source.cone.bias};
                        lights->lights.push_back(light);
                    }
                    for (const auto &source : area->rectangular_lights) {
                        render::MapAreaLight light{};
                        if (!pack_area_light(source, light)) {
                            return false;
                        }
                        lights->lights.push_back(light);
                    }
                    lights->rectangular_light_count = static_cast<std::uint32_t>(area->rectangular_lights.size());
                    result.map_area_lighting = std::move(lights);
                }
            }
            const auto deforming = [&](std::size_t index) {
                const auto &mesh = result.meshes[index];
                return materials.meshes[mesh.mesh].deforms_vertices ||
                    std::ranges::any_of(mesh.vertices, [](const auto &vertex) {
                    return std::ranges::any_of(vertex.weights0,
                               [](float w) {
                        return w != 0;
                    }) ||
                        std::ranges::any_of(vertex.weights1, [](float w) {
                        return w != 0;
                    });
                });
            };
            if (scene) {
                std::vector<std::vector<const asset::SceneModelInstance *>> model_placements(scene->models.size());
                for (const auto &placement : scene->model_instances) {
                    if (placement.model_index >= model_placements.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "Scene model placement index is out of range"};
                        return false;
                    }
                    model_placements[placement.model_index].push_back(&placement);
                }
                std::vector<std::size_t> prepared(meshes.size(), SIZE_MAX);
                for (std::size_t n = 0; n < result.meshes.size(); ++n) {
                    prepared[result.meshes[n].mesh] = n;
                }
                for (std::size_t model_index = 0; model_index < scene->models.size(); ++model_index) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &model = scene->models[model_index];
                    std::optional<render::SpatialBounds> bounds;
                    bool cull = true;
                    render::DistanceLod policy;
                    policy.reference_tan_half_fov = std::tan(model.reference_vertical_fov_radians * .5f);
                    for (const auto &level : model.lods) {
                        policy.thresholds.push_back(level.max_distance);
                        policy.available.push_back(!level.meshes.empty());
                        for (auto source_mesh : level.meshes) {
                            if (source_mesh >= prepared.size()) {
                                operation_failure =
                                    diagnostics::Failure{"invalid_content", "Scene LOD mesh index is out of range"};
                                return false;
                            }
                            const auto n = prepared[source_mesh];
                            if (n == SIZE_MAX) {
                                continue;
                            }
                            const auto b = local_bounds[n];
                            if (!bounds) {
                                bounds = b;
                            } else {
                                for (std::size_t a = 0; a < 3; ++a) {
                                    bounds->min[a] = std::min(bounds->min[a], b.min[a]);
                                    bounds->max[a] = std::max(bounds->max[a], b.max[a]);
                                }
                            }
                            cull &= !deforming(n);
                        }
                    }
                    std::vector<render::SceneInstance> values;
                    for (const auto *placement : model_placements[model_index]) {
                        auto value = render::make_scene_instance(placement->transform);
                        if (!value) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.scene-geometry.scene_model_transform_is_invalid")};
                            return false;
                        }
                        if (!baked_placements.empty()) {
                            const auto &baked = baked_placements[placement - scene->model_instances.data()];
                            value->baked_volume = baked.volume;
                            value->baked_sample = baked.sample;
                        }
                        values.push_back(*value);
                    }
                    if (values.empty() || !bounds) {
                        continue;
                    }
                    std::shared_ptr<const qcodex::render::InstanceSet> shared_input_value;
                    if (!render::InstanceSet::prepare(
                            std::move(values), *bounds, cull, shared_input_value, operation_failure, policy, cancel)) {
                        return false;
                    }
                    auto shared = std::move(shared_input_value);
                    for (std::size_t level = 0; level < model.lods.size(); ++level) {
                        for (auto source_mesh : model.lods[level].meshes) {
                            if (source_mesh >= prepared.size()) {
                                operation_failure =
                                    diagnostics::Failure{"invalid_content", "Scene LOD mesh index is out of range"};
                                return false;
                            }
                            const auto n = prepared[source_mesh];
                            if (n == SIZE_MAX) {
                                continue;
                            }
                            auto &mesh = result.meshes[n];
                            if (mesh.material->program->execution.material_instance_channels) {
                                std::shared_ptr<const qcodex::render::InstanceSet> read_2_input_value;
                                if (!render::InstanceSet::prepare(std::move(instance_values[n]),
                                        *bounds,
                                        cull,
                                        read_2_input_value,
                                        operation_failure,
                                        policy,
                                        cancel)) {
                                    return false;
                                }
                                auto read_2 = std::move(read_2_input_value);
                                mesh.placements = std::move(read_2);
                            } else {
                                mesh.placements = shared;
                            }
                            mesh.lod_level = static_cast<std::uint32_t>(level);
                        }
                    }
                }
            }
            for (std::size_t n = 0; n < result.meshes.size(); ++n) {
                if (!result.meshes[n].placements) {
                    std::shared_ptr<const qcodex::render::InstanceSet> read_3_input_value;
                    if (!render::InstanceSet::prepare(std::move(instance_values[n]),
                            local_bounds[n],
                            !deforming(n),
                            read_3_input_value,
                            operation_failure,
                            {},
                            cancel)) {
                        return false;
                    }
                    auto read_3 = std::move(read_3_input_value);
                    result.meshes[n].placements = std::move(read_3);
                }
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
    } // namespace
    std::uint32_t SceneGeometry::map_environment_row(const std::array<float, 3> &display_eye) const {
        const auto *region = render::select_sky_region(sky_regions, display_model, display_eye);
        return region ? region->row : 0;
    }
    bool SceneGeometry::apply_map_directional_light(std::uint32_t row, render::SceneLighting &lighting) const {
        const auto *selected = map_directional_light_rows.empty() ? nullptr : &map_directional_light_rows.at(row);
        const auto &light = selected ? selected->light : map_directional_light;
        if (!light) {
            return false;
        }
        lighting.lights = {*light};
        lighting.count = 1;
        lighting.map_directional_lighting = true;
        lighting.water_sunlight = selected ? selected->water_sunlight : std::nullopt;
        return true;
    }
    std::optional<SceneEnvironmentReplay> SceneGeometry::environment_replay(std::uint32_t state) const {
        if (!environment_overrides || !state || state > environment_overrides->sky_atlases.size()) {
            return std::nullopt;
        }
        const auto index = state - 1;
        return SceneEnvironmentReplay{
            environment_overrides->first_row + index, environment_overrides->sky_atlases[index], state};
    }
    std::shared_ptr<const render::MapSkyIrradiance> SceneGeometry::sky_irradiance_for_state(
        std::uint32_t state) const {
        if (map_sky_irradiance_variants.empty()) {
            return state == 0 ? map_sky_irradiance : nullptr;
        }
        if (state >= 64) {
            return nullptr;
        }
        const auto mask = std::uint64_t{1} << state;
        for (const auto &variant : map_sky_irradiance_variants) {
            if (variant.mask & mask) {
                return variant.resources;
            }
        }
        return nullptr;
    }
    bool SceneGeometry::replay_sky_irradiance_transition(std::uint32_t state_a,
        const SkyIrradianceFallbackTransition &transition,
        SkyIrradianceTransitionReplay &output,
        diagnostics::Failure &failure) const {
        if (transition.state > 3 || !std::isfinite(transition.weight) ||
            transition.weight < 0.f || transition.weight > 1.f) {
            failure = {"invalid_map_sky_irradiance_fallback_transition",
                "Original fallback transition requires state 0 through 3 and weight 0 through 1"};
            return false;
        }
        if (transition.weight == 0.f || state_a == transition.state) {
            output = {};
            return true;
        }
        const auto sky_a = sky_irradiance_for_state(state_a);
        const auto sky_b = sky_irradiance_for_state(transition.state);
        if (!sky_a || !sky_b) {
            failure = {"map_sky_irradiance_fallback_transition_unavailable",
                "Both original states need bound sky irradiance sources"};
            return false;
        }
        const bool blend_svd_constants =
            sky_a->source_row && sky_b->source_row && sky_a->source_row != sky_b->source_row;
        const auto &probe_a = sky_a->state_fallback;
        const auto &probe_b = sky_b->state_fallback;
        const bool can_blend_fallback = sky_a->needs_view_fallback() && sky_b->needs_view_fallback() &&
            probe_a && probe_b && probe_a->exponent && probe_b->exponent;
        if (!blend_svd_constants && !can_blend_fallback) {
            failure = {"map_sky_irradiance_fallback_transition_unavailable",
                "The selected states have no supported sky irradiance transition inputs"};
            return false;
        }
        const bool blend_fallback = can_blend_fallback && probe_a->row != probe_b->row;
        if (!blend_svd_constants && !blend_fallback) {
            output = {};
            return true;
        }
        auto blended_sky = std::make_shared<render::MapSkyIrradiance>(*sky_a);
        if (blend_svd_constants) {
            const auto exponent_a = state_a < light_state_exponents.size() ? light_state_exponents[state_a]
                                                                           : std::nullopt;
            const auto exponent_b = light_state_exponents[transition.state];
            if (!exponent_a || !exponent_b) {
                failure = {"map_sky_irradiance_fallback_transition_unavailable",
                    "Original sky irradiance basis transitions require both World encoding scales"};
                return false;
            }
            // MP 086e2908–086e2be8、086e343b / SP 0855c162–0855c442、0855cc83。
            // 直接边界和基底偏置均先将 B 换算到 A 的原照度尺度。
            const float scale_b = static_cast<float>(std::ldexp(1.0, *exponent_a - *exponent_b));
            const auto blend_bands = [&](auto &bands, const auto &target) {
                for (std::size_t band = 0; band < bands.size(); ++band) {
                    for (std::size_t lane = 0; lane < bands[band].size(); ++lane) {
                        const float a = bands[band][lane];
                        const float b = target[band][lane] * scale_b;
                        bands[band][lane] = a + transition.weight * (b - a);
                        if (!std::isfinite(bands[band][lane])) {
                            return false;
                        }
                    }
                }
                return true;
            };
            if (!blend_bands(blended_sky->parameters.basis_bias, sky_b->parameters.basis_bias) ||
                (!blended_sky->boundary_projection &&
                    !blend_bands(blended_sky->parameters.boundary, sky_b->parameters.boundary))) {
                failure = {"invalid_content", "Original sky irradiance SVD constants are not finite after blending"};
                return false;
            }
        }
        if (blend_fallback) {
            auto &coefficients = blended_sky->state_fallback->coefficients;
            // MP 086e08ec–086e0ac7 / SP 0855a13c–0855a314。B 先转换为 A 的编码尺度。
            const auto exponent_delta = std::int64_t{*probe_a->exponent} - *probe_b->exponent;
            const auto scale_exponent = static_cast<int>(std::clamp<std::int64_t>(exponent_delta, -150, 128));
            const float scale_b = static_cast<float>(std::ldexp(1.0, scale_exponent));
            for (std::size_t channel = 0; channel < coefficients.size(); ++channel) {
                for (std::size_t lane = 0; lane < coefficients[channel].size(); ++lane) {
                    const float a = render::MapSkyIrradiance::decode_probe_half(probe_a->coefficients[channel][lane]);
                    const float b = render::MapSkyIrradiance::decode_probe_half(probe_b->coefficients[channel][lane]) * scale_b;
                    coefficients[channel][lane] = encode_world_probe_half(a + transition.weight * (b - a));
                }
            }
        }
        output = {std::move(blended_sky), blend_svd_constants, blend_fallback};
        return true;
    }
    std::optional<float> SceneGeometry::surface_lightmap_scale(std::uint32_t state) const {
        const auto exponent = light_state_exponents[state < light_state_exponents.size() ? state : 0];
        return exponent ? std::optional{std::ldexp(1.f, *exponent)} : std::nullopt;
    }
    const render::SkyAtlas *SceneGeometry::sky_for_atlas(std::optional<std::uint32_t> atlas) const {
        if (!atlas) {
            return nullptr;
        }
        return *atlas ? sky_alternatives.at(*atlas - 1).get() : sky_atlas.get();
    }
    std::shared_ptr<const render::AtmosphericFog> SceneGeometry::fog_for_state(std::uint32_t index) const {
        if (!index) {
            return atmospheric_fog;
        }
        return index <= atmospheric_fog_states.size() ? atmospheric_fog_states[index - 1] : nullptr;
    }
    std::optional<float> SceneGeometry::cloud_directional_gain(
        const asset::Vec3 &display_eye, const render::Matrix &inverse_view_projection) const {
        if (!cloud_gain_field) {
            return std::nullopt;
        }
        const auto &field = *cloud_gain_field;
        const auto to_source = render::inverse(display_model);
        if (!to_source) {
            return field.fallback_gain;
        }
        const auto eye = render::transform_point(*to_source, display_eye);
        const auto far_point =
            render::transform_point(*to_source, render::transform_point(inverse_view_projection, {0.f, 0.f, 0.f}));
        if (!std::ranges::all_of(eye, [](float coordinate) {
            return std::isfinite(coordinate);
        })) {
            return field.fallback_gain;
        }
        const auto subtract = [](const asset::Vec3 &first, const asset::Vec3 &second) {
            return asset::Vec3{first[0] - second[0], first[1] - second[1], first[2] - second[2]};
        };
        const auto dot = [](const asset::Vec3 &first, const asset::Vec3 &second) {
            return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
        };
        auto view = subtract(far_point, eye);
        const auto view_length = std::sqrt(dot(view, view));
        if (std::isfinite(view_length) && view_length > 0.f) {
            for (auto &lane : view) {
                lane /= view_length;
            }
        } else {
            view = {};
        }
        const auto clamp = [](float weight) {
            return std::clamp(weight, 0.f, 1.f);
        };
        const auto shape_weight = [&](const asset::SceneCloudBlendShape &shape) {
            float weight = 1.f;
            if (shape.sphere) {
                const auto &sphere = *shape.sphere;
                auto inward = subtract(sphere.center, eye);
                const auto squared_distance = dot(inward, inward);
                if (squared_distance > sphere.squared_radius) {
                    return 0.f;
                }
                const auto distance = std::sqrt(squared_distance);
                weight = clamp(distance * sphere.distance_scale + sphere.distance_offset);
                if (sphere.fixed_direction) {
                    if (distance == 0.f) {
                        return 0.f;
                    }
                    for (auto &lane : inward) {
                        lane /= distance;
                    }
                    const auto facing = clamp(dot(inward, sphere.direction));
                    weight *= clamp(facing * sphere.direction_scale + sphere.direction_offset);
                    if (sphere.view_direction) {
                        weight *= clamp(dot(inward, view));
                    }
                }
            } else {
                for (std::size_t index = 0; index < shape.planes.size(); ++index) {
                    const auto &plane = shape.planes[index];
                    const auto distance = dot(eye, {plane[0], plane[1], plane[2]}) + plane[3];
                    weight *= clamp(distance * shape.plane_scales[index]);
                }
            }
            weight *= weight * (3.f - 2.f * weight);
            for (const auto &box : shape.exclusions) {
                const auto relative = subtract(eye, box.center);
                asset::Vec3 distances{};
                for (std::size_t axis = 0; axis < distances.size(); ++axis) {
                    const auto distance = dot(relative, box.axes[axis]);
                    const auto scale = distance > 0.f ? box.positive_scale[axis] : box.negative_scale[axis];
                    distances[axis] = (std::max)(std::abs(distance) - box.half_extent[axis], 0.f) * scale;
                }
                weight *= (std::min)(std::sqrt(dot(distances, distances)), 1.f);
            }
            return weight;
        };
        std::size_t cell = 0;
        if (!field.grid.empty()) {
            std::array<std::size_t, 3> index{};
            bool inside = true;
            for (std::size_t axis = 0; axis < index.size(); ++axis) {
                if (eye[axis] < field.minimum[axis] || eye[axis] > field.maximum[axis]) {
                    inside = false;
                    break;
                }
                const auto offset = (std::max)(0.0, std::trunc(double(eye[axis])) - field.grid_origin[axis]);
                index[axis] = static_cast<std::size_t>(
                    (std::min)(offset / field.grid_step[axis], double(field.grid_extent[axis] - 1)));
            }
            if (inside) {
                cell = field.grid[index[0] + field.grid_extent[0] * (index[1] + field.grid_extent[1] * index[2])];
            }
        }
        std::array<double, 4> weight_by_priority{}, gain_by_priority{};
        const auto add = [&](const asset::SceneCloudBlendRegion &region) {
            if (region.weight > 0.f) {
                const auto weight = double(region.weight) * shape_weight(field.shapes[region.shape]);
                weight_by_priority[region.priority] += weight;
                gain_by_priority[region.priority] += weight * region.gain;
            }
        };
        if (!field.cells.empty()) {
            for (const auto region : field.cells[cell]) {
                add(field.local_regions[region]);
            }
        }
        for (const auto &region : field.global_regions) {
            add(region);
        }
        double gain = 0.0, remaining = 1.0;
        for (std::size_t priority = 0; priority < weight_by_priority.size(); ++priority) {
            const auto weight = weight_by_priority[priority];
            gain += remaining * gain_by_priority[priority] / (std::max)(1.0, weight);
            remaining *= 1.0 - (std::min)(1.0, weight);
        }
        return static_cast<float>(gain + remaining * field.fallback_gain);
    }

    const render::SkyAtlas *SceneGeometry::sky_for_region(const render::SkyRegion *region) const {
        return region ? sky_for_atlas(region->atlas) : sky_atlas.get();
    }
    std::shared_ptr<const render::CloudShape> SceneGeometry::cloud_shape_for_weather(
        std::optional<std::uint32_t> row) const {
        if (weather_cloud_shapes.empty()) {
            return cloud_shape;
        }
        if (row) {
            return *row < weather_cloud_shapes.size() ? weather_cloud_shapes[*row] : nullptr;
        }
        const auto &shared = weather_cloud_shapes.front();
        return std::ranges::all_of(weather_cloud_shapes,
                   [&](const auto &shape) {
            return shape == shared;
        })
            ? shared
            : nullptr;
    }

    std::optional<SceneGeometry::WeatherDepthView> SceneGeometry::weather_depth_for_eye(
        const asset::Vec3 &display_eye) const {
        if (!map_weather || !map_weather->dynamic_depth) {
            return {};
        }
        const auto source_model = render::inverse(display_model);
        if (!source_model) {
            return {};
        }
        const auto eye = render::transform_point(*source_model, display_eye);
        const auto &setup = *map_weather->dynamic_depth;
        // MP 08a95193–08a951d2 / SP 08900cb3–08900cf2 将 World Z 上界加一后向下取整。
        WeatherDepthView view{{std::floor(setup.authored_height_range[0]),
                                  std::floor(setup.authored_height_range[1] + 1.f)},
            setup.edge_texels};
        if (!(view.height_range[1] > view.height_range[0])) {
            return {};
        }
        view.cascades.reserve(setup.cascade_steps.size());
        for (const auto texel_step : setup.cascade_steps) {
            const auto step = static_cast<float>(texel_step);
            auto &cascade = view.cascades.emplace_back(WeatherDepthView::Cascade{
                {std::floor(eye[0] / step) * step, std::floor(eye[1] / step) * step},
                static_cast<float>(view.edge_texels) * step * 0.5f,
                texel_step});
            if (setup.authored_tiles) {
                cascade.prepared_tiles = std::ranges::count_if(setup.tiles, [&](const asset::SceneWeatherDepthTile &tile) {
                    return tile.minimum_xy[0] < cascade.center[0] + cascade.half_extent &&
                        tile.minimum_xy[0] + tile.extent > cascade.center[0] - cascade.half_extent &&
                        tile.minimum_xy[1] < cascade.center[1] + cascade.half_extent &&
                        tile.minimum_xy[1] + tile.extent > cascade.center[1] - cascade.half_extent;
                });
            }
        }
        return view;
    }

    const PreparedProjectedWeatherRegion *SceneGeometry::projected_weather_for_eye(
        const asset::Vec3 &display_eye) const {
        if (projected_weather_regions.empty()) {
            return nullptr;
        }
        const auto source_model = render::inverse(display_model);
        if (!source_model) {
            return nullptr;
        }
        const auto eye = render::transform_point(*source_model, display_eye);
        const PreparedProjectedWeatherRegion *fallback = nullptr;
        for (const auto &region : projected_weather_regions | std::views::reverse) {
            if (!region.has_geometry) {
                continue;
            }
            if (!region.bounds || region.bounds->contains(eye)) {
                return &region;
            }
            if (!fallback) {
                fallback = &region;
            }
        }
        return fallback;
    }

    std::optional<float> SceneGeometry::weather_phase_for_time(
        std::optional<std::uint32_t> row, double elapsed_seconds) const {
        const auto milliseconds = std::trunc(elapsed_seconds * 1000.0);
        if (!map_weather || (!row && map_weather->rows.size() != 1) || !std::isfinite(milliseconds) ||
            elapsed_seconds < 0.0 || milliseconds > UINT32_MAX) {
            return std::nullopt;
        }
        const auto selected = row.value_or(0);
        const auto &rows = map_weather->rows;
        if (selected >= rows.size() || !rows[selected].timing) {
            return std::nullopt;
        }
        const auto &clock = *rows[selected].timing;
        const auto elapsed = static_cast<std::uint32_t>(milliseconds);
        const auto tick = clock.end_policy == 1 ? (std::min)(elapsed, clock.duration_milliseconds)
                                                : elapsed % clock.duration_milliseconds;
        return float(tick) / float(clock.duration_milliseconds);
    }

    std::shared_ptr<const render::MapClassifiedWeather> SceneGeometry::classified_weather_for_row(
        std::optional<std::uint32_t> row) const {
        if ((!row && classified_weather_rows.size() != 1) || row.value_or(0) >= classified_weather_rows.size()) {
            return {};
        }
        return classified_weather_rows[row.value_or(0)];
    }

    std::shared_ptr<const render::MapClassifiedWeatherRegions> SceneGeometry::weather_regions_for_row(
        std::optional<std::uint32_t> row) const {
        if ((!row && weather_region_rows.size() != 1) || row.value_or(0) >= weather_region_rows.size()) {
            return {};
        }
        return weather_region_rows[row.value_or(0)];
    }

    std::vector<SceneRegionalRainSample> SceneGeometry::regional_rain_for_row(
        std::optional<std::uint32_t> row, float phase) const {
        if (!map_weather || (!row && map_weather->rows.size() != 1) || row.value_or(0) >= map_weather->rows.size()) {
            return {};
        }
        const auto &regions = map_weather->rows[row.value_or(0)].regional_rain;
        std::vector<SceneRegionalRainSample> values;
        values.reserve(regions.size());
        for (const auto &region : regions) {
            const auto value = region.sample(phase);
            values.push_back({region.volume, region.cache_index, region.accumulation_index, value[0], value[1]});
        }
        return values;
    }

    namespace {
        /** @brief R/G 对整行按原序分配覆盖；缺少任一区域输入时保留原有全局值。 */
        bool has_regional_rain_inputs(const asset::SceneWeatherRow &row) {
            if (row.surface_enabled == false || row.regional_rain.size() != row.spatial_volumes.size() ||
                !std::ranges::all_of(row.regional_rain, [&](const auto &rain) {
                    return rain.nearest_page && rain.volume < row.spatial_volumes.size() &&
                        row.spatial_volumes[rain.volume].classified_input.has_value();
                })) {
                return false;
            }
            return !row.regional_rain.empty() &&
                std::ranges::equal(row.regional_rain, std::views::iota(std::size_t{}, row.spatial_volumes.size()),
                    std::ranges::equal_to{}, &asset::SceneWeatherRegionRain::volume);
        }

        bool nearest_rain_available(const SceneGeometry &scene, const asset::SceneWeatherRow &row) {
            if (!has_regional_rain_inputs(row)) {
                return false;
            }
            if (!uses_regional_rain_projection(row)) {
                return true;
            }
            const auto regions = scene.weather_regions_for_row(row.row);
            return regions && regions->nearest_rain_count != 0;
        }

        bool nearest_wetness_available(const SceneGeometry &scene, const asset::SceneWeatherRow &row) {
            const auto regions = scene.weather_regions_for_row(row.row);
            return regions && regions->nearest_wetness_count != 0;
        }

        /** @brief 投影页仅在整行已准备时发布，保留直接区域和原始空槽的覆盖。 */
        bool nearest_puddles_available(const SceneGeometry &scene, const asset::SceneWeatherRow &row) {
            if (!row.has_prepared_puddles() || row.uses_spatial_puddles()) {
                return false;
            }
            if (!row.uses_projected_nearest_puddles()) {
                return true;
            }
            const auto regions = scene.weather_regions_for_row(row.row);
            return regions && regions->nearest_puddle_count != 0;
        }
    }

    std::size_t SceneGeometry::regional_rain_capacity() const {
        std::size_t capacity = 0;
        if (map_weather) {
            for (const auto &row : map_weather->rows) {
                if (nearest_rain_available(*this, row) || nearest_puddles_available(*this, row) ||
                    nearest_wetness_available(*this, row)) {
                    capacity = (std::max)(capacity, row.spatial_volumes.size());
                }
            }
        }
        return capacity;
    }

    std::vector<render::MapRegionalRainVolume> SceneGeometry::regional_rain_volumes(
        std::optional<std::uint32_t> row, float phase, bool include_puddles) const {
        if (!map_weather || (!row && map_weather->rows.size() != 1) || row.value_or(0) >= map_weather->rows.size()) {
            return {};
        }
        const auto &weather = map_weather->rows[row.value_or(0)];
        using Volume = render::MapRegionalRainVolume;
        const bool rain_ready = nearest_rain_available(*this, weather);
        const bool puddles_ready = include_puddles && nearest_puddles_available(*this, weather);
        const bool wetness_ready = nearest_wetness_available(*this, weather);
        const auto channels = (rain_ready ? Volume::rain_channels : 0u) |
            (puddles_ready ? Volume::puddle_channel : 0u) |
            (wetness_ready ? Volume::base_wetness_channel : 0u);
        if (channels == 0) {
            return {};
        }
        std::vector<Volume> values;
        values.reserve(weather.spatial_volumes.size());
        for (std::size_t index = 0; index < weather.spatial_volumes.size(); ++index) {
            const auto *rain = rain_ready ? &weather.regional_rain[index] : nullptr;
            const auto &volume = weather.spatial_volumes[index];
            const auto &bounds = volume.bounds;
            const auto *page = rain ? &*rain->nearest_page : nullptr;
            const auto sample = rain ? rain->sample(phase) : std::array{0.f, 0.f};
            const auto *puddle = puddles_ready ? &*volume.puddle_input : nullptr;
            const auto flags = page ? page->layer_flags : (volume.puddle_input->claims_base ? 4u : 0u);
            const float base_wetness = wetness_ready ? volume.nearest_wetness->amounts[0] :
                page ? page->base_wetness : 0.f;
            values.push_back({
                {bounds.center[0], bounds.center[1], volume.classified_input->edge_reciprocal_width,
                    puddle ? *puddle->amount : 0.f},
                {bounds.axes[0][0], bounds.axes[0][1], bounds.axes[1][0], bounds.axes[1][1]},
                {bounds.extents[0], bounds.extents[1], base_wetness, 0.f},
                {sample[0], sample[1], float(flags), float(channels)}});
        }
        return values;
    }

    std::optional<SceneSurfaceWeather> SceneGeometry::surface_weather(
        std::optional<std::uint32_t> row, float phase) const {
        if (!row && projected_surface_weather) {
            return projected_surface_weather;
        }
        if (!map_weather) {
            return {};
        }
        const auto &rows = map_weather->rows;
        if (!row && rows.size() != 1) {
            const auto wetness = map_weather->common_base_wetness();
            std::optional<float> puddles;
            if (!rows.empty() && rows.front().base_puddles &&
                std::ranges::all_of(rows, [&](const asset::SceneWeatherRow &weather) {
                    return weather.spatial_volume_count == 0 && weather.base_puddles == rows.front().base_puddles;
                })) {
                puddles = rows.front().base_puddles;
            }
            if (wetness || puddles) {
                return SceneSurfaceWeather{wetness.value_or(0.f), std::nullopt, puddles};
            }
            return {};
        }
        const auto selected = row.value_or(0u);
        if (selected >= rows.size()) {
            return {};
        }
        const auto &weather = rows[selected];
        if (!weather.surface_parameters_verified) {
            return {};
        }
        std::optional<float> rain;
        if (weather.rain_curve) {
            const auto &curve = *weather.rain_curve;
            rain = asset::sample_scene_weather_rain(curve.knots, phase) * curve.scale;
        } else if (weather.constant_rain) {
            rain = weather.constant_rain->strength;
        }
        auto puddles = weather.prepared_base_puddles();
        if (weather.uses_spatial_puddles() && weather.has_prepared_puddles()) {
            const auto regions = weather_regions_for_row(row);
            if (!regions || regions->puddle_count == 0) {
                puddles.reset();
            }
        }
        if (weather.uses_projected_nearest_puddles() && !nearest_puddles_available(*this, weather)) {
            puddles.reset();
        }
        return SceneSurfaceWeather{weather.base_wetness, rain, puddles};
    }

    bool prepare_model_geometry(const asset::ModelGeometry &model,
        const PreparedMaterials &materials,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const void> owner) {
        return prepare_geometry(model.meshes,
            model.skeleton ? &*model.skeleton : nullptr,
            materials,
            {},
            nullptr,
            model.source_units_per_meter,
            model.source_up_axis,
            operation_output,
            operation_failure,
            cancel,
            std::move(owner));
    }
    bool prepare_scene_geometry(const asset::SceneGeometry &scene,
        const PreparedMaterials &materials,
        const render::Matrix &display_model,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const void> owner) {
        if (std::ranges::any_of(scene.meshes, [](const auto &mesh) {
            return mesh.skin.has_value();
        })) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.scene-geometry.static_scene_geometry_cannot_contain_standalone_skin_inputs")};
            return false;
        }
        return prepare_geometry(scene.meshes,
            nullptr,
            materials,
            display_model,
            &scene,
            scene.source_units_per_meter,
            scene.source_up_axis,
            operation_output,
            operation_failure,
            cancel,
            std::move(owner));
    }
    bool prepare_geometry_preview(const asset::SceneGeometry &scene,
        const asset::SkeletonData *skeleton,
        const PreparedMaterials &materials,
        const render::Matrix &display_model,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const void> owner) {
        if (!scene.validate(operation_failure)) {
            return false;
        }

        if (skeleton) {
            if (!skeleton->validate(operation_failure)) {
                return false;
            }
        }
        for (const auto &mesh : scene.meshes) {
            if (mesh.skin) {
                if (!skeleton || !skeleton->bind_pose_verified) {
                    operation_failure =
                        diagnostics::Failure{"invalid_preview", "Preview skin requires a verified skeleton"};
                    return false;
                }
                if (!mesh.skin->validate(mesh.positions.size(), skeleton->bones.size(), operation_failure)) {
                    return false;
                }
            }
        }
        return prepare_geometry(scene.meshes,
            skeleton,
            materials,
            display_model,
            &scene,
            scene.source_units_per_meter,
            scene.source_up_axis,
            operation_output,
            operation_failure,
            cancel,
            std::move(owner));
    }
} // namespace qcodex::preview
