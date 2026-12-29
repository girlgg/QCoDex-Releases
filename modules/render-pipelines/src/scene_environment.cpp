#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <ranges>

namespace qcodex::render {
    float MapSkyIrradiance::decode_probe_half(std::uint32_t packed) {
        const auto sign = (packed & 0x8000u) << 16;
        const auto exponent = packed & 0x7c00u;
        const auto mantissa = packed & 0x3ffu;
        if (exponent == 0) {
            const auto midpoint = sign | 0x3f000000u;
            return std::bit_cast<float>(midpoint + mantissa) - std::bit_cast<float>(midpoint);
        }
        return std::bit_cast<float>(sign | (0x38000000u + ((exponent | mantissa) << 13)));
    }
}

namespace qcodex::pipeline {
    namespace {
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
    }

    std::uint32_t SceneGeometry::map_environment_row(const std::array<float, 3> &display_eye) const {
        const auto *region = render::select_sky_region(sky_regions, display_model, display_eye);
        return region ? region->row : 0;
    }
    render::SceneLighting SceneGeometry::view_lighting(
        std::optional<std::uint32_t> row, const render::SceneLighting &preview, float compensation) const {
        render::SceneLighting result;
        if (!owns_lighting()) {
            result = preview;
        } else if (row) {
            apply_map_directional_light(*row, result);
        }
        result.exposure += compensation;
        return result;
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
        lighting.sun_light = 0;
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
    std::shared_ptr<const render::MapSkyIrradiance> SceneGeometry::sky_irradiance_for_state(std::uint32_t state) const {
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
        if (transition.state > 3 || !std::isfinite(transition.weight) || transition.weight < 0.f ||
            transition.weight > 1.f) {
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
        const bool can_blend_fallback = sky_a->needs_view_fallback() && sky_b->needs_view_fallback() && probe_a &&
            probe_b && probe_a->exponent && probe_b->exponent;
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
            const auto exponent_a =
                state_a < light_state_exponents.size() ? light_state_exponents[state_a] : std::nullopt;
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
                    const float b =
                        render::MapSkyIrradiance::decode_probe_half(probe_b->coefficients[channel][lane]) * scale_b;
                    coefficients[channel][lane] = encode_world_probe_half(a + transition.weight * (b - a));
                }
            }
        }
        output = {std::move(blended_sky), blend_svd_constants, blend_fallback};
        return true;
    }
    std::optional<float> SceneGeometry::surface_lightmap_scale(std::uint32_t state) const {
        const auto exponent = light_state_exponents[state < light_state_exponents.size() ? state : 0];
        return exponent ? std::optional{std::ldexp(1.f, *exponent)} : baked_light_scale;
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
        WeatherDepthView view{
            {std::floor(setup.authored_height_range[0]), std::floor(setup.authored_height_range[1] + 1.f)},
            setup.edge_texels};
        if (!(view.height_range[1] > view.height_range[0])) {
            return {};
        }
        view.cascades.reserve(setup.cascade_steps.size());
        for (const auto texel_step : setup.cascade_steps) {
            const auto step = static_cast<float>(texel_step);
            auto &cascade = view.cascades.emplace_back(
                WeatherDepthView::Cascade{{std::floor(eye[0] / step) * step, std::floor(eye[1] / step) * step},
                    static_cast<float>(view.edge_texels) * step * 0.5f,
                    texel_step});
            if (setup.authored_tiles) {
                cascade.prepared_tiles =
                    std::ranges::count_if(setup.tiles, [&](const asset::SceneWeatherDepthTile &tile) {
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
                std::ranges::equal(row.regional_rain,
                    std::views::iota(std::size_t{}, row.spatial_volumes.size()),
                    std::ranges::equal_to{},
                    &asset::SceneWeatherRegionRain::volume);
        }

    }

    bool SceneGeometry::uses_regional_rain_projection(const asset::SceneWeatherRow &row) {
        return has_regional_rain_inputs(row) && std::ranges::any_of(row.regional_rain, [](const auto &rain) {
            return rain.nearest_page->precipitation_projection.has_value();
        });
    }

    namespace {
        bool nearest_rain_available(const SceneGeometry &scene, const asset::SceneWeatherRow &row) {
            if (!has_regional_rain_inputs(row)) {
                return false;
            }
            if (!SceneGeometry::uses_regional_rain_projection(row)) {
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
            (puddles_ready ? Volume::puddle_channel : 0u) | (wetness_ready ? Volume::base_wetness_channel : 0u);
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
            const float base_wetness = wetness_ready ? volume.nearest_wetness->amounts[0]
                : page                               ? page->base_wetness
                                                     : 0.f;
            values.push_back({{bounds.center[0],
                                  bounds.center[1],
                                  volume.classified_input->edge_reciprocal_width,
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
}
