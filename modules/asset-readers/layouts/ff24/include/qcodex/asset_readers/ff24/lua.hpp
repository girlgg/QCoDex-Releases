#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/lui/session.hpp>
#include <qcodex/source/context.hpp>

namespace qcodex::asset_readers::ff24 {
    /** @brief 将原生 require 模块名转换为虚拟路径，在冻结目录中精确查找唯一的 FF24 LuaFile。 */
    bool resolve_lua_module(const catalog::IReferences &,
        std::string_view module,
        asset::AssetRef &,
        std::string &path,
        diagnostics::Failure &);
    /// @brief 在当前安装内按原生 Image 定义键精确查询，拒绝缺失与多重定义。
    bool resolve_lui_image(const catalog::IReferences &, std::uint64_t, asset::AssetRef &, diagnostics::Failure &);
    /// @brief 按可见控件的实际引用读取双语记录和 Font 字节，仅成功后提交带租约的文本资源。
    bool read_lui_text(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const catalog::IReferences &,
        const asset::AssetRef &,
        const lui::WidgetTree &,
        lui::TextResources &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 按原始资产引用取得解压后的字节码和来源租约，失败时不发布部分载荷。 */
    bool read_lua(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &,
        lui::Script &,
        diagnostics::Failure &,
        std::stop_token);
}
