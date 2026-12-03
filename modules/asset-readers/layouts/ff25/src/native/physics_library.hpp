#pragma once

#include "fastfile/zone/zone.hpp"
#include <qcodex/asset/data.hpp>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 从已定位的 FF25 库载荷读取 TAG0 文件声明和 DATA 成员。
    /// @param[in] root_type 当前原生 ID 对应的根 TYPE 名称；与文件自身声明交叉核对。
    /// @param[in] origin 载荷起点的源坐标，可缺省。
    /// @param[out] output 成功发布的只读投影拥有原字节。已定位但未解释的范围随投影保留。
    bool physics_library_payload(fastfile::ByteSpan bytes,
        std::string_view root_type,
        std::optional<asset::DataPosition> origin,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
}
