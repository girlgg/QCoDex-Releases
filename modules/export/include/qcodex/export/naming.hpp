#pragma once
#include <cstddef>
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
    /// @brief 使用已核验的目标名和可选后缀生成事务主文件名。
    std::string primary_filename(std::string_view stem, std::string_view extension, std::string_view suffix = {});
    /// @brief 每个 LOD 独立成文件的格式在写出多级时使用的后缀。
    std::string model_lod_suffix(std::uint32_t lod, std::size_t lod_count);
} // namespace qcodex::exporting
