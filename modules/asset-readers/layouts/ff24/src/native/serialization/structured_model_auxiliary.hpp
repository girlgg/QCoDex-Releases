#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind78的64B vectorfield头、80B子行和原始16B数据数组。
     * @param[in,out] source 已进入资产帧及流15的来源状态，继续唯一拥有引用、逻辑流、共享区和capture。
     * @param[in] header 调用者在流1按mask15对齐并读取的固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时调用者不发布未完成Memory。
     * @return 所有实际声明的子载荷读取成功时为true。
     */
    bool read_vector_field(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind79的120B particle simulation头、typed11及五组presence数组。
     * @note 调用合同同read_vector_field，但原根包装在流1使用mask31；不以登记alignment替换它。
     */
    bool read_particle_simulation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind102的56B头、232B条件记录与本地点数组；原根在流1使用mask7。
     * @note 其余调用合同同read_vector_field；selector5中的本地点不是kind106资产引用。
     */
    bool read_procedural_bones(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind103的88B头、440B记录内的六个typed106槽及四组原始数组；原根使用mask7。 */
    bool read_dynamic_bones(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind120的40B头及两个presence载荷；原根在流1使用mask7，正文调用合同同上。 */
    bool read_model_detail_collision(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
