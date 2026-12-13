#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>

namespace qcodex::asset_readers::ff25::native {
    namespace fastfile {
        class PackageGraph;
        namespace zone {
            struct View;
        }
    }

    using MaterialLayout = iw_fastfile::RecordLayout;
    inline constexpr std::string_view material_children[] = {
        "technique", "table_28", "images", "table_38", "values", "record_48", "movie"};
    enum class MaterialChild {
        technique,
        textures,
        images,
        constants,
        values,
        state,
        movie
    };

    /// @brief 材质的两个物理头及其共用的已核验本地记录。
    struct MaterialLayouts {
        /// @brief 已从加载函数核验常规根的来源构建，不再尝试紧凑根。
        std::uint32_t root_changelist = 0;
        MaterialLayout root, compact, binding, image, value, state;
        std::uint64_t decal_discriminator = 0;
        std::uint32_t state_stream = 0;
        std::uint8_t movie_pool_mask = 0;

        /// @brief 使用原生读取核验的根长度选择布局，未知长度返回空。
        const MaterialLayout *for_size(std::size_t size) const {
            if (size == root.size) {
                return &root;
            }
            if (size == compact.size) {
                return &compact;
            }
            return nullptr;
        }
    };

    /// @brief 根据资产视图的实际来源借用布局，寿命由 PackageGraph 固定。
    bool material_layouts(
        const fastfile::PackageGraph &, fastfile::zone::View, const MaterialLayouts *&, diagnostics::Failure &);
}
