#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "bytes.hpp"
#include <string>
namespace qcodex::asset_readers::ff24::native {
    /** @brief 解码不含物理NUL的FF24脚本字符串；仅成功时发布UTF-8文本。
     * @note 输入保持只读；helper、inline与缓存标记分别使用本格式明确的长度和返回偏移。
     */
    bool decode_scriptstring(ByteSpan, std::string &, diagnostics::Failure &);
}
