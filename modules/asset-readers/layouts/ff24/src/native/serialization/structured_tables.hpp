#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    namespace string_table {
        struct Layout;
    }
    /** @brief 读取 kind 71 有序列描述、索引数组和按原始标签选择的值。
     * @param[in,out] source 已进入资产帧及布局声明的逻辑流。
     * @param[in] header 已读取固定根头的逻辑坐标；根包装使用流1/mask7。
     * @param[in] layout 本次读取已核验的布局快照。
     * @param[out] failure 实际字段、来源或取消诊断；失败时不发布未完成结果。
     * @return 所有声明载荷读取成功时为true。
     */
    bool read_string_table(
        SourceState &source, std::uint64_t header, const string_table::Layout &layout, diagnostics::Failure &failure);
}
