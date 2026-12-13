#pragma once

#include <qcodex/source/provider.hpp>
#include <qcodex/source/context.hpp>
#include <map>
#include <memory>

namespace qcodex::asset_readers::ff24 {
    struct RootLayouts;
    /// @brief 已绑定到物理资产根的 FF24 布局，键使用来源的规范路径。
    using SourceLayouts = std::map<std::string, std::shared_ptr<const RootLayouts>, std::less<>>;

    /**
     * @brief 创建此布局的资源格式探测器，不依赖游戏进程。
     */
    [[nodiscard]] std::unique_ptr<source::IFormatAdapter> create_format_adapter(
        std::shared_ptr<const RootLayouts> layouts = {}, SourceLayouts sources = {});

    /// @brief 从应用配置装入 FF24 默认根布局，返回可随来源绑定共享的快照。
    std::shared_ptr<const RootLayouts> load_root_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory);
    /// @brief 核验布局已成功装入，失败返回原始声明诊断。
    bool validate_root_layouts(const RootLayouts &, diagnostics::Failure &);

} // namespace qcodex::asset_readers::ff24
