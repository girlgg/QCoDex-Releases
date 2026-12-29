#include <qcodex/preview/lighting.hpp>
#include <set>
#include <qcodex/serialization/json.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <qcodex/localization/message.hpp>
#include "capture_settings.hpp"
#include <qcodex/pipeline/outputs.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <variant>

namespace qcodex::preview::capture_configuration {
    using Number = glz::generic_u64;
    using Numbers = std::vector<Number>;
    /// @brief 显式标量类型的材质参数；只有参数组件保留动态数值类型。
    struct Parameter {
        std::string type;
        Numbers values;
    };
    using ParameterInput = std::variant<Numbers, Parameter>;
    using Parameters = std::map<std::string, ParameterInput, std::less<>>;
    struct Identity {
        std::string provider, game, build;
    };
    struct Overrides {
        Identity identity;
        std::map<std::string, Parameters, std::less<>> materials;
    };
    struct Environment {
        std::optional<std::string> path;
        float rotation_radians = 0, strength = 1;
        bool show_background = true;
    };
    struct Light {
        bool sun = false;
        std::string kind;
        std::array<float, 3> radiance{};
        std::optional<std::array<float, 3>> direction, center, axis_u, axis_v;
    };
    struct RawOutputs {
        Identity identity;
        std::string owner_material;
        std::optional<std::string> owner_source_asset;
        std::vector<std::string> resources;
        bool scene_sample_depth = false;
        std::uint64_t max_bytes = 0;
    };
    /// @brief 捕获设置的已知信封；缺省值与可空字段分别建模，不解释原生私有材质语义。
    struct Document {
        std::vector<asset::SceneObject> scene_objects;
        std::string schema, pipeline = "auto", renderer = "auto", technique = "forward";
        std::optional<std::string> denoiser;
        std::optional<bool> denoise_enabled;
        Parameters parameters;
        std::uint32_t path_samples = 64, path_max_depth = 8;
        std::optional<std::uint32_t> width, height, edge;
        std::optional<std::array<float, 3>> eye_direction, camera_up;
        std::optional<std::array<float, 3>> model_center;
        std::optional<float> model_radius;
        std::optional<std::uint32_t> model_lod;
        bool highest_visible_mips = false;
        float near_clip_meters = .01f;
        float vertical_fov_degrees = 45.f;
        std::optional<float> source_units_per_meter;
        std::optional<CaptureDismemberment> dismemberment;
        float exposure = 0;
        std::string material_view = "lit";
        std::string material_display = "native";
        std::optional<std::uint32_t> display_flags, only_material;
        std::optional<Environment> environment;
        std::optional<std::array<float, 3>> background_rgb;
        std::optional<float> map_sky_sample;
        std::optional<std::uint32_t> map_environment_state;
        bool map_sky = true;
        bool map_color_grade = true;
        bool map_veil = true;
        std::optional<bool> auto_exposure;
        std::optional<std::string> lighting_preset;
        bool map_local_exposure = true;
        bool map_atmospheric_fog = true;
        std::optional<std::uint32_t> map_atmospheric_fog_state;
        bool map_water_coverage = true;
        bool map_water_reflection = true;
        /// @brief 允许粒子先累加屏幕偏移。关闭时由各批直接取样冻结的场景颜色。
        bool effect_distortion_vectors = true;
        bool map_water_hg_phase = true;
        bool map_water_waves = true;
        bool map_water_height_normals = true;
        bool map_water_vertex_foam = false;
        bool map_water_local_foam = true;
        bool map_water_local_foam_detail = true;
        bool map_water_thin_film = true;
        bool map_water_direct_lighting = true;
        bool map_water_static_sun_shadow = true;
        /// @brief FF25 投影遮罩两轴各两位的采样位置，5 表示零偏移。
        std::uint32_t shadow_sample_phase = 5;
        /// @brief 对支持解析噪声的投影遮罩按灯空间位置抖动阈值。
        bool shadow_dither = false;
        /// @brief FF 视图内主动请求投影的原生锥灯序号，从零开始。
        std::vector<std::uint32_t> spot_shadow_lights;
        /// @brief FF 相机预通道的屏幕空间间接光遮蔽。
        std::optional<bool> screen_occlusion;
        /// @brief 太阳投影级数，1 至 3 级。
        std::uint32_t sun_cascades = 1;
        /// @brief 在支持的管线中从相机深度补充太阳接触阴影。
        bool sun_contact_shadows = false;
        bool map_water_moment_sun_shadow = false;
        std::uint32_t map_water_moment_sun_edge = 512;
        bool map_water_moment_sun_blend = true;
        bool map_water_moment_sun_tile_filter = true;
        std::uint32_t map_water_moment_sun_history_frames = 0;
        std::uint32_t temporal_frames = 0;
        double bf_history_step_seconds = 0;
        float bf_temporal_motion_divisor = 0;
        /// @brief BF 运动模糊快门倍率，零关闭。
        float bf_motion_shutter = 0;
        /// @brief BF 原生空间近景起止、远景起止距离和全分辨率弥散圈尺度（像素）。
        std::optional<std::array<float, 5>> bf_circular_dof;
        bool map_water_moving_normals = true;
        float map_water_wave_time = 0;
        bool map_cloud_shape = true;
        bool map_cloud_directional_scattering = true;
        bool map_directional_lighting = true;
        bool map_spot_lighting = true;
        bool map_baked_lighting = true;
        bool map_reflection_probes = true;
        bool map_sky_irradiance = true;
        std::optional<pipeline::SkyIrradianceFallbackTransition> map_sky_irradiance_fallback_transition;
        bool map_sky_irradiance_blocks = true;
        std::uint32_t effect_detail = 3, effect_quality = 3;
        bool map_effects = true;
        double effect_time_seconds = 0;
        /// @brief 独立粒子的停止发射秒数与单独显示的根组件序号。
        std::optional<double> effect_stop_seconds;
        std::optional<std::uint32_t> effect_component;
        bool map_baked_volumes = true;
        bool map_surface_lightmap = true;
        bool map_static_decals = true;
        bool map_surface_weather = true;
        bool map_surface_puddles = true;
        bool map_nearest_puddle_projection = true;
        bool map_nearest_wetness_projection = true;
        bool map_nearest_rain_projection = true;
        bool map_classified_weather = true;
        bool map_classified_weather_secondary_projection = true;
        bool map_classified_weather_sparse = true;
        bool map_classified_weather_pixel_occlusion = true;
        bool map_global_wind = true;
        std::optional<std::uint32_t> map_weather_row;
        std::optional<float> map_weather_phase;
        std::optional<double> map_weather_time;
        std::optional<std::vector<Light>> lights;
        std::optional<Overrides> material_overrides;
        std::optional<RawOutputs> raw_outputs;
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_unknown_keys = true;
        }
    };
    /// @brief 已给出的不可空可选成员按实际类型读取；缺省才保留 optional 空值。
    template<auto Member> struct NonNull;
    template<class C, class T, std::optional<T> C::*Member> struct NonNull<Member> {
        static constexpr auto read = [](C &document, glz::raw_json_view raw, glz::context &context) {
            T value{};
            if constexpr (std::integral<T> && !std::same_as<T, bool>) {
                if (!serialization::read_integer(raw, value, context)) {
                    return;
                }
            } else {
                if (const auto error = glz::read<ReadOptions{}>(value, raw.str); error) {
                    context.error = error.ec;
                    return;
                }
            }
            if constexpr (std::integral<T> && !std::same_as<T, bool>) {
                document.*Member = value;
            } else {
                document.*Member = std::move(value);
            }
        };
        static constexpr auto value = glz::custom<read, Member>;
    };
    /// @brief 可空无符号捕获索引沿用非负词法约束，拒绝负零。
    template<auto Member> struct Index;
    template<class C, class T, std::optional<T> C::*Member> struct Index<Member> {
        static constexpr auto read = [](C &document, glz::raw_json_view raw, glz::context &context) {
            const auto begin = raw.str.find_first_not_of(" \t\r\n");
            if (begin != raw.str.npos && raw.str[begin] == '-') {
                context.error = glz::error_code::parse_number_failure;
                return;
            }
            serialization::IntegerField<Member>::read(document, raw, context);
        };
        static constexpr auto value = glz::custom<read, Member>;
    };
}
template<> struct glz::meta<qcodex::pipeline::SkyIrradianceFallbackTransition> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::asset::SceneObject> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "id";
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Parameter> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Identity> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Overrides> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Environment> {
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Light> {
    using T = qcodex::preview::capture_configuration::Light;
    static constexpr auto value = glz::object("kind",
        &T::kind,
        "sun",
        &T::sun,
        "radiance",
        &T::radiance,
        "direction",
        qcodex::preview::capture_configuration::NonNull<&T::direction>::value,
        "center",
        qcodex::preview::capture_configuration::NonNull<&T::center>::value,
        "axis_u",
        qcodex::preview::capture_configuration::NonNull<&T::axis_u>::value,
        "axis_v",
        qcodex::preview::capture_configuration::NonNull<&T::axis_v>::value);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "kind" || key == "radiance";
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::RawOutputs> {
    using T = qcodex::preview::capture_configuration::RawOutputs;
    static constexpr auto value = glz::object("identity",
        &T::identity,
        "owner_material",
        &T::owner_material,
        "owner_source_asset",
        qcodex::preview::capture_configuration::NonNull<&T::owner_source_asset>::value,
        "resources",
        &T::resources,
        "scene_sample_depth",
        &T::scene_sample_depth,
        "max_bytes",
        qcodex::serialization::IntegerField<&T::max_bytes>::value);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "owner_source_asset" && key != "owner_material";
    }
};
template<> struct glz::meta<qcodex::preview::capture_configuration::Document> {
    using T = qcodex::preview::capture_configuration::Document;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "pipeline",
        &T::pipeline,
        "renderer",
        &T::renderer,
        "technique",
        &T::technique,
        "denoise_enabled",
        qcodex::preview::capture_configuration::NonNull<&T::denoise_enabled>::value,
        "denoiser",
        qcodex::preview::capture_configuration::NonNull<&T::denoiser>::value,
        "parameters",
        &T::parameters,
        "path_samples",
        qcodex::serialization::IntegerField<&T::path_samples>::value,
        "path_max_depth",
        qcodex::serialization::IntegerField<&T::path_max_depth>::value,
        "width",
        qcodex::preview::capture_configuration::NonNull<&T::width>::value,
        "height",
        qcodex::preview::capture_configuration::NonNull<&T::height>::value,
        "edge",
        qcodex::preview::capture_configuration::NonNull<&T::edge>::value,
        "eye_direction",
        &T::eye_direction,
        "camera_up",
        &T::camera_up,
        "model_center",
        &T::model_center,
        "model_lod",
        &T::model_lod,
        "highest_visible_mips",
        &T::highest_visible_mips,
        "model_radius",
        &T::model_radius,
        "near_clip_meters",
        &T::near_clip_meters,
        "vertical_fov_degrees",
        &T::vertical_fov_degrees,
        "source_units_per_meter",
        &T::source_units_per_meter,
        "exposure",
        &T::exposure,
        "material_view",
        &T::material_view,
        "material_display",
        &T::material_display,
        "map_sky_sample",
        &T::map_sky_sample,
        "map_environment_state",
        &T::map_environment_state,
        "map_sky",
        &T::map_sky,
        "map_color_grade",
        &T::map_color_grade,
        "map_veil",
        &T::map_veil,
        "auto_exposure",
        &T::auto_exposure,
        "lighting_preset",
        &T::lighting_preset,
        "map_local_exposure",
        &T::map_local_exposure,
        "map_atmospheric_fog",
        &T::map_atmospheric_fog,
        "map_atmospheric_fog_state",
        &T::map_atmospheric_fog_state,
        "map_water_coverage",
        &T::map_water_coverage,
        "map_water_reflection",
        &T::map_water_reflection,
        "effect_distortion_vectors",
        &T::effect_distortion_vectors,
        "map_water_hg_phase",
        &T::map_water_hg_phase,
        "map_water_waves",
        &T::map_water_waves,
        "map_water_height_normals",
        &T::map_water_height_normals,
        "map_water_vertex_foam",
        &T::map_water_vertex_foam,
        "map_water_local_foam",
        &T::map_water_local_foam,
        "map_water_local_foam_detail",
        &T::map_water_local_foam_detail,
        "map_water_thin_film",
        &T::map_water_thin_film,
        "map_water_direct_lighting",
        &T::map_water_direct_lighting,
        "map_water_static_sun_shadow",
        &T::map_water_static_sun_shadow,
        "shadow_sample_phase",
        &T::shadow_sample_phase,
        "shadow_dither",
        &T::shadow_dither,
        "spot_shadow_lights",
        &T::spot_shadow_lights,
        "screen_occlusion",
        &T::screen_occlusion,
        "sun_cascades",
        &T::sun_cascades,
        "sun_contact_shadows",
        &T::sun_contact_shadows,
        "map_water_moment_sun_shadow",
        &T::map_water_moment_sun_shadow,
        "map_water_moment_sun_edge",
        &T::map_water_moment_sun_edge,
        "map_water_moment_sun_blend",
        &T::map_water_moment_sun_blend,
        "map_water_moment_sun_tile_filter",
        &T::map_water_moment_sun_tile_filter,
        "map_water_moment_sun_history_frames",
        &T::map_water_moment_sun_history_frames,
        "temporal_frames",
        &T::temporal_frames,
        "bf_history_step_seconds",
        &T::bf_history_step_seconds,
        "bf_temporal_motion_divisor",
        &T::bf_temporal_motion_divisor,
        "bf_motion_shutter",
        &T::bf_motion_shutter,
        "bf_circular_dof",
        &T::bf_circular_dof,
        "map_water_moving_normals",
        &T::map_water_moving_normals,
        "map_water_wave_time",
        &T::map_water_wave_time,
        "map_cloud_shape",
        &T::map_cloud_shape,
        "map_cloud_directional_scattering",
        &T::map_cloud_directional_scattering,
        "map_directional_lighting",
        &T::map_directional_lighting,
        "map_spot_lighting",
        &T::map_spot_lighting,
        "map_baked_lighting",
        &T::map_baked_lighting,
        "map_reflection_probes",
        &T::map_reflection_probes,
        "map_sky_irradiance",
        &T::map_sky_irradiance,
        "map_sky_irradiance_fallback_transition",
        qcodex::preview::capture_configuration::NonNull<&T::map_sky_irradiance_fallback_transition>::value,
        "map_sky_irradiance_blocks",
        &T::map_sky_irradiance_blocks,
        "map_effects",
        &T::map_effects,
        "effect_detail",
        &T::effect_detail,
        "effect_quality",
        &T::effect_quality,
        "effect_time_seconds",
        &T::effect_time_seconds,
        "effect_stop_seconds",
        &T::effect_stop_seconds,
        "effect_component",
        &T::effect_component,
        "map_baked_volumes",
        &T::map_baked_volumes,
        "map_surface_lightmap",
        &T::map_surface_lightmap,
        "map_static_decals",
        &T::map_static_decals,
        "map_surface_weather",
        &T::map_surface_weather,
        "map_surface_puddles",
        &T::map_surface_puddles,
        "map_nearest_puddle_projection",
        &T::map_nearest_puddle_projection,
        "map_nearest_wetness_projection",
        &T::map_nearest_wetness_projection,
        "map_nearest_rain_projection",
        &T::map_nearest_rain_projection,
        "map_classified_weather",
        &T::map_classified_weather,
        "map_classified_weather_secondary_projection",
        &T::map_classified_weather_secondary_projection,
        "map_classified_weather_sparse",
        &T::map_classified_weather_sparse,
        "map_classified_weather_pixel_occlusion",
        &T::map_classified_weather_pixel_occlusion,
        "map_global_wind",
        &T::map_global_wind,
        "map_weather_row",
        qcodex::preview::capture_configuration::Index<&T::map_weather_row>::value,
        "map_weather_phase",
        &T::map_weather_phase,
        "map_weather_time",
        &T::map_weather_time,
        "display_flags",
        qcodex::preview::capture_configuration::Index<&T::display_flags>::value,
        "only_material",
        qcodex::preview::capture_configuration::Index<&T::only_material>::value,
        "environment",
        &T::environment,
        "background_rgb",
        &T::background_rgb,
        "lights",
        &T::lights,
        "material_overrides",
        &T::material_overrides,
        "scene_objects",
        &T::scene_objects,
        "raw_outputs",
        &T::raw_outputs,
        "dismemberment",
        &T::dismemberment);
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
namespace qcodex::preview {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_capture_settings", std::move(message)};
        }
        bool direction(const Vector3 &v) {
            return std::isfinite(v.length()) && v.length() >= .001f;
        }
        bool finite(const std::array<float, 3> &v) {
            return std::ranges::all_of(v, [](float x) {
                return std::isfinite(x);
            });
        }
        bool parameter(const capture_configuration::ParameterInput &input,
            material::Value &output,
            diagnostics::Failure &failure) {
            const auto *typed = std::get_if<capture_configuration::Parameter>(&input);
            const auto &values = typed ? typed->values : std::get<capture_configuration::Numbers>(input);
            const std::string_view type = typed ? std::string_view(typed->type) : std::string_view("f32");
            if (type == "f32") {
                std::vector<float> result;
                for (const auto &value : values) {
                    if (!value.is_number()) {
                        failure =
                            invalid(localization::message("message.capture-settings.capture_f32_value_is_not_numeric"));
                        return false;
                    }
                    const auto number = value.as<float>();
                    if (!std::isfinite(number)) {
                        failure =
                            invalid(localization::message("message.capture-settings.capture_f32_value_is_not_finite"));
                        return false;
                    }
                    result.push_back(number);
                }
                output = std::move(result);
                return true;
            }
            if (type == "u32") {
                std::vector<std::uint32_t> result;
                for (const auto &value : values) {
                    std::uint32_t number = 0;
                    if (!serialization::read_integer_value(value, number)) {
                        failure = invalid(
                            localization::message("message.capture-settings.capture_u32_value_is_out_of_range"));
                        return false;
                    }
                    result.push_back(number);
                }
                output = std::move(result);
                return true;
            }
            if (type == "i32") {
                std::vector<std::int32_t> result;
                for (const auto &value : values) {
                    std::int32_t number = 0;
                    if (!serialization::read_integer_value(value, number)) {
                        failure = invalid(
                            localization::message("message.capture-settings.capture_i32_value_is_out_of_range"));
                        return false;
                    }
                    result.push_back(number);
                }
                output = std::move(result);
                return true;
            }
            failure = invalid(localization::message("message.capture-settings.unknown_capture_parameter_scalar_type"));
            return false;
        }
        bool parameters(
            const capture_configuration::Parameters &input, material::Values &output, diagnostics::Failure &failure) {
            material::Values result;
            for (const auto &[name, value] : input) {
                material::Value converted;
                if (!parameter(value, converted, failure)) {
                    return false;
                }
                result.emplace(name, std::move(converted));
            }
            output = std::move(result);
            return true;
        }
    }
    bool capture_camera_directions(const CaptureSettings &options,
        asset::SourceUpAxis axis,
        std::array<float, 3> &eye,
        std::array<float, 3> &up,
        diagnostics::Failure &failure) {
        const bool y_up = axis == asset::SourceUpAxis::positive_y;
        const auto actual_eye = options.eye.value_or(y_up ? std::array{1.2f, .8f, 2.f} : std::array{1.2f, -2.f, .8f});
        const auto actual_up = options.up.value_or(y_up ? std::array{0.f, 1.f, 0.f} : std::array{0.f, 0.f, 1.f});
        if (Vector3::crossProduct(Vector3(actual_eye).normalized(), Vector3(actual_up).normalized()).length() < .001f) {
            failure = invalid(localization::message(
                "message.capture-settings.capture_eye_and_up_need_independent_finite_directions"));
            return false;
        }
        eye = actual_eye;
        up = actual_up;
        return true;
    }
    bool capture_clipping(const CaptureSettings &options,
        const pipeline::SceneGeometry &scene,
        const render::GeometrySummary &geometry,
        const std::array<float, 3> &eye,
        render::CameraClipping &output,
        diagnostics::Failure &failure) {
        auto units = scene.source_units_per_meter;
        if (options.source_units_per_meter) {
            if (units > 0 && units != *options.source_units_per_meter) {
                failure = {"source_scale_conflict", "Capture source units differ from the provider declaration"};
                return false;
            }
            units = *options.source_units_per_meter;
        }
        if (!geometry.bounds) {
            failure = {"geometry_unavailable", "Camera clipping requires complete display bounds"};
            return false;
        }
        const auto &bounds = *geometry.bounds;
        std::array<float, 3> center;
        float squared = 0;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            center[axis] = bounds[0][axis] * .5f + bounds[1][axis] * .5f;
            const auto half = bounds[1][axis] * .5f - bounds[0][axis] * .5f;
            squared += half * half;
        }
        const auto &m = scene.display_model;
        const auto clipping = render::camera_clipping(
            options.lens, units * std::hypot(m[0], m[1], m[2]), eye, center, std::sqrt(squared));
        if (!clipping) {
            failure = {
                "source_scale_unavailable", "Camera requires verified positive source units and valid clipping planes"};
            return false;
        }
        output = *clipping;
        return true;
    }
    bool read_capture_settings(std::string_view text,
        CaptureSettings &output,
        diagnostics::Failure &failure,
        const render::DenoiseOptions &defaults) {
        capture_configuration::Document doc;
        if (const auto error = glz::read<capture_configuration::ReadOptions{}>(doc, text); error) {
            failure = invalid(glz::format_error(error, text));
            return false;
        }
        const auto begin = text.find_first_not_of(" \t\r\n");
        const auto end = text.find_last_not_of(" \t\r\n");
        const bool empty_object = begin != text.npos && text[begin] == '{' && text[end] == '}' &&
            text.find_first_not_of(" \t\r\n", begin + 1) == end;
        if (!empty_object && doc.schema != "qcodex.preview-capture/1") {
            failure = invalid(localization::message("message.capture-settings.unknown_capture_settings_version"));
            return false;
        }
        CaptureSettings out;
        out.path_samples = doc.path_samples;
        out.path_max_depth = doc.path_max_depth;
        out.dismemberment = std::move(doc.dismemberment);
        out.denoise = defaults;
        out.denoise.enabled = doc.denoise_enabled.value_or(defaults.enabled);
        if (!doc.denoiser) {
            out.denoise.kind = defaults.kind;
        } else if (*doc.denoiser == "oidn") {
            out.denoise.kind = render::DenoiserKind::oidn;
        } else if (*doc.denoiser == "optix") {
            out.denoise.kind = render::DenoiserKind::optix;
        } else {
            failure = invalid("Unknown denoiser; select oidn or optix");
            return false;
        }
        if (doc.width.has_value() != doc.height.has_value()) {
            failure = invalid("Capture width and height must be supplied together");
            return false;
        }
        if (doc.width) {
            if (!*doc.width || !*doc.height || *doc.width > 16384 || *doc.height > 16384 || doc.edge) {
                failure = invalid("Capture dimensions must be 1-16384; choose dimensions or edge");
                return false;
            }
            out.width = *doc.width;
            out.height = *doc.height;
        }
        if (doc.edge) {
            if (*doc.edge < 64 || *doc.edge > 2048 || *doc.edge % 64) {
                failure = invalid(localization::message(
                    "message.capture-settings.capture_edge_must_be_64_2048_and_a_multiple_of_64"));
                return false;
            }
            out.edge = *doc.edge;
        }
        if (!parameters(doc.parameters, out.parameters, failure)) {
            return false;
        }
        out.automatic_pipeline = doc.pipeline == "auto";
        const auto selected =
            out.automatic_pipeline ? std::optional{pipeline::Kind::qcodex} : pipeline::parse_kind(doc.pipeline);
        if (!selected) {
            failure = invalid("Unknown pipeline, expected auto, qcodex, ff or bf");
            return false;
        }
        out.pipeline_kind = *selected;
        out.renderer = doc.renderer;
        if (doc.technique == "forward") {
            out.technique = render::Technique::forward;
        } else if (doc.technique == "path_tracing") {
            out.technique = render::Technique::path_tracing;
        } else if (doc.technique == "deferred") {
            out.technique = render::Technique::deferred;
        } else if (doc.technique == "ray_traced_ao") {
            failure = invalid("ray_traced_ao has been removed; select forward, deferred or path_tracing");
            return false;
        } else {
            failure = invalid("Unknown render technique");
            return false;
        }
        out.eye = doc.eye_direction;
        out.up = doc.camera_up;
        out.center = doc.model_center;
        out.radius = doc.model_radius;
        out.model_lod = doc.model_lod;
        out.highest_visible_mips = doc.highest_visible_mips;
        if (out.model_lod && *out.model_lod > 6) {
            failure = invalid("model_lod must be in [0,6]");
            return false;
        }
        if ((out.center && !finite(*out.center)) || (out.eye && !finite(*out.eye)) || (out.up && !finite(*out.up))) {
            failure = invalid(localization::message("message.capture-settings.capture_vector_is_not_finite"));
            return false;
        }
        out.lens.near_meters = doc.near_clip_meters;
        out.lens.vertical_fov_degrees = doc.vertical_fov_degrees;
        out.source_units_per_meter = doc.source_units_per_meter;
        out.exposure = doc.exposure;
        out.map_sky_sample = doc.map_sky_sample;
        out.map_environment_state = doc.map_environment_state;
        out.map_sky = doc.map_sky;
        out.map_color_grade = doc.map_color_grade;
        out.map_veil = doc.map_veil;
        out.auto_exposure = doc.auto_exposure;
        if (doc.lighting_preset && (!std::ranges::contains(lighting_presets, *doc.lighting_preset) || doc.lights)) {
            failure = invalid("Choose a built-in lighting_preset or explicit lights");
            return false;
        }
        out.lighting_preset = doc.lighting_preset;
        out.map_local_exposure = doc.map_local_exposure;
        out.map_atmospheric_fog = doc.map_atmospheric_fog;
        out.map_atmospheric_fog_state = doc.map_atmospheric_fog_state;
        out.map_water_coverage = doc.map_water_coverage;
        out.map_water_reflection = doc.map_water_reflection;
        out.effect_distortion_vectors = doc.effect_distortion_vectors;
        out.map_water_hg_phase = doc.map_water_hg_phase;
        if (!std::isfinite(doc.map_water_wave_time)) {
            failure = invalid("Map water wave time must be finite");
            return false;
        }
        out.map_water_waves = doc.map_water_waves;
        out.map_water_height_normals = doc.map_water_height_normals;
        out.map_water_vertex_foam = doc.map_water_vertex_foam;
        out.map_water_local_foam = doc.map_water_local_foam;
        out.map_water_local_foam_detail = doc.map_water_local_foam_detail;
        out.map_water_thin_film = doc.map_water_thin_film;
        out.map_water_direct_lighting = doc.map_water_direct_lighting;
        out.map_water_static_sun_shadow = doc.map_water_static_sun_shadow;
        out.shadow_sample_phase = doc.shadow_sample_phase;
        out.shadow_dither = doc.shadow_dither;
        out.spot_shadow_lights = doc.spot_shadow_lights;
        out.explicit_screen_occlusion = doc.screen_occlusion.has_value();
        out.screen_occlusion = doc.screen_occlusion.value_or(out.pipeline_kind == pipeline::Kind::ff);
        out.sun_cascades = doc.sun_cascades;
        out.sun_contact_shadows = doc.sun_contact_shadows;
        out.map_water_moment_sun_shadow = doc.map_water_moment_sun_shadow;
        out.map_water_moment_sun_edge = doc.map_water_moment_sun_edge;
        out.map_water_moment_sun_blend = doc.map_water_moment_sun_blend;
        out.map_water_moment_sun_tile_filter = doc.map_water_moment_sun_tile_filter;
        out.map_water_moment_sun_history_frames = doc.map_water_moment_sun_history_frames;
        out.temporal_frames = doc.temporal_frames;
        out.bf_history_step_seconds = doc.bf_history_step_seconds;
        out.bf_temporal_motion_divisor = doc.bf_temporal_motion_divisor;
        out.bf_motion_shutter = doc.bf_motion_shutter;
        out.bf_circular_dof = doc.bf_circular_dof;
        out.map_water_moving_normals = doc.map_water_moving_normals;
        out.map_water_wave_time = doc.map_water_wave_time;
        out.map_cloud_shape = doc.map_cloud_shape;
        out.map_cloud_directional_scattering = doc.map_cloud_directional_scattering;
        out.map_directional_lighting = doc.map_directional_lighting;
        out.map_spot_lighting = doc.map_spot_lighting;
        out.map_baked_lighting = doc.map_baked_lighting;
        out.map_reflection_probes = doc.map_reflection_probes;
        out.map_sky_irradiance = doc.map_sky_irradiance;
        out.map_sky_irradiance_fallback_transition = doc.map_sky_irradiance_fallback_transition;
        out.map_sky_irradiance_blocks = doc.map_sky_irradiance_blocks;
        out.map_effects = doc.map_effects;
        out.effect_detail = doc.effect_detail;
        out.effect_quality = doc.effect_quality;
        out.effect_time_seconds = doc.effect_time_seconds;
        out.effect_stop_seconds = doc.effect_stop_seconds;
        out.effect_component = doc.effect_component;
        out.map_baked_volumes = doc.map_baked_volumes;
        out.map_surface_lightmap = doc.map_surface_lightmap;
        out.map_static_decals = doc.map_static_decals;
        out.map_surface_weather = doc.map_surface_weather;
        out.map_surface_puddles = doc.map_surface_puddles;
        out.map_nearest_puddle_projection = doc.map_nearest_puddle_projection;
        out.map_nearest_wetness_projection = doc.map_nearest_wetness_projection;
        out.map_nearest_rain_projection = doc.map_nearest_rain_projection;
        out.map_classified_weather = doc.map_classified_weather;
        out.map_classified_weather_secondary_projection = doc.map_classified_weather_secondary_projection;
        out.map_classified_weather_sparse = doc.map_classified_weather_sparse;
        out.map_classified_weather_pixel_occlusion = doc.map_classified_weather_pixel_occlusion;
        out.map_global_wind = doc.map_global_wind;
        out.map_weather_row = doc.map_weather_row;
        out.map_weather_phase = doc.map_weather_phase;
        out.map_weather_time = doc.map_weather_time;
        if (doc.material_display == "native") {
            out.material_display = pipeline::MaterialDisplay::native;
        } else if (doc.material_display == "geometry") {
            out.material_display = pipeline::MaterialDisplay::geometry;
        } else if (doc.material_display == "wire") {
            out.material_display = pipeline::MaterialDisplay::wire;
        } else if (doc.material_display == "face_orientation") {
            out.material_display = pipeline::MaterialDisplay::face_orientation;
        } else {
            failure = invalid("Unknown material display; select native, geometry, wire or face_orientation");
            return false;
        }
        const auto view = std::ranges::find(capture_views, doc.material_view);
        if (view == capture_views.end()) {
            failure = invalid(localization::message("message.capture-settings.unknown_capture_material_view"));
            return false;
        }
        out.view = static_cast<std::uint32_t>(view - capture_views.begin());
        out.flags = doc.display_flags.value_or(0);
        out.only_material = doc.only_material;
        if (out.flags > 15) {
            failure =
                invalid(localization::message("message.capture-settings.capture_integer_setting_is_out_of_range"));
            return false;
        }
        out.background = doc.background_rgb;
        if (out.background && (!finite(*out.background) || std::ranges::any_of(*out.background, [](float x) {
            return x < 0 || x > 1;
        }))) {
            failure =
                invalid(localization::message("message.capture-settings.capture_background_must_be_linear_rgb_in_0_1"));
            return false;
        }
        if (doc.environment) {
            if (out.background) {
                failure = invalid(
                    localization::message("message.capture-settings.hdr_environment_conflicts_with_background_rgb"));
                return false;
            }
            CaptureEnvironment environment;
            environment.rotation = doc.environment->rotation_radians;
            environment.strength = doc.environment->strength;
            environment.background = doc.environment->show_background;
            if (doc.environment->path) {
                if (doc.environment->path->empty()) {
                    failure = invalid(localization::message("message.capture-settings.capture_hdr_path_is_empty"));
                    return false;
                }
                std::filesystem::path path;
                if (!io::decode_path(*doc.environment->path, path, failure)) {
                    return false;
                }
                environment.path = std::move(path);
            }
            if (!std::isfinite(environment.rotation) || !std::isfinite(environment.strength) ||
                environment.strength < 0 || environment.strength > 10) {
                failure =
                    invalid(localization::message("message.capture-settings.invalid_capture_hdr_rotation_or_strength"));
                return false;
            }
            out.environment = std::move(environment);
        }
        if (doc.lights) {
            if (doc.lights->size() > render::max_scene_lights) {
                failure = invalid("Invalid capture lights");
                return false;
            }
            out.lights.emplace();
            for (const auto &input : *doc.lights) {
                if (!finite(input.radiance) || std::ranges::any_of(input.radiance, [](float x) {
                    return x < 0;
                })) {
                    failure =
                        invalid(localization::message("message.capture-settings.capture_radiance_must_be_nonnegative"));
                    return false;
                }
                render::SceneLight light;
                light.radiance = {input.radiance[0], input.radiance[1], input.radiance[2], 0};
                if (input.kind == "directional") {
                    if (!input.direction || input.center || input.axis_u || input.axis_v || !finite(*input.direction) ||
                        !direction(*input.direction)) {
                        failure =
                            invalid(localization::message("message.capture-settings.invalid_capture_light_direction"));
                        return false;
                    }
                    const auto source = -Vector3(*input.direction).normalized();
                    light.source = {source.x(), source.y(), source.z(), 0};
                } else if (input.kind == "rectangle") {
                    if (input.direction || !input.center || !input.axis_u || !input.axis_v || !finite(*input.center) ||
                        !finite(*input.axis_u) || !finite(*input.axis_v)) {
                        failure = invalid(
                            localization::message("message.capture-settings.invalid_capture_rectangle_geometry"));
                        return false;
                    }
                    const Vector3 u(*input.axis_u), v(*input.axis_v);
                    const auto area = Vector3::crossProduct(u, v).length();
                    if (!direction(u) || !direction(v) || !std::isfinite(area) || area < .000001f) {
                        failure = invalid(
                            localization::message("message.capture-settings.invalid_capture_rectangle_geometry"));
                        return false;
                    }
                    light.source = {(*input.center)[0], (*input.center)[1], (*input.center)[2], 1};
                    light.axis_u = {u.x(), u.y(), u.z(), 0};
                    light.axis_v = {v.x(), v.y(), v.z(), 0};
                } else {
                    failure = invalid(localization::message("message.capture-settings.unknown_capture_light_kind"));
                    return false;
                }
                if (input.sun) {
                    if (input.kind != "directional" || out.sun_light) {
                        failure = invalid("Only one directional light can be selected as the sun");
                        return false;
                    }
                    out.sun_light = static_cast<std::uint32_t>(out.lights->size());
                }
                out.lights->push_back(light);
            }
        }
        if (doc.material_overrides) {
            const auto &id = doc.material_overrides->identity;
            out.identity = source::FormatIdentity{id.provider, id.game, id.build};
            for (const auto &[name, values] : doc.material_overrides->materials) {
                if (name.empty()) {
                    failure =
                        invalid(localization::message("message.capture-settings.invalid_capture_material_override"));
                    return false;
                }
                if (!parameters(values, out.overrides[name], failure)) {
                    return false;
                }
            }
        }
        out.scene.objects = std::move(doc.scene_objects);
        if (doc.raw_outputs) {
            const auto &input = *doc.raw_outputs;
            CaptureRawOutputs raw;
            raw.identity = {input.identity.provider, input.identity.game, input.identity.build};
            raw.owner = input.owner_material;
            raw.owner_source_asset = input.owner_source_asset;
            raw.resources = input.resources;
            raw.sample_depth = input.scene_sample_depth;
            raw.max_bytes = input.max_bytes;
            const auto count = raw.resources.size() + std::size_t(raw.sample_depth);
            const bool scene_owned = !raw.sample_depth && !raw.owner_source_asset && !raw.resources.empty() &&
                std::ranges::all_of(raw.resources, pipeline::is_scene_capture_output);
            const bool bf_attachments =
                scene_owned && raw.owner.empty() && std::ranges::all_of(raw.resources, [](const auto &name) {
                return !pipeline::bf_output_suffix(name).empty();
            });
            const bool inspection = bf_attachments &&
                (doc.material_view == "base_color" || doc.material_view == "world_normal" ||
                    doc.material_view == "roughness" || doc.material_view == "specular");
            if ((out.view && !inspection) || (raw.owner.empty() && !scene_owned) || raw.owner.size() > 256 || !count ||
                count > 16 || !raw.max_bytes || raw.max_bytes > 512ull * 1024 * 1024 ||
                (raw.owner_source_asset && (raw.owner_source_asset->empty() || raw.owner_source_asset->size() > 256))) {
                failure = invalid("Invalid raw output capture selection or budget");
                return false;
            }
            std::set<std::string> unique;
            for (const auto &name : raw.resources) {
                std::wstring points;
                if (!io::decode_utf8(name, points, failure)) {
                    return false;
                }
                if (name.empty() || name.size() > 256 ||
                    std::ranges::all_of(points,
                        [](auto c) {
                    return c == 32 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
                        c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
                }) ||
                    std::ranges::any_of(points,
                        [](auto c) {
                    return c <= 31 || (c >= 127 && c <= 159);
                }) ||
                    !unique.insert(name).second) {
                    failure = invalid(
                        localization::message("message.capture-settings.invalid_or_duplicate_raw_resource_name"));
                    return false;
                }
            }
            out.raw_outputs = std::move(raw);
        }
        if (!validate_capture_settings(out, failure)) {
            return false;
        }
        out.supplied_json = std::string(text);
        output = std::move(out);
        return true;
    }
    bool valid_bf_circular_dof(const std::array<float, 5> &range) {
        return std::ranges::all_of(range,
                   [](float value) {
            return std::isfinite(value);
        }) &&
            range[1] < range[0] && range[0] <= range[2] && range[2] < range[3] && range[4] > 0 &&
            std::isfinite(range[1] - range[0]) && std::isfinite(range[3] - range[2]) && range[4] / 64.f <= 65504.f;
    }

    bool validate_capture_settings(const CaptureSettings &options, diagnostics::Failure &operation_failure) {
        if (options.effect_stop_seconds &&
            (!std::isfinite(*options.effect_stop_seconds) || *options.effect_stop_seconds < 0 ||
                *options.effect_stop_seconds > 1e9)) {
            operation_failure = invalid("Effect stop time requires 0..1e9 seconds");
            return false;
        }
        if (options.effect_detail > 3 || options.effect_quality > 3 || !std::isfinite(options.effect_time_seconds) ||
            options.effect_time_seconds < 0 || options.effect_time_seconds > 1e9) {
            operation_failure =
                invalid("Effect detail and quality require 0..3 and effect time requires 0..1e9 seconds");
            return false;
        }
        if (!options.scene.objects.empty()) {
            if (options.raw_outputs) {
                const auto &raw = *options.raw_outputs;
                if ((!options.automatic_pipeline && options.pipeline_kind != pipeline::Kind::bf) ||
                    !raw.owner.empty() || raw.owner_source_asset || raw.sample_depth || raw.resources.empty() ||
                    !std::ranges::all_of(raw.resources, [](const auto &name) {
                    return !pipeline::bf_output_suffix(name).empty();
                })) {
                    operation_failure = invalid("Scene assembly supports only BF scene attachments for raw capture");
                    return false;
                }
            }
            if (options.only_material || options.dismemberment ||
                (!options.overrides.empty() && !options.automatic_pipeline &&
                    options.pipeline_kind != pipeline::Kind::bf) ||
                options.technique != render::Technique::forward) {
                operation_failure = invalid(
                    "Scene assembly requires forward drawing without isolation or dismemberment. Edits require BF.");
                return false;
            }
            std::set<std::uint64_t> ids;
            bool primary = false;
            for (const auto &object : options.scene.objects) {
                if (!object.id || !ids.insert(object.id).second || object.source.contains('\0')) {
                    operation_failure = invalid("Scene objects require unique positive ids and valid source names");
                    return false;
                }
                if (!asset::BoneTransform{object.translation, object.rotation}.validate(operation_failure)) {
                    return false;
                }
                primary |= object.visible && object.source.empty();
            }
            if (!primary) {
                operation_failure = invalid("Scene requires a visible placement of the current source");
                return false;
            }
        }
        if (!options.path_samples || options.path_samples > 1048576 || !options.path_max_depth ||
            options.path_max_depth > 64) {
            operation_failure = invalid("Path samples must be 1-1048576 and maximum depth 1-64");
            return false;
        }
        if ((options.width == 0) != (options.height == 0) || options.width > 16384 || options.height > 16384 ||
            (!options.width && (options.edge < 64 || options.edge > 2048 || options.edge % 64))) {
            operation_failure =
                invalid("Capture dimensions must be 1-16384; edge must be 64-2048 and a multiple of 64");
            return false;
        }
        if (options.renderer.empty() || (options.pipeline_kind != pipeline::Kind::ff && options.renderer != "auto")) {
            operation_failure = invalid("Renderer requires a compatible pipeline");
            return false;
        }
        if (options.pipeline_kind == pipeline::Kind::ff &&
            (options.technique != render::Technique::forward ||
                options.material_display != pipeline::MaterialDisplay::native)) {
            operation_failure = {"ff_view_unsupported", "FF requires forward rendering and native material display"};
            return false;
        }
        if ((options.technique != render::Technique::forward && options.technique != render::Technique::deferred &&
                options.technique != render::Technique::path_tracing) ||
            options.view >= capture_views.size() ||
            (options.view >= 7 && options.pipeline_kind != pipeline::Kind::ff)) {
            operation_failure = invalid("Unknown render technique or capture view");
            return false;
        }
        if ((options.eye && !direction(*options.eye)) || (options.up && !direction(*options.up)) ||
            (options.eye && options.up &&
                Vector3::crossProduct(Vector3(*options.eye).normalized(), Vector3(*options.up).normalized()).length() <
                    .001f)) {
            operation_failure = invalid(qcodex::localization::message(
                "message.capture-settings.capture_eye_and_up_need_independent_finite_directions"));
            return false;
        }
        if (!std::isfinite(options.lens.near_meters) || options.lens.near_meters <= 0 ||
            (options.source_units_per_meter &&
                (!std::isfinite(*options.source_units_per_meter) || *options.source_units_per_meter <= 0))) {
            operation_failure = invalid("Camera near clip and supplied source units must be finite and positive");
            return false;
        }
        if (!std::isfinite(options.lens.vertical_fov_degrees) || options.lens.vertical_fov_degrees <= 0.f ||
            options.lens.vertical_fov_degrees >= 180.f) {
            operation_failure = invalid("Vertical field of view must be between 0 and 180 degrees");
            return false;
        }
        if (!std::isfinite(options.exposure) || options.exposure < -5 || options.exposure > 5 ||
            options.radius &&
                (!std::isfinite(*options.radius) || *options.radius <= 0 || !std::isfinite(1.f / *options.radius))) {
            operation_failure = invalid(qcodex::localization::message(
                "message.capture-settings.capture_exposure_or_radius_is_outside_its_domain"));
            return false;
        }
        if (options.shadow_sample_phase > 15) {
            operation_failure = invalid("shadow_sample_phase must be between 0 and 15");
            return false;
        }
        if (options.pipeline_kind != pipeline::Kind::ff &&
            (options.shadow_sample_phase != 5 || options.shadow_dither || !options.spot_shadow_lights.empty() ||
                options.screen_occlusion || options.sun_contact_shadows || options.sun_cascades != 1)) {
            operation_failure = invalid("These shadow and occlusion controls require the FF pipeline");
            return false;
        }
        if (!options.spot_shadow_lights.empty() &&
            (options.spot_shadow_lights.size() > 4 || options.lights || !options.map_spot_lighting)) {
            operation_failure = invalid("spot_shadow_lights requires native local lighting and at most four indices");
            return false;
        }
        if (options.sun_cascades < 1 || options.sun_cascades > 3) {
            operation_failure = invalid("sun_cascades must be between 1 and 3");
            return false;
        }
        const auto moment_edge = options.map_water_moment_sun_edge;
        if (options.temporal_frames &&
            (options.temporal_frames > 32 ||
                (!options.automatic_pipeline && options.pipeline_kind != pipeline::Kind::ff &&
                    options.pipeline_kind != pipeline::Kind::bf) ||
                options.view != 0 || options.map_water_moment_sun_history_frames)) {
            operation_failure =
                invalid("temporal_frames requires BF or FF Lit, 1 to 32 frames and no separate water history");
            return false;
        }
        if (options.bf_motion_shutter &&
            (!options.bf_temporal_motion_divisor || !(options.bf_motion_shutter > 0) ||
                !std::isfinite(options.bf_motion_shutter))) {
            operation_failure =
                invalid("bf_motion_shutter requires BF temporal resolve and a finite positive multiplier");
            return false;
        }
        if (options.bf_circular_dof &&
            (!options.bf_temporal_motion_divisor || !valid_bf_circular_dof(*options.bf_circular_dof))) {
            operation_failure = invalid(
                "bf_circular_dof requires BF temporal resolve, ordered focus ranges and a positive radius scale");
            return false;
        }
        if (options.bf_temporal_motion_divisor &&
            (options.view != 0 || options.material_display != pipeline::MaterialDisplay::native ||
                options.technique != render::Technique::forward || (options.flags & render::display_facing) ||
                !(options.bf_temporal_motion_divisor > 0) || !std::isfinite(options.bf_temporal_motion_divisor) ||
                !std::isfinite((1.f / 60.f) / options.bf_temporal_motion_divisor))) {
            operation_failure =
                invalid("bf_temporal_motion_divisor requires native BF Lit and a finite positive divisor");
            return false;
        }
        if (!std::isfinite(options.bf_history_step_seconds) || options.bf_history_step_seconds < 0 ||
            (options.bf_history_step_seconds > 0 &&
                (options.temporal_frames < 2 ||
                    options.bf_history_step_seconds * (options.temporal_frames - 1) > options.effect_time_seconds))) {
            operation_failure =
                invalid("bf_history_step_seconds requires at least two frames and a nonnegative start time");
            return false;
        }
        if (options.map_water_moment_sun_history_frames > 4) {
            operation_failure = invalid("Water sun moment history frames must be between 0 and 4");
            return false;
        }
        if (moment_edge != 128 && moment_edge != 256 && moment_edge != 512 && moment_edge != 1024) {
            operation_failure = invalid("Water sun moment edge must be 128, 256, 512 or 1024");
            return false;
        }
        if (options.map_sky_sample && (!std::isfinite(*options.map_sky_sample) || *options.map_sky_sample < 0)) {
            operation_failure = invalid("Map sky sample must be finite and nonnegative");
            return false;
        }
        if (options.map_weather_phase && !std::isfinite(*options.map_weather_phase)) {
            operation_failure = invalid("Map weather curve phase must be finite");
            return false;
        }
        if (options.map_weather_time &&
            (!std::isfinite(*options.map_weather_time) || *options.map_weather_time < 0 ||
                std::trunc(*options.map_weather_time * 1000.0) > UINT32_MAX)) {
            operation_failure = invalid("Map weather time must fit the original unsigned millisecond clock");
            return false;
        }
        return true;
    }
    bool capture_settings_json(const CaptureSettings &options, std::string &output, diagnostics::Failure &failure) {
        if (!options.supplied_json.empty()) {
            output = options.supplied_json;
            return true;
        }
        const auto base = glz::obj{"schema",
            "qcodex.preview-capture/1",
            "scene_objects",
            options.scene.objects,
            "pipeline",
            options.automatic_pipeline ? std::string_view("auto") : pipeline::name(options.pipeline_kind),
            "renderer",
            options.renderer,
            "technique",
            render::technique_name(options.technique),
            "denoise_enabled",
            options.denoise.enabled,
            "denoiser",
            render::denoiser_name(options.denoise.kind),
            "path_samples",
            options.path_samples,
            "path_max_depth",
            options.path_max_depth,
            "near_clip_meters",
            options.lens.near_meters,
            "vertical_fov_degrees",
            options.lens.vertical_fov_degrees,
            "source_units_per_meter",
            options.source_units_per_meter,
            "dismemberment",
            options.dismemberment,
            "eye_direction",
            options.eye,
            "model_lod",
            options.model_lod,
            "highest_visible_mips",
            options.highest_visible_mips,
            "camera_up",
            options.up,
            "display_flags",
            options.flags,
            "material_display",
            pipeline::material_display_name(options.material_display),
            "map_sky_sample",
            options.map_sky_sample,
            "map_environment_state",
            options.map_environment_state,
            "map_sky",
            options.map_sky,
            "map_color_grade",
            options.map_color_grade,
            "map_veil",
            options.map_veil,
            "auto_exposure",
            options.auto_exposure,
            "lighting_preset",
            options.lighting_preset,
            "map_local_exposure",
            options.map_local_exposure,
            "map_atmospheric_fog",
            options.map_atmospheric_fog,
            "map_atmospheric_fog_state",
            options.map_atmospheric_fog_state,
            "map_water_coverage",
            options.map_water_coverage,
            "map_water_reflection",
            options.map_water_reflection,
            "effect_distortion_vectors",
            options.effect_distortion_vectors,
            "map_water_hg_phase",
            options.map_water_hg_phase,
            "map_water_waves",
            options.map_water_waves,
            "map_water_height_normals",
            options.map_water_height_normals,
            "map_water_vertex_foam",
            options.map_water_vertex_foam,
            "map_water_local_foam",
            options.map_water_local_foam,
            "map_water_local_foam_detail",
            options.map_water_local_foam_detail,
            "map_water_thin_film",
            options.map_water_thin_film,
            "map_water_direct_lighting",
            options.map_water_direct_lighting,
            "map_water_static_sun_shadow",
            options.map_water_static_sun_shadow,
            "shadow_sample_phase",
            options.shadow_sample_phase,
            "shadow_dither",
            options.shadow_dither,
            "spot_shadow_lights",
            options.spot_shadow_lights,
            "screen_occlusion",
            options.screen_occlusion,
            "sun_cascades",
            options.sun_cascades,
            "sun_contact_shadows",
            options.sun_contact_shadows,
            "map_water_moment_sun_shadow",
            options.map_water_moment_sun_shadow,
            "map_water_moment_sun_edge",
            options.map_water_moment_sun_edge,
            "map_water_moment_sun_blend",
            options.map_water_moment_sun_blend,
            "map_water_moment_sun_tile_filter",
            options.map_water_moment_sun_tile_filter,
            "map_water_moment_sun_history_frames",
            options.map_water_moment_sun_history_frames,
            "temporal_frames",
            options.temporal_frames,
            "bf_history_step_seconds",
            options.bf_history_step_seconds,
            "bf_temporal_motion_divisor",
            options.bf_temporal_motion_divisor,
            "bf_motion_shutter",
            options.bf_motion_shutter,
            "bf_circular_dof",
            options.bf_circular_dof,
            "map_water_moving_normals",
            options.map_water_moving_normals,
            "map_water_wave_time",
            options.map_water_wave_time,
            "map_cloud_shape",
            options.map_cloud_shape,
            "map_cloud_directional_scattering",
            options.map_cloud_directional_scattering,
            "map_directional_lighting",
            options.map_directional_lighting,
            "map_spot_lighting",
            options.map_spot_lighting,
            "map_baked_lighting",
            options.map_baked_lighting,
            "map_reflection_probes",
            options.map_reflection_probes,
            "map_sky_irradiance",
            options.map_sky_irradiance,
            "map_sky_irradiance_fallback_transition",
            options.map_sky_irradiance_fallback_transition,
            "map_sky_irradiance_blocks",
            options.map_sky_irradiance_blocks,
            "map_effects",
            options.map_effects,
            "effect_detail",
            options.effect_detail,
            "effect_quality",
            options.effect_quality,
            "effect_time_seconds",
            options.effect_time_seconds,
            "effect_stop_seconds",
            options.effect_stop_seconds,
            "effect_component",
            options.effect_component,
            "map_baked_volumes",
            options.map_baked_volumes,
            "map_surface_lightmap",
            options.map_surface_lightmap,
            "map_static_decals",
            options.map_static_decals,
            "map_surface_weather",
            options.map_surface_weather,
            "map_surface_puddles",
            options.map_surface_puddles,
            "map_nearest_puddle_projection",
            options.map_nearest_puddle_projection,
            "map_nearest_wetness_projection",
            options.map_nearest_wetness_projection,
            "map_nearest_rain_projection",
            options.map_nearest_rain_projection,
            "map_classified_weather",
            options.map_classified_weather,
            "map_classified_weather_secondary_projection",
            options.map_classified_weather_secondary_projection,
            "map_classified_weather_sparse",
            options.map_classified_weather_sparse,
            "map_classified_weather_pixel_occlusion",
            options.map_classified_weather_pixel_occlusion,
            "map_global_wind",
            options.map_global_wind,
            "map_weather_row",
            options.map_weather_row,
            "map_weather_phase",
            options.map_weather_phase,
            "map_weather_time",
            options.map_weather_time};
        std::string text;
        glz::error_ctx error;
        if (options.width) {
            error = glz::write<serialization::JsonWriteOptions{}>(
                glz::merge{base, glz::obj{"width", options.width, "height", options.height}}, text);
        } else {
            error =
                glz::write<serialization::JsonWriteOptions{}>(glz::merge{base, glz::obj{"edge", options.edge}}, text);
        }
        if (error) {
            failure = invalid(glz::format_error(error, text));
            return false;
        }
        output = std::move(text);
        return true;
    }
} // namespace qcodex::preview
