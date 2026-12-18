#pragma once
#include <qcodex/render/scene_data.hpp>
#include <qcodex/pipeline/scene_plan.hpp>

namespace qcodex::pipeline::ff {
    /// @brief 视图私有的局部灯候选。空间不足时整帧使用逐灯路径。
    struct LightGrid {
        std::vector<std::uint32_t> words;
        /// @brief 以像素尺寸与灯数选择分块缓冲大小，返回零表示不分块。
        static std::size_t capacity(std::uint32_t width, std::uint32_t height, const SceneGeometry &scene);
        /// @brief 生成与 PS 共用的前向距离、深度区间和每个 16×16 区块的位集。
        void update(const render::SceneFrame &frame,
            const SceneGeometry &scene,
            const render::Matrix &clip,
            ViewObservations &observations);

    private:
        // 同一个视图计划内灯表、显示基准和尺寸固定。每帧仍将结果写入对应帧槽。
        render::Matrix previous_projection{}, previous_clip{};
        std::array<float, 3> previous_eye{};
    };
}
