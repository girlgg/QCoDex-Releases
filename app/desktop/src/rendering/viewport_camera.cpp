#include <qcodex/render/camera.hpp>
#include "viewport_camera.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::desktop {
    namespace {
        constexpr float fov = std::numbers::pi_v<float> / 4;
        bool finite(QVector2D v) {
            return std::isfinite(v.x()) && std::isfinite(v.y());
        }
        QQuaternion rotation(QVector3D back, QVector3D up) {
            const auto right = QVector3D::crossProduct(up, back).normalized();
            up = QVector3D::crossProduct(back, right);
            QMatrix3x3 matrix;
            for (int n = 0; n < 3; ++n) {
                matrix(n, 0) = right[n];
                matrix(n, 1) = up[n];
                matrix(n, 2) = back[n];
            }
            return QQuaternion::fromRotationMatrix(matrix).normalized();
        }
    }
    QMatrix4x4 preview_projection(float aspect, render::CameraClipping clipping) {
        const auto native = render::preview_projection(aspect, clipping);
        QMatrix4x4 result;
        std::copy(native.begin(), native.end(), result.data());
        return result;
    }
    ViewportCamera::ViewportCamera() {
        const auto back = QVector3D(1.2f, -2.f, .8f).normalized();
        camera_rotation = rotation(back, {0, 0, 1});
        heading = std::atan2(back.y(), back.x());
    }
    QVector3D ViewportCamera::position() const {
        return sequence_view ? sequence_view->first : free_position();
    }
    QVector3D ViewportCamera::free_position() const {
        return target + camera_rotation.rotatedVector({0, 0, extent / std::tan(fov / 2)});
    }
    void ViewportCamera::frame(QVector3D center, float radius, float aspect) {
        transition.reset();
        target = center;
        const auto distance =
            render::camera_frame_distance(aspect, radius, lens().near_meters * display_units_per_meter);
        extent = distance * std::tan(fov / 2);
        speed = std::max(radius, .0001f) * 1.2f;
    }
    void ViewportCamera::set_scene(
        float units, QVector3D center, float radius, bool animated, asset::SourceUpAxis up_axis) {
        if (source_up_axis != up_axis) {
            const auto basis = up_axis == asset::SourceUpAxis::positive_y
                ? QQuaternion::fromAxisAndAngle(1, 0, 0, -90.f)
                : QQuaternion();
            camera_rotation = (basis * source_basis.conjugated() * camera_rotation).normalized();
            source_basis = basis;
            source_up_axis = up_axis;
            transition.reset();
        }
        display_units_per_meter = units;
        scene_center = center;
        scene_radius = radius;
        animated_scene = animated;
    }
    bool ViewportCamera::set_lens(render::CameraLens lens) {
        if (!std::isfinite(lens.near_meters) || lens.near_meters <= 0) {
            return false;
        }
        camera_lens = lens;
        return true;
    }
    std::optional<render::CameraClipping> ViewportCamera::clipping() const {
        const auto eye = position();
        return render::camera_clipping(lens(),
            display_units_per_meter,
            {eye.x(), eye.y(), eye.z()},
            {scene_center.x(), scene_center.y(), scene_center.z()},
            scene_radius);
    }
    void ViewportCamera::orbit(QVector2D delta) {
        if (!finite(delta) || delta.isNull()) {
            return;
        }
        begin_navigation();
        const auto navigation = source_basis.conjugated() * camera_rotation;
        const auto back = navigation.rotatedVector({0, 0, 1});
        if (std::hypot(back.x(), back.y()) > .0001f) {
            heading = std::atan2(back.y(), back.x());
        } else {
            const auto right = navigation.rotatedVector({1, 0, 0});
            heading = std::atan2(-right.x(), right.y());
        }
        const auto limit = 89.5f * std::numbers::pi_v<float> / 180;
        heading -= delta.x() * .008f;
        const auto pitch = std::clamp(std::asin(std::clamp(back.z(), -1.f, 1.f)) + delta.y() * .008f, -limit, limit);
        camera_rotation = source_basis *
            rotation(
                {std::cos(pitch) * std::cos(heading), std::cos(pitch) * std::sin(heading), std::sin(pitch)}, {0, 0, 1});
    }
    void ViewportCamera::pan(QVector2D delta, float height) {
        if (!finite(delta) || height <= 0) {
            return;
        }
        begin_navigation();
        target += camera_rotation.rotatedVector({-delta.x(), delta.y(), 0}) * (2 * extent / height);
    }
    void ViewportCamera::zoom(float delta) {
        if (!std::isfinite(delta) || delta == 0) {
            return;
        }
        const auto minimum = lens().near_meters * display_units_per_meter * std::tan(fov / 2) * 2;
        const auto candidate = extent * std::exp(std::clamp(-delta * .0025f, -4.f, 4.f));
        if (std::isfinite(candidate) && std::isfinite(minimum) && minimum > 0) {
            extent = std::max(candidate, minimum);
        }
    }
    void ViewportCamera::look(QVector2D delta) {
        if (!finite(delta) || delta.isNull()) {
            return;
        }
        const auto eye = free_position();
        orbit(delta);
        target = eye - camera_rotation.rotatedVector({0, 0, extent / std::tan(fov / 2)});
    }
    bool ViewportCamera::fly(QVector3D direction, float seconds) {
        if (direction.isNull() || !std::isfinite(seconds) || seconds <= 0) {
            return false;
        }
        begin_navigation();
        auto movement = camera_rotation.rotatedVector({direction.x(), 0, -direction.y()}) +
            source_basis.rotatedVector({0, 0, direction.z()});
        target += movement.normalized() * speed * std::min(seconds, .05f);
        return true;
    }
    void ViewportCamera::adjust_speed(float delta) {
        if (std::isfinite(delta)) {
            const auto candidate = speed * std::exp(std::clamp(delta * .0025f, -4.f, 4.f));
            if (std::isfinite(candidate) && candidate > 0) {
                speed = candidate;
            }
        }
    }
    void ViewportCamera::align(int axis, bool animate) {
        if (axis < 0 || axis >= 6) {
            return;
        }
        tick();
        static const QVector3D directions[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        const auto upright = source_basis.rotatedVector({0, 0, 1});
        const auto vertical = QVector3D::dotProduct(directions[axis], upright);
        const auto up =
            std::abs(vertical) > .5f ? source_basis.rotatedVector({0, std::copysign(1.f, vertical), 0}) : upright;
        const auto to = rotation(directions[axis], up);
        if (!animate) {
            transition.reset();
            camera_rotation = to;
            return;
        }
        transition = Transition{camera_rotation, to, {}};
        transition->clock.start();
    }
    bool ViewportCamera::tick() {
        if (!transition) {
            return false;
        }
        const auto phase = std::clamp(float(transition->clock.nsecsElapsed() / 1e9) / .25f, 0.f, 1.f);
        if (phase >= 1) {
            camera_rotation = transition->to;
            transition.reset();
        } else {
            camera_rotation =
                QQuaternion::slerp(transition->from, transition->to, phase * phase * (3 - 2 * phase)).normalized();
        }
        return true;
    }
    QMatrix4x4 ViewportCamera::view_projection(float aspect) const {
        QMatrix4x4 world;
        world.translate(position());
        world.rotate(orientation());
        const auto planes = clipping();
        return qcodex::desktop::preview_projection(aspect, planes.value_or(render::CameraClipping{})) *
            world.inverted();
    }
}
