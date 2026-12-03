#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /**
     * @brief 按 FF24 kind7 的原生字段顺序读取动画数组及私有通道结构。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态；共享、alias、capture 由该状态维护。
     * @param[in] header 已读取的208B根头逻辑坐标；固定头内的72B尾部记录也已存在。
     * @param[out] failure 失败时的实际字段、来源或范围诊断；调用者不发布未完成的 Memory。
     * @return 所有实际声明的子载荷读取成功时为 true。
     */
    bool read_animation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
