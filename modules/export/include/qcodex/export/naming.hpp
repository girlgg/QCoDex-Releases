#pragma once
#include <cstdint>
#include <qcodex/diagnostics/failure.hpp>
#include <string>
#include <string_view>

namespace qcodex::exporting {
    // {name} uses the source's last path component. A run of # pads the sequence.
    /**
     * @brief 按冻结命名模式和资产信息生成合法目标名，不修改原始键或引用。
     */
    bool output_name(std::string_view pattern,
        std::string_view source,
        std::uint64_t sequence,
        bool batch,
        std::string &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::exporting
