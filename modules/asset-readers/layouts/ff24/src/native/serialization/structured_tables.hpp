#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind71的40B头、40B列描述、索引数组及按原始tag声明的值。
     * @param[in,out] source 已进入资产帧及流15的唯一来源状态。
     * @param[in] header 已读取固定根头的逻辑坐标；根包装使用流1/mask7。
     * @param[out] failure 实际字段、来源或取消诊断；失败时不发布未完成结果。
     * @return 所有声明载荷读取成功时为true。
     */
    bool read_string_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind72的16B头及presence的88B DDL定义链；调用合同同read_string_table。 */
    bool read_ddl(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind129的32B头及原始u64列表；列表项不是typed soundbank引用。 */
    bool read_sound_bank_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind136的104B DLog schema及其私有通道、事件、行和列；根包装为流1/mask7。
     * @note 序列化器及通道是schema私有结构，不登记为其它资产kind，也不执行回调。
     */
    bool read_dlog_schema(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
