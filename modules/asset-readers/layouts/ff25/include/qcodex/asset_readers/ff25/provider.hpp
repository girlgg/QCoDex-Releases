#pragma once

#include <qcodex/source/provider.hpp>
#include <qcodex/source/context.hpp>
#include <map>
#include <memory>

namespace qcodex::asset_readers::ff25 {
    struct ModelLayouts;
    /// @brief 已绑定到物理资产根的 FF25 布局，键使用来源的规范路径。
    using SourceLayouts = std::map<std::string, std::shared_ptr<const ModelLayouts>, std::less<>>;

    /**
     * @brief 创建此布局的资源格式探测器，不依赖游戏进程。
     */
    [[nodiscard]] std::unique_ptr<source::IFormatAdapter> create_format_adapter(
        std::shared_ptr<const ModelLayouts> layouts = {}, SourceLayouts sources = {});
    /**
     * @brief 创建此布局的容器格式探测器，保留实际资源识别依据。
     */
    [[nodiscard]] std::unique_ptr<source::IFormatAdapter> create_container_format_adapter(
        std::shared_ptr<const ModelLayouts> layouts = {}, SourceLayouts sources = {});

} // namespace qcodex::asset_readers::ff25
