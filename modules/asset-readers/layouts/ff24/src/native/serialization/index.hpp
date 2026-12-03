#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "../fastfile.hpp"
#include <functional>
namespace qcodex::asset_readers::ff24::native::serialization {
    /** @brief 注册后核验的原始键、真实 BODY 定位及遍历中可取得的名称。 */
    struct Asset {
        std::optional<std::uint64_t> key;
        std::optional<std::size_t> origin;
        bool walked = false;
        std::optional<std::string> direct_name;
    };
    struct Diagnostic {
        std::string code;
        localization::Text message;
        std::size_t ordinal = 0, consumed = 0;
    };
    /** @brief 不含内容载荷和解析状态的紧凑目录；失败位置不提升为完整索引。 */
    struct Index {
        std::vector<Asset> assets;
        std::size_t consumed = 0;
        std::optional<Diagnostic> diagnostic;
        std::vector<std::string> strings;
        bool names_complete = false;
        std::optional<diagnostics::Failure> name_diagnostic;
        /// @brief 私有遍历释放前的工作集估计，不含共享压缩块窗及补丁正文。
        std::uint64_t workspace_bytes = 0;
    };
    /** @brief 按现有原生布局遍历必要控制字段，原始数组按已证范围推进并保留前序引用状态。 */
    bool index(Reader &,
        const Directory &,
        Index &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const std::function<void(std::size_t, std::size_t)> &progress = {});
} // namespace qcodex::asset_readers::ff24::native::serialization
