#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取FF24全局声音表的实际presence数组及表内字符串/typed引用。
     * @param[in,out] source 已进入资产帧并读取固定根头、处于流15的唯一来源状态。
     * @param[in] kind 原生22–36类型，其中29没有子载荷。
     * @param[in] header 固定根头的逻辑来源坐标；不借用游戏内存。
     * @param[out] failure 实际来源、范围或引用错误；失败结果由调用者丢弃。
     * @return 全部声明字段读取成功时为true。
     */
    bool read_sound_globals(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind227的32B根内嵌曲线描述符；调用上下文同read_sound_globals。
    bool read_sound_curve(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind37/39的368B声音bank内私有表与描述符；调用上下文同read_sound_globals。
    bool read_sound_bank(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind162的分布和112B递归修饰组；调用上下文同read_sound_globals。
    bool read_sound_modifier(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind208独立声音表，保留与bank内私有表不同的数组编码和元素布局。
    bool read_sound_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取声音配置及SFX表的实际typed槽和私有数组；调用上下文同read_sound_globals。
    bool read_sound_config(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
