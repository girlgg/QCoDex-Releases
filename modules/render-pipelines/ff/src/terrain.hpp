#pragma once
#include "frame.hpp"

namespace qcodex::pipeline::ff {
    /// @brief 将等高页垂直排列以适配 Vulkan 数组层数。地址低 16 位为层，高 16 位为页顶行。
    inline unsigned terrain_page_rows(unsigned count) {
        return count ? 1 + (count - 1) / 2048 : 1;
    }
    inline unsigned terrain_page_address(unsigned page, unsigned rows) {
        return page / rows | ((page % rows) * 260u << 16);
    }

    /// @brief 单视图持有固定地形来源和各投影视图的上传名。选块在相机空间完成，裁剪按实际矩阵独立执行。
    class Terrain {
    public:
        bool prepare(ModelDraws &, std::string shader, diagnostics::Failure &, std::stop_token);
        void shadow(ModelDraws &, const std::string &map, unsigned size, bool clear, const render::Matrix *spot);
        /// @brief 追加相机预通道或主色。仅在需要就地解析多样本颜色时指定 resolve 目标。
        void camera(ModelDraws &, bool depth, const std::string &resolve = {});
        /// @brief 基于视点离地高度拟合局部阴影接收区，返回来源空间范围。
        std::optional<render::SpatialBounds> receivers(const render::VisibilityView &) const;
        bool write(render::PassRenderer &,
            const render::VisibilityView &,
            const render::SceneFrame &,
            const render::FrameSnapshot &,
            std::span<const render::Matrix> sun,
            ViewObservations &,
            diagnostics::Failure &) const;
        bool active() const {
            return bool(source);
        }

    private:
        /// @brief 按冻结的图层、颜色索引页和图像参数建立当前地图独占的材质资源。
        bool prepare_surface(ModelDraws &, std::span<const unsigned>, diagnostics::Failure &, std::stop_token);
        bool has_surface = false;
        float elevation(const render::VisibilityView &) const;
        struct Projection {
            std::string name;
            std::optional<render::Matrix> spot;
        };
        render::PassGraphics draw(ModelDraws &, const std::string &name, bool allocate);
        std::shared_ptr<const asset::SceneTerrainTextureBindings> source;
        std::shared_ptr<const std::string> program;
        std::string prefix;
        /// @brief L0 目录与部分覆盖掩码，帧内用于排除确定为空的子块。
        std::vector<unsigned> coverage;
        std::vector<Projection> shadows;
        unsigned side = 0, depth_limit = 0, pages = 0;
        std::vector<unsigned> page_ids;
    };
}
