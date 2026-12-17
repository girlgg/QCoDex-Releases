#pragma once
#include "fastfile/package.hpp"
#include "streams.hpp"
#include <qcodex/asset/model.hpp>

namespace qcodex::asset {
    struct SceneTerrainHeightSource;
}

namespace qcodex::asset_readers::ff25::native {
    struct FeatureLayouts;
    /// @brief 已核验 VHM 高度页的原上传布局，包括行间和末尾的填充。
    struct WorldHeightPageLayout {
        std::uint16_t width = 0, height = 0;
        std::uint32_t row_bytes = 0, upload_bytes = 0;
    };

    /// @brief 借用已验证的 R16 高度页，行步长以字节计。UV 使用完整高度域，包含上界。
    struct WorldHeightSampler {
        fastfile::ByteSpan bytes;
        std::uint32_t width, height, pitch;
        float domain_width, height_bias, height_scale;
        /// @brief 采样文件高度与中心差分法线，细页需指定首次出现的树层级。
        bool sample(float u,
            float v,
            std::uint32_t selected_level,
            float &elevation,
            asset::Vec3 &normal,
            diagnostics::Failure &failure) const;
    };

    /// @brief 读取 VHM 原 R16_UNORM 资源声明，核验尺寸、步长与字节数。
    bool read_world_height_page_layout(const FeatureLayouts &layouts,
        fastfile::ByteSpan metadata,
        std::uint32_t resource_flags,
        WorldHeightPageLayout &,
        diagnostics::Failure &);

    /// @brief 沿原配置和槽顺序读取 VHM 页表与实际本地高度输入。
    /// @note 同一物理页只冻结一次。流读取必须沿本次来源租约。
    bool read_world_height_source(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const asset::AssetRef &,
        const StreamReader &,
        asset::SceneTerrainHeightSource &,
        diagnostics::Failure &,
        std::stop_token);
}
