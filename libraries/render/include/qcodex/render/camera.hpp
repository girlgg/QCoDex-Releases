#pragma once
#include <qcodex/render/scene_data.hpp>
#include <optional>
namespace qcodex::render {
    /** @brief 观察镜头的近裁面与垂直视场，单位分别为米和度。 */
    struct CameraLens {
        float near_meters = .01f;
        float vertical_fov_degrees = 45.f;
    };
    /** @brief 已换算到显示空间的有限裁剪平面，Reversed-Z 为近 1、远 0。 */
    struct CameraClipping {
        float near_plane = 0, far_plane = 0;
    };
    /** @brief 按来源单位、显示缩放和场景包围球求裁剪面；未知尺度或非法镜头不产生结果。
     * @param[in] display_units_per_meter 来源每米单位数乘以显示缩放，必须有限且为正。
     * @param[in] radius 显示空间场景包围球半径；远裁面随相机位置覆盖整个球。
     */
    std::optional<CameraClipping> camera_clipping(CameraLens,
        float display_units_per_meter,
        const std::array<float, 3> &eye,
        const std::array<float, 3> &center,
        float radius);
    /** @brief 构造 Vulkan 0..1 的有限 Reversed-Z 透视投影；非法参数返回零矩阵。 */
    Matrix preview_projection(float aspect, CameraClipping, float vertical_fov_degrees = 45.f);
    /** @brief 求指定垂直视场的包围球适配距离。 */
    float camera_frame_distance(float aspect, float radius, float near_plane, float vertical_fov_degrees = 45.f);
    Matrix multiply(const Matrix &, const Matrix &);
    /**
     * @brief 计算矩阵逆；奇异或不可用时返回空值。
     */
    std::optional<Matrix> inverse(const Matrix &);
    Matrix look_at(const std::array<float, 3> &eye, const std::array<float, 3> &center, const std::array<float, 3> &up);
    std::array<float, 3> transform_point(const Matrix &, const std::array<float, 3> &);
}
