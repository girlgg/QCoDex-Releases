#pragma once
#include "fastfile/package.hpp"
#include "streams.hpp"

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
