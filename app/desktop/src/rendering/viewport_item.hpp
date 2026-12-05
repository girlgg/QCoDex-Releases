#include "material_scene.hpp"
#include <qcodex/preview/offline_render.hpp>
#pragma once
#include "localization/message.hpp"
#include "vulkan_bridge.hpp"
#include "material_preparation.hpp"
#include "viewport_camera.hpp"
#include "viewport_lighting.hpp"
#include <qcodex/settings/options.hpp>
#include <qcodex/render/geometry.hpp>
#include <QColor>
#include <QMatrix4x4>
#include <QPointer>
#include <QQuickItem>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <qcodex/render/environment.hpp>
#include <QtQml/qqmlregistration.h>

namespace qcodex::materials {
    struct PreparedGeometry;
}
namespace qcodex::desktop {
    struct ViewportDisplayState;
    /// @brief 单个视口实际录制的帧身份；GUI 只传递句柄，字段只在窗口渲染拥有线程读写。
    struct ViewportCaptureFrame {
        std::uint64_t frame = 0, generation = 0, view_revision = 0, image_revision = 0;
    };
    class ViewportNode;
    class GeometryPreview;
    class ViewportPreferences;
    class ViewportItem : public QQuickItem {
        Q_OBJECT
        QML_NAMED_ELEMENT(NativeViewport)
        Q_PROPERTY(QObject *graphics READ graphics WRITE set_graphics NOTIFY graphicsChanged)
        Q_PROPERTY(QColor background READ background WRITE set_background NOTIFY backgroundChanged)
        Q_PROPERTY(
            QMatrix4x4 viewProjection READ view_projection WRITE set_view_projection NOTIFY viewProjectionChanged)
        Q_PROPERTY(QVariant error READ error NOTIFY errorChanged)
        Q_PROPERTY(QObject *geometrySource READ geometry_source WRITE set_geometry_source NOTIFY geometrySourceChanged)
        Q_PROPERTY(bool materialEnabled READ material_enabled WRITE set_material_enabled NOTIFY materialChanged)
        Q_PROPERTY(bool materialPreparing READ material_preparing NOTIFY materialChanged)
        Q_PROPERTY(bool materialReady READ material_ready NOTIFY materialChanged)
        Q_PROPERTY(bool materialRendered READ material_rendered NOTIFY materialChanged)
        Q_PROPERTY(QVariant materialExecutionStatus READ material_execution_status NOTIFY materialChanged)
        Q_PROPERTY(QVariantMap loadMetrics READ load_metrics NOTIFY loadMetricsChanged)
        Q_PROPERTY(QVariantMap frameState READ frame_state)
        Q_PROPERTY(int skySampleCount READ sky_sample_count NOTIFY skySampleChanged)
        Q_PROPERTY(float skySample READ sky_sample WRITE set_sky_sample NOTIFY skySampleChanged)
        Q_PROPERTY(int mapEnvironmentStateCount READ map_environment_state_count NOTIFY mapEnvironmentStateChanged)
        Q_PROPERTY(int mapEnvironmentState READ map_environment_state WRITE set_map_environment_state NOTIFY
                mapEnvironmentStateChanged)
        Q_PROPERTY(int mapFogStateCount READ map_fog_state_count NOTIFY mapFogStateChanged)
        Q_PROPERTY(int mapFogState READ map_fog_state WRITE set_map_fog_state NOTIFY mapFogStateChanged)
        Q_PROPERTY(int mapWeatherRowCount READ map_weather_row_count NOTIFY mapWeatherSourceChanged)
        Q_PROPERTY(int mapWeatherRow READ map_weather_row WRITE set_map_weather_row NOTIFY mapWeatherChanged)
        Q_PROPERTY(bool mapRainAvailable READ map_rain_available NOTIFY mapWeatherChanged)
        Q_PROPERTY(bool mapWeatherTimeAvailable READ map_weather_time_available NOTIFY mapWeatherChanged)
        Q_PROPERTY(double mapWeatherTime READ map_weather_time WRITE set_map_weather_time NOTIFY mapWeatherTimeChanged)
        Q_PROPERTY(bool mapDirectionalLightAvailable READ map_directional_light_available NOTIFY mapLightingChanged)
        Q_PROPERTY(bool mapSpotLightsAvailable READ map_spot_lights_available NOTIFY mapLightingChanged)
        Q_PROPERTY(bool mapBakedLightingAvailable READ map_baked_lighting_available NOTIFY mapLightingChanged)
        Q_PROPERTY(bool mapLighting READ map_lighting WRITE set_map_lighting NOTIFY mapLightingChanged)
        Q_PROPERTY(double framesPerSecond READ frames_per_second NOTIFY framesPerSecondChanged)
        Q_PROPERTY(bool cameraNavigating READ camera_navigating NOTIFY cameraChanged)
        Q_PROPERTY(QVariantList navigationAxes READ navigation_axes NOTIFY viewProjectionChanged)
        Q_PROPERTY(int pathSamples READ path_samples NOTIFY pathProgressChanged)
        Q_PROPERTY(int pathSampleTarget READ path_sample_target WRITE set_path_sample_target NOTIFY pathProgressChanged)
        Q_PROPERTY(int renderTechnique READ render_technique WRITE set_render_technique NOTIFY materialChanged)
        Q_PROPERTY(QVariantMap denoiseStatus READ denoise_status NOTIFY denoiseStatusChanged)
        Q_PROPERTY(QVariantList techniqueOptions READ technique_options NOTIFY materialChanged)
        Q_PROPERTY(QString activeTechnique READ active_technique NOTIFY materialChanged)
        Q_PROPERTY(int surfaceMode READ surface_mode WRITE set_surface_mode NOTIFY viewOptionsChanged)
        Q_PROPERTY(int materialView READ material_view WRITE set_material_view NOTIFY viewOptionsChanged)
        Q_PROPERTY(int displayFlags READ display_flags WRITE set_display_flags NOTIFY viewOptionsChanged)
        Q_PROPERTY(int collisionMode READ collision_mode WRITE set_collision_mode NOTIFY collisionViewChanged)
        Q_PROPERTY(
            int collisionSelection READ collision_selection WRITE set_collision_selection NOTIFY collisionViewChanged)
        Q_PROPERTY(bool collisionDrawable READ collision_drawable NOTIFY collisionSourceChanged)
        Q_PROPERTY(bool collisionAligned READ collision_aligned NOTIFY collisionSourceChanged)
        Q_PROPERTY(QVariantList collisionRows READ collision_rows NOTIFY collisionSourceChanged)
        Q_PROPERTY(QObject *lighting READ lighting CONSTANT)
        Q_PROPERTY(QObject *preferences READ preferences WRITE set_preferences NOTIFY preferencesChanged)
        Q_PROPERTY(bool environmentPreparing READ environment_preparing NOTIFY environmentChanged)
        Q_PROPERTY(QVariant environmentName READ environment_name NOTIFY environmentChanged)
        Q_PROPERTY(QVariant environmentError READ environment_error NOTIFY environmentChanged)
        Q_PROPERTY(bool automaticLod READ automatic_lod WRITE set_automatic_lod NOTIFY viewOptionsChanged)
        Q_PROPERTY(int manualLod READ manual_lod WRITE set_manual_lod NOTIFY viewOptionsChanged)
        Q_PROPERTY(bool cameraAnimations READ camera_animations WRITE set_camera_animations NOTIFY cameraChanged)
    public:
        explicit ViewportItem(QQuickItem *parent = nullptr);
        ~ViewportItem() override;
        QObject *graphics() const {
            return bridge;
        }
        void set_graphics(QObject *value);
        QColor background() const {
            return background_color;
        }
        void set_background(const QColor &value);
        /** @brief 当前观察镜头的物理 / 显示裁剪范围和深度约定，供详情及脚本查询。 */
        Q_PROPERTY(QVariantMap cameraState READ camera_state NOTIFY cameraChanged)
        Q_PROPERTY(QVariantMap sequenceCamera READ sequence_camera WRITE set_sequence_camera NOTIFY cameraChanged)
        QVariantMap camera_state() const;
        QVariantMap sequence_camera() const;
        void set_sequence_camera(const QVariantMap &);
        QMatrix4x4 view_projection() const {
            return matrix;
        }
        void set_view_projection(const QMatrix4x4 &value);
        UiText error() const {
            return error_text;
        }
        void set_geometry(std::shared_ptr<const render::GeometrySummary> geometry);
        QObject *geometry_source() const;
        void set_geometry_source(QObject *);
        /// @brief 当前来源已可用的天空原始样本数。
        int sky_sample_count() const;
        float sky_sample() const {
            return sky_sample_value;
        }
        void set_sky_sample(float);
        /// @brief 0 随相机选普通环境，正编号重放对应原状态。
        int map_environment_state() const {
            return map_environment_state_value;
        }
        int map_environment_state_count() const;
        void set_map_environment_state(int);
        /// @brief 当前静态雾状态，0 使用地图默认设置。
        int map_fog_state() const {
            return map_fog_state_value;
        }
        int map_fog_state_count() const;
        void set_map_fog_state(int);
        std::optional<preview::SceneEnvironmentReplay> map_environment_replay() const;
        /// @brief 「共同基底」使用 -1，其余为当前来源的零基天气行。
        int map_weather_row() const {
            return map_weather_row_value;
        }
        int map_weather_row_count() const;
        void set_map_weather_row(int);
        bool map_rain_available() const;
        /// @brief 当前天气选择是否可观察局部雨滴或全局风纹的时间变化。
        bool map_weather_time_available() const;
        /// @brief 当前地图环境时间，单位秒。
        double map_weather_time() const {
            return map_weather_time_value;
        }
        void set_map_weather_time(double);
        bool map_directional_light_available() const;
        bool map_spot_lights_available() const;
        /// @brief 当前视口是否有可绑定的烘焙体或表面光照图。
        bool map_baked_lighting_available() const;
        bool map_lighting() const {
            return use_map_lighting;
        }
        void set_map_lighting(bool);
        bool material_enabled() const {
            return use_materials;
        }
        void set_material_enabled(bool);
        bool material_preparing() const {
            return is_preparing_material;
        }
        bool material_ready() const;
        /// @brief 当前来源的材质渲染器可绘制，允许带有明确失败槽；完整就绪另由 material_ready 核验。
        bool material_rendered() const;
        /** @brief 当前已渲染视图的诊断占位摘要；逐槽来源与原因保留在 frameState。 */
        QVariant material_execution_status() const;
        /** @brief 当前请求的原生或明确检查材质，独立于渲染技术。 */
        preview::MaterialDisplay requested_material_display() const;
        QVariantMap load_metrics() const;
        QVariantMap frame_state() const;
        bool verify_source(diagnostics::Failure &operation_failure) const;
        /// @brief GUI 线程冻结捕获的来源及 lease；只供 GUI 发布复核，不在渲染线程调用其中回调。
        bool freeze_capture_source(preview::RenderInput &, diagnostics::Failure &) const;
        /// @brief GUI 交给同窗捕获拥有者的只读句柄，不允许 GUI 解引用字段。
        std::shared_ptr<const ViewportCaptureFrame> capture_frame() const {
            return capture_frame_state;
        }
        bool freeze_render_input(
            std::uint32_t width, std::uint32_t height, preview::RenderInput &, diagnostics::Failure &) const;
        double frames_per_second() const {
            return measured_frame_rate;
        }
        bool camera_navigating() const;
        QVariantList navigation_axes() const;
        bool camera_animations() const {
            return use_camera_animations;
        }
        void set_camera_animations(bool);
        int path_samples() const {
            return path_sample_count;
        }
        int path_sample_target() const {
            return path_sample_goal;
        }
        void set_path_sample_target(int);
        int render_technique() const {
            return static_cast<int>(selected_technique);
        }
        void set_render_technique(int);
        QString active_technique() const;
        /// @brief 当前文档与实际设备共同允许的技术；原因沿用场景规划核验。
        QVariantList technique_options() const;
        QVariantMap denoise_status() const {
            return denoise_status_value;
        }
        render::DenoiseOptions denoise_options() const;
        int surface_mode() const {
            return static_cast<int>(selected_surface_mode);
        }
        void set_surface_mode(int);
        /// @brief 当前视口的材质输出，与离线捕获使用同一视图编号。
        int material_view() const {
            return selected_material_view;
        }
        void set_material_view(int);
        int display_flags() const {
            return static_cast<int>(active_display_flags);
        }
        void set_display_flags(int);
        Q_INVOKABLE void setDisplayEnabled(int flag, bool enabled);
        int collision_mode() const {
            return collision_mode_value;
        }
        int collision_selection() const {
            return collision_selection_value;
        }
        void set_collision_mode(int);
        void set_collision_selection(int);
        bool collision_drawable() const;
        bool collision_aligned() const;
        QVariantList collision_rows() const;
        QObject *lighting() {
            return &this->viewport_lighting;
        }
        QObject *preferences() const;
        void set_preferences(QObject *);
        Q_INVOKABLE void initializePreferences(QObject *);
        bool environment_preparing() const {
            return is_preparing_environment;
        }
        UiText environment_name() const;
        UiText environment_error() const {
            return environment_error_text;
        }
        Q_INVOKABLE void loadEnvironment(const QUrl &);
        Q_INVOKABLE void defaultEnvironment();
        bool automatic_lod() const {
            return use_automatic_lod;
        }
        int manual_lod() const {
            return selected_manual_lod;
        }
        void set_automatic_lod(bool);
        void set_manual_lod(int);
        Q_INVOKABLE QString renderOutput(const QVariantMap &);
        Q_INVOKABLE void frameCamera();
        /** @brief 将已保留姿态中的关节投影到视口逻辑像素，不读回 GPU 或修改相机。 */
        Q_INVOKABLE QVariantMap projectBone(int bone) const;
        Q_INVOKABLE void alignCamera(int axis);
        Q_INVOKABLE void cameraInput(
            const QString &operation, double x = 0, double y = 0, double z = 0, double seconds = 0);
    signals:
        void graphicsChanged();
        void backgroundChanged();
        void viewProjectionChanged();
        void errorChanged();
        void geometrySourceChanged();
        void skySampleChanged();
        void mapEnvironmentStateChanged();
        void mapFogStateChanged();
        void mapWeatherSourceChanged();
        void mapWeatherChanged();
        void mapWeatherTimeChanged();
        void mapLightingChanged();
        void materialChanged();
        void pathProgressChanged();
        void denoiseStatusChanged();
        void loadMetricsChanged();
        void framesPerSecondChanged();
        void cameraChanged();
        void viewOptionsChanged();
        void collisionViewChanged();
        void collisionSourceChanged();
        void environmentChanged();
        void preferencesChanged();

