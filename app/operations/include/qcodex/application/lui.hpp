#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/lui/session.hpp>
#include <qcodex/names/service.hpp>
#include <map>

namespace qcodex::application {
    /** @brief LuaFile 加载请求。资产 ID 与原始 require 参数二选一，按当前安装定位。 */
    struct LuaRequest {
        std::string asset_id, module;
        /// @brief 来自目录选择时固定完整引用，模块名不能重定向到另一资产。
        std::optional<asset::AssetRef> expected;
    };

    /// @brief 执行结果。仅成功时交付会话，失败时保留调用链与诊断。名称添加独立报告。
    struct LuaExecution {
        std::unique_ptr<lui::Session> session;
        lui::ExecutionReport diagnostics;
        lui::TextResources text;
        names::Addition names;
        /// @brief Lua 构造时冻结的目录引用修订，后续准备图片前复核。
        std::string revision;
    };

    /// @brief 同一原生键只读一次。隐藏项仅解析引用，找不到素材时保留局部诊断。
    struct LuiImage {
        std::optional<asset::AssetRef> ref;
        std::shared_ptr<const asset::SourceImage> source;
        diagnostics::Failure failure;
    };
    using LuiImages = std::map<std::uint64_t, LuiImage>;

    /// @brief 按已构造的不可变控件树准备当前安装内的图像，不修改 Lua 会话。
    bool read_lui_images(const catalog::Service &,
        const source::SourceContext &,
        const LuaExecution &,
        const lui::WidgetTree &tree,
        LuiImages &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 发布画布前同时复核目录、脚本与实际图像输入。
    bool verify_lui_images(const catalog::Service &,
        const source::SourceContext &,
        const LuaExecution &,
        const LuiImages &,
        diagnostics::Failure &,
        std::stop_token);

    /// @brief 执行模块初始化及可选控件构造。复核目录和全部租约后提交真实依赖名称，词库失败不撤销执行结果。
    bool execute_lua(const catalog::Service &,
        const std::shared_ptr<cache::ICache> &,
        const names::DictionaryService &,
        const source::SourceContext &,
        const LuaRequest &,
        lui::PreviewInputs inputs,
        LuaExecution &,
        diagnostics::Failure &,
        std::stop_token);

    /** @brief 仅加载函数。重新核对目标与来源后才交付拥有函数和租约的会话，不执行脚本或写入名称。 */
    bool load_lua(const catalog::Service &,
        const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const LuaRequest &,
        std::unique_ptr<lui::Session> &,
        diagnostics::Failure &,
        std::stop_token);
}
