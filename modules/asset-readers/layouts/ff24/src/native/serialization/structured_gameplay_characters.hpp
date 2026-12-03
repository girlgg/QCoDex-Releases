#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取aitype、suit、clothasset与xcam的原生子结构，不解释角色运行时状态。
     * @param[in,out] source 已进入资产帧、读取固定根头并push流15的唯一来源状态。
     * @param[in] kind 65、86、110或117；各自根包装在stream1、mask7。
     * @param[in] header 根固定头的逻辑来源坐标；内嵌对象不重复消费固定字节。
     * @param[out] failure 实际字段、引用或取消诊断；失败不发布部分Memory。
     * @return 所有实际声明的子字段读取成功时为true。
     */
    bool read_gameplay_character(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