    protected:
        QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
        void geometryChange(const QRectF &next, const QRectF &previous) override;
        void mousePressEvent(QMouseEvent *) override;
        void mouseMoveEvent(QMouseEvent *) override;
        void mouseReleaseEvent(QMouseEvent *) override;
        void mouseUngrabEvent() override;
        void wheelEvent(QWheelEvent *) override;
        void keyPressEvent(QKeyEvent *) override;
        void keyReleaseEvent(QKeyEvent *) override;
        void focusOutEvent(QFocusEvent *) override;

    private:
        std::shared_ptr<ViewportCaptureFrame> capture_frame_state = std::make_shared<ViewportCaptureFrame>();
        struct Navigation;
        void stop_navigation(bool restore_cursor = true);
        void configure_camera_scene();
        void update_camera();
        void start_camera_timer();
        void advance_camera();
        void report_error(UiText error);
        void fit_model();
        void prepare_materials(VkExtent2D, std::uint32_t frame_slots);
        void cancel_materials(bool keep_previous = false);
        void mark_load_stage(const QString &);
        void publish_frame_rate(double);
        void reset_frame_rate();
        bool map_scene_active() const;
        std::shared_ptr<const render::Environment> frame_environment() const;
        void prepare_environment();
        void replace_environment(QString path);
        void save_view_preferences();
        void restore_preferences(const settings::LightingConfiguration &, const ViewportDisplayState &);
        QPointer<VulkanBridge> bridge;
        QPointer<ViewportNode> node;
        render::UploadStatistics upload_metrics;
        std::weak_ptr<const PreparedMaterialScene> upload_metrics_owner;
        QPointer<GeometryPreview> source_geometry;
        QString geometry_id;
        std::shared_ptr<const render::GeometrySummary> geometry;
        QElapsedTimer load_clock;
        QVariantMap current_load_metrics;
        double measured_frame_rate = -1;
        QTimer frame_rate_idle_timer;
        QElapsedTimer image_clock;
        QVariantMap image_metrics;
        std::uint64_t preparing_image_revision = 0, candidate_image_revision = 0, material_image_revision = 0;
        void mark_image_stage(const QString &);
        std::uint64_t load_generation = 0;
        std::uint64_t view_revision = 1, recorded_frame = 0, swapped_frame = 0;
        std::uint64_t recorded_generation = 0, recorded_view_revision = 0, recorded_image_revision = 0;
        QMatrix4x4 matrix;
        QColor background_color{QColor::fromRgbF(.05f, .1f, .2f, 1)};
        UiText error_text;
        bool use_materials = true, is_preparing_material = false;
        MaterialPreparation material_preparation;
        std::uint64_t material_candidate_ticket = 0;
        std::shared_ptr<PreparedMaterialScene> material_candidate;
        std::shared_ptr<PreparedMaterialScene> validating_candidate, validated_candidate;
        bool source_validation_failed = false;
        /// @brief 仅由 GUI 发起；输入先冻结，文件核验在 CPU 通道执行。
        void validate_material_candidate(const std::shared_ptr<PreparedMaterialScene> &, std::uint64_t ticket);
        std::shared_ptr<PreparedMaterialScene> material_renderer;
        std::shared_ptr<const preview::SceneGeometry> requested_geometry;
        std::shared_ptr<const render::CloudShape> requested_cloud_shape;
        std::shared_ptr<const render::AtmosphericFog> requested_fog;
        std::shared_ptr<const render::ProjectedWeather> requested_projected_weather;
        std::shared_ptr<const render::MapClassifiedWeather> requested_classified_weather;
        std::shared_ptr<const render::MapClassifiedWeatherRegions> requested_weather_regions;
        std::shared_ptr<const render::MapSkyIrradiance> requested_sky_irradiance;
        VkExtent2D requested_extent{};
        std::uint32_t requested_slots = 0;
        ViewportCamera camera;
        ViewportLighting viewport_lighting;
        QPointer<ViewportPreferences> viewport_preferences;
        bool restoring_preferences = false;
        QVariantMap denoise_status_value;
        QMetaObject::Connection denoise_device_connection;
        QString environment_path;
        UiText environment_error_text;
        bool is_preparing_environment = false, environment_requested = false, environment_force = false;
        std::uint64_t environment_epoch = 0;
        jobs::TaskHandle environment_task;
        std::vector<jobs::TaskHandle> environment_tasks;
        std::shared_ptr<const render::Environment> environment;

