#pragma once
#include "serialization/content.hpp"
#include <array>
#include <stop_token>

namespace qcodex::asset_readers::ff24::native {
    /** @brief kind116 原序子项；保留完整原键、Memory 坐标与尚未赋义的原始 24B 行。 */
    struct BlendSpaceChild {
        Bytes row;
        std::uint32_t kind = 7;
        std::uint64_t key = 0;
        std::optional<std::size_t> header;
        std::int32_t alias_selector = 0;
        std::array<float, 2> coordinate{};
    };
    /** @brief 读取后的 BlendSpace2D 源值；索引为原始 u32，不排序、不去重，也不递归执行子树。 */
    struct BlendSpace {
        Bytes header;
        /// @brief 资产原始范围；保留原始IEEE分量，不执行运行时PostParse。
        std::array<float, 4> ranges{};
        std::array<std::uint32_t, 4> scriptstrings{};
        std::vector<BlendSpaceChild> children;
        std::vector<std::uint32_t> triangle_indices;
        bool one_dimensional = false;
        bool recursive = false;
    };
    /** @brief 读取 96B 头、原序 24B 子项及 u32 三角索引，核验已声明 typed 引用。 */
    bool read_blend_space(
        const serialization::Memory &, std::size_t header, BlendSpace &, diagnostics::Failure &, std::stop_token);
}
