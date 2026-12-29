#pragma once
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting::detail::map_package {
    /// @brief 静态贴花分块，最多 8×8 个投影共享一个材质。
    struct DecalAtlas {
        static constexpr unsigned edge = 1024;
        unsigned slot = 0;
        std::vector<std::uint8_t> color, mask;
    };
    /// @brief 来源投影与图集单元的对应关系，负数表示无颜色或无接收面。
    struct Projection {
        unsigned partition, record;
        std::string material;
        std::array<std::array<float, 4>, 3> rows;
        std::array<asset::Vec3, 2> surface_uv, mask_uv;
        asset::Vec3 mask_range, edge_fade, facing;
        float opacity;
        int atlas = -1, cell = -1;
    };
    /// @brief 从已解析的地图来源生成裁剪后的贴花几何，不采样预览颜色。
    bool project_decals(asset::SceneGeometry &,
        std::vector<DecalAtlas> &,
        std::vector<Projection> &,
        diagnostics::Failure &,
        std::stop_token);
}
