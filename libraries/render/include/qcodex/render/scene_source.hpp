#pragma once
#include <qcodex/shader/artifact.hpp>
#include <string_view>
namespace qcodex::render {
    std::string_view scene_shader_source(bool dual = false);
    /**
     * @brief 内置帧处理 HLSL 资源的明确选择，不包含来源游戏 shader 解释。
     */
    enum class FrameShader {
        depth,
        composite,
        display,
        ray_deform,
        skin_frame_deformation,
        deferred_lighting,
        path_trace,
        path_screen_trace,
        camera_composition,
        map_wind,
        map_weather_depth,
        /// @brief World 静态投影深度树的共享寻址及方向核验。
        projected_sun,
        map_water,
        map_water_sun_moments,
        map_water_depth,
        map_veil,
        map_local_exposure
    };
    std::string_view frame_shader_source(FrameShader shader);
    /// @brief 借用标准表面的场景光照组织 HLSL；在通用表面响应声明后组合，存活至进程结束。
    std::string_view surface_lighting_source();
    std::string_view path_common_source();
}
