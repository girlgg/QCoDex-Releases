#include <qcodex/forward/irradiance.hpp>
#include <qcodex/forward/reference.hpp>
#include "workbench.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace qcodex::pipeline {
    using namespace render;
    namespace {
        class WorkbenchView final : public PreparedView {
            std::shared_ptr<const SceneGeometry> scene_geometry;
            MaterialDisplay display;
            Technique technique;
            bool has_environment;
            std::string lights_buffer, exposure_buffer;
            std::array<float, 3> prepared_surface_weather;
            std::uint64_t frame_ordinal = 0;
            std::optional<std::uint32_t> seed;
            std::optional<Point3> pending_eye;
            IrradianceView irradiance;
            std::string map_regional_rain_buffer;
            std::vector<std::byte> map_regional_rain_upload;
            /// @brief 该视图含跨帧更新的原水面日光矩纹理。
            bool has_water_sun_history = false;
            SceneFrame history_frame;
            std::array<SceneLight, max_scene_lights> history_lights{};
            std::vector<Matrix> history_joints;
            std::vector<MeshViewState> history_states;
            bool history_valid = false;
            std::optional<VisibilityView> history_visibility;
            SurfaceMode history_mode = SurfaceMode::lit;
            std::uint32_t history_display_flags = 0;
            std::optional<Point3> water_sun_history_eye;

        public:
            WorkbenchView(std::shared_ptr<const SceneGeometry> geometry,
                const render::ViewConfiguration &frame,
                const std::string &prefix,
                std::vector<std::string> &inputs)
                : scene_geometry(std::move(geometry)), display(frame.material_display), technique(frame.technique),
                  has_environment(bool(frame.environment)),
                  prepared_surface_weather{
                      frame.values.map_weather[0], frame.values.map_weather[1], frame.values.map_time[1]} {
                has_water_sun_history = frame.map_water_moment_sun_history && frame.water_moment_sun_shadow_reference();
                lights_buffer = prefix + "/lights";
                if (frame.map_regional_rain_capacity != 0) {
                    map_regional_rain_buffer = render::map_regional_rain_resource(prefix);
                    map_regional_rain_upload.resize(frame.map_regional_rain_capacity * sizeof(MapRegionalRainVolume));
                }
                exposure_buffer = prefix + "/exposure";
                irradiance.prepare(frame, prefix, inputs);
                for (const auto *resource : {&lights_buffer, &exposure_buffer, &map_regional_rain_buffer}) {
                    if (!resource->empty()) {
                        inputs.push_back(*resource);
                    }
                }
            }
            FrameSnapshot select(const FrameSnapshot &snapshot) override {
                auto execution_snapshot = snapshot;
                if (display == pipeline::MaterialDisplay::native && technique == render::Technique::forward &&
                    snapshot.mode == render::SurfaceMode::lit) {
                    execution_snapshot.map_cloud_directional_gain =
                        scene_geometry->cloud_directional_gain(snapshot.eye, snapshot.inverse);
                }
                if (display != pipeline::MaterialDisplay::native) {
                    if (execution_snapshot.denoise) {
                        execution_snapshot.denoise->enabled = false;
                    }
                    if (display == pipeline::MaterialDisplay::wire && technique != render::Technique::path_tracing) {
                        execution_snapshot.mode = render::SurfaceMode::wire;
                    } else {
                        execution_snapshot.mode = render::SurfaceMode::lit;
                    }
                    execution_snapshot.display_flags &= ~render::display_facing;
                }

                return execution_snapshot;
            }
            void reset_history(std::uint32_t value) override {
                seed = value;
                history_valid = false;
            }
            bool write(PassRenderer &execution,
                SceneFrame &frame,
                const FrameSnapshot &snapshot,
                const VisibilityView &visibility_view_value,
                std::span<const MeshViewState> states,
                std::span<const Matrix> joints,
                std::uint32_t display_flags,
                bool &reset,
                diagnostics::Failure &operation_failure) override {
                const auto &lighting = snapshot.lighting;
                const auto &eye = snapshot.eye;
                const auto mode = snapshot.mode;
                if (seed) {
                    frame.light_count[3] = *seed;
                }
                if (!write_reference_frame(execution,
                        frame,
                        snapshot,
                        *scene_geometry,
                        technique,
                        has_environment,
                        frame_ordinal,
                        lights_buffer,
                        exposure_buffer,
                        operation_failure)) {
                    return false;
                }
                const auto map_weather = snapshot.map_surface_weather.value_or(prepared_surface_weather);
                if (technique == Technique::forward) {
                    frame.map_weather[0] = map_weather[0];
                    frame.map_weather[1] = map_weather[1];
                    frame.map_time[1] = map_weather[2];
                }
                if (!irradiance.write(
                        execution, frame, snapshot, visibility_view_value, observations, operation_failure)) {
                    return false;
                }
                if (!map_regional_rain_buffer.empty() && snapshot.map_regional_rain) {
                    const auto source = std::as_bytes(*snapshot.map_regional_rain);
                    auto &upload = map_regional_rain_upload;
                    if (source.size() > upload.size()) {
                        operation_failure = {
                            "invalid_render_input", "Regional rain input exceeds the prepared view capacity"};
                        return false;
                    }
                    const auto tail = std::copy(source.begin(), source.end(), upload.begin());
                    std::fill(tail, upload.end(), std::byte{});
                    if (!execution.write_buffer(map_regional_rain_buffer, upload, operation_failure)) {
                        return false;
                    }
                }
                if (technique == Technique::path_tracing) {
                    auto identity = frame;
                    identity.viewport[2] = 0;
                    // 屏幕处理的录制相位不改变路径追踪的线性辐射度历史身份。
                    identity.frame_sequence = {};
                    // 曝光只参与显示合成，不属于原始线性辐射度历史的身份。
                    identity.camera_exposure[3] = 0;
                    const auto equal_bytes = [](const auto &a, const auto &b) {
                        return std::ranges::equal(std::as_bytes(std::span(&a, 1)), std::as_bytes(std::span(&b, 1)));
                    };
                    if (!history_valid || history_mode != mode || history_display_flags != display_flags ||
                        history_visibility != visibility_view_value || !equal_bytes(identity, history_frame) ||
                        !equal_bytes(lighting.lights, history_lights) || !std::ranges::equal(joints, history_joints) ||
                        !std::ranges::equal(states, history_states)) {
                        reset = true;
                        history_frame = identity;
                        history_lights = lighting.lights;
                        history_joints.assign(joints.begin(), joints.end());
                        history_states.assign(states.begin(), states.end());
                        history_valid = true;
                        history_mode = mode;
                        history_display_flags = display_flags;
                        history_visibility = visibility_view_value;
                    }
                }

                if (has_water_sun_history) {
                    pending_eye = eye;
                    const auto remaining = water_sun_history_eye != eye ? 4u : committed_water_updates;
                    water_updates_remaining = remaining ? remaining - 1 : 0;
                }
                return true;
            }
            void submitted() override {
                ++frame_ordinal;
                water_sun_history_eye = pending_eye;
                committed_water_updates = water_updates_remaining;
            }

        private:
            std::uint32_t committed_water_updates = 0;
        };
    } // namespace

    std::unique_ptr<PreparedView> prepare_workbench_view(std::shared_ptr<const SceneGeometry> geometry,
        const render::ViewConfiguration &frame,
        const std::string &prefix,
        std::vector<std::string> &inputs) {
        return std::make_unique<WorkbenchView>(std::move(geometry), frame, prefix, inputs);
    }
}
