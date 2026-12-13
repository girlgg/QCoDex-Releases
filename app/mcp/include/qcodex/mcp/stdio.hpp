#pragma once
#include <iosfwd>
#include <stop_token>
#include <string_view>

namespace qcodex::mcp {
    /** @brief 服务 stdio 上的 MCP 工具请求，实际操作由当前桌面会话执行。 */
    int run(std::istream &input, std::ostream &output, std::string_view product_version, std::stop_token stop);
}
