#pragma once
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 小端 uint32 序列。L0 边长（块数）、裁切深度、行优先块目录。
    /// 0 为完整，1 为空，其余为相对开头的字偏移，依次指向 32 行占用和 32 行特殊区域掩码。
    /// 版本 2 在掩码后按来源层号保留每层 0x1f8 字节 AVT 参数，随后为每个投影定义的 NOG 控制字。
    inline constexpr unsigned terrain_layer_words = 0x1f8 / 4;
    inline constexpr std::string_view terrain_mask_format = "terrain-coverage";
}
