#pragma once
#include <string>
#include <system_error>

namespace qcodex::io {
    /**
     * @brief 生成 error_code 的可读消息，保留类别、数值及该类别的解释。
     * @note 返回 UTF-8；Win32 使用宽字符消息，其他类别保留有效 UTF-8，否则按本机 ACP 转换类别消息。
     */
    std::string error_message(const std::error_code &error);
}
