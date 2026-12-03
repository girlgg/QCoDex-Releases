#pragma once
#include <qcodex/asset/model.hpp>
#include <qcodex/render/camera.hpp>
#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector2D>
#include <QVector3D>
#include <optional>

namespace qcodex::desktop {
    // Shared by interactive viewports and explicit preview captures.
    QMatrix4x4 preview_projection(float aspect, render::CameraClipping);
    /** @brief 保留显示坐标下的镜头位置和旋转，按来源竖直方向解释观察操作。 */
    class ViewportCamera {
    public:
        ViewportCamera();
        QVector3D position() const;
        QQuaternion orientation() const {
            return sequence_view ? sequence_view->second : camera_rotation;
        }
        /** @brief 以场景镜头覆盖显示位置与朝向，保留独立的自由观察状态。 */
        void set_sequence_view(std::optional<std::pair<QVector3D, QQuaternion>> view) {
            sequence_view = std::move(view);
        }
        bool sequence_view_active() const {
            return sequence_view.has_value();
        }
        void frame(QVector3D center, float radius, float aspect);
        /** @brief 更新镜头尺度、显示边界和来源坐标约定。坐标约定变化时按新约定保留自由镜头相对朝向。 */
        void set_scene(
            float display_units_per_meter, QVector3D center, float radius, bool animated, asset::SourceUpAxis up_axis);
        /** @brief 显式镜头参数，近裁面以米计；非法值不接受。 */
        bool set_lens(render::CameraLens);
        render::CameraLens lens() const {
            return camera_lens.value_or(animated_scene ? render::CameraLens{.001f} : render::CameraLens{});
        }
        std::optional<render::CameraClipping> clipping() const;
        void orbit(QVector2D delta);
        void pan(QVector2D delta, float height);
        void zoom(float delta);
        /** @brief 按鼠标增量旋转朝向，保持相机世界位置不变。
         *  @param[in] delta 视口逻辑像素的水平和垂直增量，不用于平移相机。
         */
        void look(QVector2D delta);
        bool fly(QVector3D direction, float seconds);
        void adjust_speed(float delta);
        void begin_navigation() {
            transition.reset();
        }
        void align(int axis, bool animate);
        bool tick();
        void finish_transition() {
            if (transition) {
                camera_rotation = transition->to;
                transition.reset();
            }
        }
        bool transitioning() const {
            return transition.has_value();
        }
        QMatrix4x4 view_projection(float aspect) const;

    private:
        QVector3D free_position() const;
        std::optional<std::pair<QVector3D, QQuaternion>> sequence_view;
        std::optional<render::CameraLens> camera_lens;
        bool animated_scene = false;
        float display_units_per_meter = 1;
        QVector3D scene_center;
        float scene_radius = 1;
        asset::SourceUpAxis source_up_axis = asset::SourceUpAxis::unspecified;
        QQuaternion source_basis;
        QQuaternion camera_rotation;
        QVector3D target;
        float extent = 1.2f, heading = 0, speed = 1.2f;
        struct Transition {
            QQuaternion from, to;
            QElapsedTimer clock;
        };
        std::optional<Transition> transition;
    };
}
