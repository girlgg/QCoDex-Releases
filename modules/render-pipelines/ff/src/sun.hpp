#pragma once
#include "terrain.hpp"

namespace qcodex::pipeline::ff {
    /// @brief 单视图的方向光投影。只保留拟合范围，几何和关节仍由场景持有。
    class SunProjection {
    public:
        /// @brief 从普通模型和接收体的来源空间边界建立参考范围。
        SunProjection(const SceneGeometry &, const SceneView &);
        /// @brief 更新本帧矩阵和选中灯，空光或无效范围上传禁用值。
        bool write(render::PassRenderer &,
            std::span<const std::string>,
            const render::SceneFrame &,
            const render::FrameSnapshot &,
            std::span<const render::Matrix>,
            const std::optional<render::SpatialBounds> &,
            std::vector<render::Matrix> &,
            diagnostics::Failure &) const;

    private:
        std::optional<render::SpatialBounds> bounds;
        std::uint32_t sample_phase;
        bool dither;
    };

    /// @brief 仅已绑定透射采样功能的材质写入独立光学厚度附件。
    bool transmits(const materials::MaterialProgram &program);
    bool has_transmission(const SceneDraft &draft);

    /// @brief 相机可见性与未配对主色共同读取各级投影，零级包含整个场景。
    void bind_sun_depth(render::PassGraphics &, const std::string &prefix, std::uint32_t levels, bool transmission);

    /// @brief 从真实几何区间建立独立于相机可见性的单样本深度遍。
    bool append_sun(ModelDraws &, Terrain &, std::vector<render::Matrix> &spot_clips, diagnostics::Failure &);
}
