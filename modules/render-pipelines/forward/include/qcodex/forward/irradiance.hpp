#pragma once
#include <qcodex/forward/scene_techniques.hpp>
namespace qcodex::pipeline {
    /// @brief 按当前场景光照状态选择天空和反射资源，保留显式回放输入。
    void prepare_scene_irradiance(render::ViewConfiguration &frame, const SceneGeometry &geometry);

    /// @brief 当前视图独占的探针选择和天空回退上传。纹理由前向场景资源持有。
    class IrradianceView {
        std::shared_ptr<const render::MapReflectionLighting> map_reflection_lighting;
        std::string map_reflection_buffer;
        std::shared_ptr<const render::MapSkyIrradiance> map_sky_irradiance;
        /// @brief 有已冻结视区选择时，每个 frame slot 的可写常量 buffer。
        std::string map_sky_irradiance_parameters;

    public:
        void prepare(
            const render::ViewConfiguration &frame, const std::string &prefix, std::vector<std::string> &inputs);
        bool write(render::PassRenderer &execution,
            render::SceneFrame &frame,
            const render::FrameSnapshot &snapshot,
            const render::VisibilityView &visibility_view_value,
            ViewObservations &observations,
            diagnostics::Failure &operation_failure) const;
    };
}
