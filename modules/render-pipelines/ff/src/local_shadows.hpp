#pragma once
#include "frame.hpp"
#include "light_grid.hpp"

namespace qcodex::pipeline::ff {
    /// @brief 视图私有的局部阴影。来源下标跨帧固定，灯序和深度页只在当前帧有效。
    class LocalShadows {
    public:
        /// @brief 只有来源提供投影参数且未显式指定锥灯时，才建立自动路径。
        static bool enabled(const SceneDraft &);
        /// @brief 冻结来源空间候选和绘制资源，不依赖当前机位。
        bool prepare(ModelDraws &, diagnostics::Failure &);
        /// @brief 按当前灯序生成物理页和投影实例，写入当前帧槽。
        bool write(render::PassRenderer &,
            const SceneGeometry &,
            const render::SceneFrame &,
            const render::VisibilityView &,
            const LightGrid &,
            ViewObservations &,
            diagnostics::Failure &) const;

    private:
        /// @brief 与 local_projection.hlsl 对齐。深度参数满足 z/w = a + b/w。
        struct Projection {
            render::Matrix clip{};
            float bias = 0, search = 0, normal = 0, width = 0;
            float a = 0, b = 0;
            unsigned page = 0, wide = 0;
            std::array<float, 4> segment{}, origin{}, center{};
        };
        struct Pair {
            unsigned light, placement;
        };
        struct Batch {
            std::string buffer;
            std::size_t mesh;
            std::vector<Pair> pairs;
        };
        static Projection project(const SceneGeometry &, std::size_t);
        std::string params;
        std::vector<Projection> projections;
        std::vector<Batch> batches;
    };
}
