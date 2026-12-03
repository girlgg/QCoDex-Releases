#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind154的200B AI markup头及私有四叉树、标记与几何数组。
     * @param[in,out] source 已读取根固定头、处于资产帧及流15的唯一来源状态。
     * @param[in] header 根包装按流1/mask7分配的逻辑坐标。
     * @param[out] failure 实际字段、范围、来源或取消诊断；失败时不发布部分来源。
     * @return 所有实际声明的子结构及typed依赖读取成功时为true。
     */
    bool read_ai_markup(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind155的32B头与两组原始u32数组；调用合同同read_ai_markup。 */
    bool read_generated_ai_markup(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
