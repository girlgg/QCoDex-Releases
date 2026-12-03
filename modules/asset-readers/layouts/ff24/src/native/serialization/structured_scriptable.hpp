#pragma once

#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;

    /** @brief 读取scriptable普通字段及私有状态/事件。
     * @param[in,out] source 已载入184B根头、进入资产帧与流15的唯一来源状态。
     * @param[in] header 根头的逻辑来源坐标；内嵌状态和事件不重复读取固定字节。
     * @param[out] failure 字段、引用或取消诊断；失败不发布部分Memory。
     * @return 普通字段及其私有闭包读取成功时为true。
     */
    bool read_scriptable(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