        int path_sample_count = 0, path_sample_goal = 128;
        render::Technique selected_technique = render::Technique::forward;
        render::SurfaceMode selected_surface_mode = render::SurfaceMode::lit;
        int selected_material_view = 0;
        std::uint32_t active_display_flags = 0;
        std::unique_ptr<Navigation> navigation;
        QTimer camera_timer;
        QElapsedTimer camera_clock;
        QMetaObject::Connection camera_frame_connection;
        QSet<int> movement_keys;
        QPointF drag_position;
        QPointF collision_press;
        bool collision_drag = false;
        int collision_mode_value = 0, collision_selection_value = 0;
        float sky_sample_value = 0;
        int map_weather_row_value = -1;
        int map_environment_state_value = 0;
        int map_fog_state_value = 0;
        double map_weather_time_value = 0;
        std::array<float, 4> recorded_map_weather{};
        std::optional<std::uint32_t> recorded_water_sun_history_updates;
        std::optional<std::array<float, 3>> map_surface_weather() const;
        bool use_map_lighting = true;
        /// @brief 从窗口的最新文档及视口选项复制一份可用于录制的照明值。
        render::SceneLighting frame_lighting() const;
        void collision_source_changed();
        void pick_collision(QPointF);
        bool use_camera_animations = true, camera_framed = false, use_automatic_lod = true;
        int selected_manual_lod = 0;
        friend class ViewportNode;
    };
}
