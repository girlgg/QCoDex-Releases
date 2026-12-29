#pragma once
#include <qcodex/diagnostics/failure.hpp>

#include <cstdint>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>

namespace qcodex::asset_readers::ff25::native::strings {
    /** @brief 请求明确选择的字符串码域；FF版本号不代替此绑定。 */
    enum class Codec {
        r13_legacy,
        r13_a6,
        mp_46198,
        sp_46199,
        cod25_29648188
    };
    bool codec(std::string_view, Codec &operation_output, diagnostics::Failure &operation_failure);
    std::string_view codec_id(Codec);
    /// @brief 可保存在单条文本诊断中的确定性解码失败；取消、IO及规则实现缺陷不在此列。
    bool isolatable_decode_error(std::string_view code);
    /** @brief 解码不含物理终止NUL的CString，并核验UTF-8；输入与静态参数保持只读。
     * @param[out] operation_output 仅成功且未取消时发布完整明文。
     * @param[out] operation_failure 失败时返回包含码域及marker上下文的领域诊断。
     * @note 无外部运行时word时明确失败；不按UTF-8结果猜测或切换码域。
     */
    bool decode(std::span<const std::uint8_t> raw,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        Codec = Codec::r13_legacy);
} // namespace qcodex::asset_readers::ff25::native::strings
